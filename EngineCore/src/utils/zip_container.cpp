#include "utils/zip_container.h"

#include "core/crc32.h"
#include "platform/log.h"
#include "core/byte_io.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

namespace AnimationAPP {

namespace {

// --- ZIP record signatures (little-endian) --------------------------------

constexpr std::uint32_t kLocalFileHeaderSignature = 0x04034B50u;
constexpr std::uint32_t kCentralDirHeaderSignature = 0x02014B50u;
constexpr std::uint32_t kEndOfCentralDirSignature = 0x06054B50u;

// ZIP64 sentinel values: when a 32-bit field is 0xFFFFFFFF (or 0xFFFF for
// 16-bit fields), the real value lives in the ZIP64 extra field or ZIP64
// end-of-central-directory record. We refuse those.
constexpr std::uint16_t kZip16Sentinel = 0xFFFFu;
constexpr std::uint32_t kZip32Sentinel = 0xFFFFFFFFu;

// General purpose bit flag bits we refuse.
constexpr std::uint16_t kFlagEncrypted = 1u << 0;
constexpr std::uint16_t kFlagDataDescriptor = 1u << 3;
// UTF-8 name encoding (per APPNOTE.txt general purpose bit 11).
constexpr std::uint16_t kFlagUtf8 = 1u << 11;

// --- path normalization ----------------------------------------------------

// Returns true if the normalized path is safe to write into a ZIP entry name.
// The normalized form uses forward slashes, has no leading slash, and has no
// drive letter.
bool normalize_path(const std::string& in, std::string* out_normalized) {
    if (!out_normalized) {
        return false;
    }
    if (in.empty()) {
        return false;
    }

    std::string s = in;

    // Strip Windows drive letter ("C:" or "C:\").
    if (s.size() >= 2u && std::isalpha(static_cast<unsigned char>(s[0])) &&
        s[1] == ':') {
        s.erase(0, 2);
        if (!s.empty() && (s[0] == '/' || s[0] == '\\')) {
            s.erase(0, 1);
        }
    }

    // Reject UNC / absolute paths.
    if (!s.empty() && (s[0] == '/' || s[0] == '\\')) {
        return false;
    }

    // Replace backslashes with forward slashes.
    for (char& c : s) {
        if (c == '\\') {
            c = '/';
        }
    }

    // Reject empty after drive-letter strip.
    if (s.empty()) {
        return false;
    }

    // Reject any segment that is exactly "..".
    std::size_t pos = 0;
    while (pos < s.size()) {
        std::size_t next = s.find('/', pos);
        std::string segment = s.substr(pos, next == std::string::npos
                                                ? std::string::npos
                                                : next - pos);
        if (segment == "..") {
            return false;
        }
        if (next == std::string::npos) {
            break;
        }
        pos = next + 1;
    }

    // Collapse "foo//bar" to "foo/bar". Cheap, deterministic, and matches
    // what every common ZIP tool does.
    std::string collapsed;
    collapsed.reserve(s.size());
    bool prev_slash = false;
    for (char c : s) {
        if (c == '/') {
            if (!prev_slash) {
                collapsed.push_back(c);
            }
            prev_slash = true;
        } else {
            collapsed.push_back(c);
            prev_slash = false;
        }
    }
    if (collapsed.size() > 1 && collapsed.back() == '/') {
        collapsed.pop_back();
    }
    if (collapsed.empty()) {
        return false;
    }

    *out_normalized = std::move(collapsed);
    return true;
}

void append_u16_le(std::vector<std::uint8_t>& out, std::uint16_t value) {
    const auto pos = out.size();
    out.resize(pos + sizeof(value));
    write_u16_le(out.data() + pos, value);
}

void append_u32_le(std::vector<std::uint8_t>& out, std::uint32_t value) {
    const auto pos = out.size();
    out.resize(pos + sizeof(value));
    write_u32_le(out.data() + pos, value);
}

} // namespace

// --- ZipReader::Impl -------------------------------------------------------

struct ZipReader::Impl {
    // Backing buffer; entries reference slices of it.
    std::vector<std::uint8_t> owned_buffer;
    const std::uint8_t* bytes = nullptr;
    std::size_t size = 0u;
    bool owns = false;
    std::vector<ZipEntry> entries;
};

// --- local file header writer ---------------------------------------------

void emit_local_file_header(
    std::vector<std::uint8_t>& out,
    const std::string& path,
    std::uint32_t crc,
    std::uint32_t size_u32,
    std::uint16_t flag_bits) {
    append_u32_le(out, kLocalFileHeaderSignature);
    append_u16_le(out, 20u);  // version needed to extract
    append_u16_le(out, flag_bits);
    append_u16_le(out, 0u);   // compression method (STORE)
    append_u16_le(out, 0u);   // last mod time
    append_u16_le(out, 0x21u); // last mod date (1980-01-01)
    append_u32_le(out, crc);
    append_u32_le(out, size_u32);  // compressed size (== uncompressed for STORE)
    append_u32_le(out, size_u32);  // uncompressed size
    append_u16_le(out, static_cast<std::uint16_t>(path.size()));
    append_u16_le(out, 0u);  // extra field length
    out.insert(out.end(), path.begin(), path.end());
}

void emit_central_directory_entry(
    std::vector<std::uint8_t>& out,
    const ZipEntry& entry,
    std::uint16_t flag_bits) {
    append_u32_le(out, kCentralDirHeaderSignature);
    append_u16_le(out, 20u);  // version made by
    append_u16_le(out, 20u);  // version needed to extract
    append_u16_le(out, flag_bits);
    append_u16_le(out, 0u);   // compression method (STORE)
    append_u16_le(out, 0u);   // last mod time
    append_u16_le(out, 0x21u); // last mod date
    append_u32_le(out, entry.crc32);
    append_u32_le(out, static_cast<std::uint32_t>(entry.size));  // compressed
    append_u32_le(out, static_cast<std::uint32_t>(entry.size));  // uncompressed
    append_u16_le(out, static_cast<std::uint16_t>(entry.path_in_zip.size()));
    append_u16_le(out, 0u);  // extra field length
    append_u16_le(out, 0u);  // file comment length
    append_u16_le(out, 0u);  // disk number start
    append_u16_le(out, 0u);  // internal file attributes
    append_u32_le(out, 0u);  // external file attributes
    append_u32_le(out, static_cast<std::uint32_t>(entry.local_header_offset));
    out.insert(out.end(), entry.path_in_zip.begin(), entry.path_in_zip.end());
}

// --- ZipWriter -------------------------------------------------------------

bool ZipWriter::add_entry(
    const std::string& path_in_zip,
    const std::uint8_t* data,
    std::size_t size) {
    std::string normalized;
    if (!normalize_path(path_in_zip, &normalized)) {
        return false;
    }
    for (const auto& existing : entries_) {
        if (existing.path_in_zip == normalized) {
            return false;
        }
    }
    if (size > kZip32Sentinel) {
        return false;
    }
    ZipEntry entry;
    entry.path_in_zip = std::move(normalized);
    entry.size = size;
    if (data && size > 0u) {
        entry.crc32 = Crc32::compute(data, size);
        entry.data.assign(data, data + size);
    }
    entries_.push_back(std::move(entry));
    return true;
}

bool ZipWriter::add_entry(
    const std::string& path_in_zip,
    std::vector<std::uint8_t> data) {
    std::string normalized;
    if (!normalize_path(path_in_zip, &normalized)) {
        return false;
    }
    for (const auto& existing : entries_) {
        if (existing.path_in_zip == normalized) {
            return false;
        }
    }
    if (data.size() > kZip32Sentinel) {
        return false;
    }
    ZipEntry entry;
    entry.path_in_zip = std::move(normalized);
    entry.size = data.size();
    if (!data.empty()) {
        entry.crc32 = Crc32::compute(data.data(), data.size());
    }
    entry.data = std::move(data);
    entries_.push_back(std::move(entry));
    return true;
}

namespace {
constexpr std::size_t kMaxEntryCount = 0xFFFFu;
constexpr std::uint64_t kMaxZip32Size = 0xFFFFFFFFu;

bool emit_archive(const std::vector<ZipEntry>& entries,
                  std::vector<std::uint8_t>* out_bytes) {
    if (!out_bytes) {
        return false;
    }
    if (entries.size() > kMaxEntryCount) {
        return false;
    }
    out_bytes->clear();

    constexpr std::uint16_t kFlagBits = kFlagUtf8;

    // Local file headers + entry data. Track each entry's header offset so the
    // central directory can reference it.
    std::vector<std::uint8_t> local;
    std::vector<std::uint32_t> header_offsets;
    header_offsets.reserve(entries.size());
    for (const auto& entry : entries) {
        if (entry.size > kMaxZip32Size) {
            return false;
        }
        header_offsets.push_back(static_cast<std::uint32_t>(local.size()));
        emit_local_file_header(
            local,
            entry.path_in_zip,
            entry.crc32,
            static_cast<std::uint32_t>(entry.size),
            kFlagBits);
        local.insert(local.end(), entry.data.begin(), entry.data.end());
    }

    // Central directory.
    const std::uint32_t cd_offset = static_cast<std::uint32_t>(local.size());
    std::vector<std::uint8_t> cd;
    for (std::size_t i = 0; i < entries.size(); ++i) {
        ZipEntry cd_entry = entries[i];
        cd_entry.local_header_offset = header_offsets[i];
        emit_central_directory_entry(cd, cd_entry, kFlagBits);
    }
    if (cd.size() > kMaxZip32Size) {
        return false;
    }

    // End of central directory.
    std::vector<std::uint8_t> eocd;
    append_u32_le(eocd, kEndOfCentralDirSignature);
    append_u16_le(eocd, 0u);  // disk number
    append_u16_le(eocd, 0u);  // disk where CD starts
    append_u16_le(eocd, static_cast<std::uint16_t>(entries.size()));
    append_u16_le(eocd, static_cast<std::uint16_t>(entries.size()));
    append_u32_le(eocd, static_cast<std::uint32_t>(cd.size()));
    append_u32_le(eocd, cd_offset);
    append_u16_le(eocd, 0u);  // comment length

    out_bytes->reserve(local.size() + cd.size() + eocd.size());
    out_bytes->insert(out_bytes->end(), local.begin(), local.end());
    out_bytes->insert(out_bytes->end(), cd.begin(), cd.end());
    out_bytes->insert(out_bytes->end(), eocd.begin(), eocd.end());
    return true;
}
} // namespace

bool ZipWriter::finish_to_bytes(std::vector<std::uint8_t>* out_bytes) const {
    return emit_archive(entries_, out_bytes);
}

bool ZipWriter::finish_to_file(const std::string& path) const {
    std::vector<std::uint8_t> bytes;
    if (!emit_archive(entries_, &bytes)) {
        return false;
    }
    FILE* fp = std::fopen(path.c_str(), "wb");
    if (!fp) {
        return false;
    }
    const bool ok =
        std::fwrite(bytes.data(), 1u, bytes.size(), fp) == bytes.size();
    std::fclose(fp);
    return ok;
}

// --- ZipReader -------------------------------------------------------------

ZipReader::ZipReader() = default;
ZipReader::~ZipReader() = default;

std::size_t ZipReader::entry_count() const { return impl_->entries.size(); }
const ZipEntry& ZipReader::entry_at(std::size_t i) const {
    return impl_->entries[i];
}

bool ZipReader::find_entry(const std::string& path_in_zip, ZipEntry* out) const {
    if (!out) {
        return false;
    }
    for (const auto& entry : impl_->entries) {
        if (entry.path_in_zip == path_in_zip) {
            *out = entry;
            return true;
        }
    }
    return false;
}

namespace {

bool parse_local_file_header(
    const std::uint8_t* bytes,
    std::size_t size,
    std::size_t offset,
    ZipEntry* out_entry,
    std::string* out_error) {
    std::uint16_t version = 0;
    std::uint16_t flags = 0;
    std::uint16_t method = 0;
    std::uint32_t crc = 0;
    std::uint32_t compressed_size = 0;
    std::uint32_t uncompressed_size = 0;
    std::uint16_t name_len = 0;
    std::uint16_t extra_len = 0;

    auto fail = [&](const char* msg) {
        if (out_error) {
            *out_error = msg;
        }
        return false;
    };

    std::uint32_t sig = 0;
    if (!read_u32_le(bytes, size, offset, &sig) ||
        sig != kLocalFileHeaderSignature) {
        return fail("invalid local file header signature");
    }
    if (!read_u16_le(bytes, size, offset + 4, &version) ||
        !read_u16_le(bytes, size, offset + 6, &flags) ||
        !read_u16_le(bytes, size, offset + 8, &method) ||
        !read_u32_le(bytes, size, offset + 14, &crc) ||
        !read_u32_le(bytes, size, offset + 18, &compressed_size) ||
        !read_u32_le(bytes, size, offset + 22, &uncompressed_size) ||
        !read_u16_le(bytes, size, offset + 26, &name_len) ||
        !read_u16_le(bytes, size, offset + 28, &extra_len)) {
        return fail("truncated local file header");
    }
    if (version < 20u) {
        return fail("version needed to extract < 2.0");
    }
    if (flags & kFlagEncrypted) {
        return fail("encrypted entries are not supported");
    }
    if (flags & kFlagDataDescriptor) {
        return fail("data descriptor flag is not supported");
    }
    if (method != 0u) {
        return fail("only STORE (compression method 0) is supported");
    }
    if (compressed_size == kZip32Sentinel ||
        uncompressed_size == kZip32Sentinel) {
        return fail("ZIP64 entries are not supported");
    }
    if (compressed_size != uncompressed_size) {
        return fail("compressed size != uncompressed size for STORE entry");
    }
    if (static_cast<std::uint64_t>(offset) + 30u + name_len + extra_len +
            compressed_size >
        size) {
        return fail("local file header extends past end of archive");
    }

    ZipEntry entry;
    entry.path_in_zip.assign(
        reinterpret_cast<const char*>(bytes + offset + 30u), name_len);
    entry.size = uncompressed_size;
    entry.crc32 = crc;
    entry.local_header_offset = offset;
    entry.data.assign(
        bytes + offset + 30u + name_len + extra_len,
        bytes + offset + 30u + name_len + extra_len + compressed_size);
    *out_entry = std::move(entry);
    return true;
}

bool parse_central_directory_entry(
    const std::uint8_t* bytes,
    std::size_t size,
    std::size_t offset,
    ZipEntry* out_entry,
    std::string* out_error) {
    std::uint16_t version_made_by = 0;
    std::uint16_t version_needed = 0;
    std::uint16_t flags = 0;
    std::uint16_t method = 0;
    std::uint32_t crc = 0;
    std::uint32_t compressed_size = 0;
    std::uint32_t uncompressed_size = 0;
    std::uint16_t name_len = 0;
    std::uint16_t extra_len = 0;
    std::uint16_t comment_len = 0;
    std::uint16_t disk_start = 0;
    std::uint32_t external_attrs = 0;
    std::uint32_t local_header_offset_u32 = 0;

    auto fail = [&](const char* msg) {
        if (out_error) {
            *out_error = msg;
        }
        return false;
    };

    std::uint32_t sig = 0;
    if (!read_u32_le(bytes, size, offset, &sig) ||
        sig != kCentralDirHeaderSignature) {
        return fail("invalid central directory signature");
    }
    if (!read_u16_le(bytes, size, offset + 4, &version_made_by) ||
        !read_u16_le(bytes, size, offset + 6, &version_needed) ||
        !read_u16_le(bytes, size, offset + 8, &flags) ||
        !read_u16_le(bytes, size, offset + 10, &method) ||
        !read_u32_le(bytes, size, offset + 16, &crc) ||
        !read_u32_le(bytes, size, offset + 20, &compressed_size) ||
        !read_u32_le(bytes, size, offset + 24, &uncompressed_size) ||
        !read_u16_le(bytes, size, offset + 28, &name_len) ||
        !read_u16_le(bytes, size, offset + 30, &extra_len) ||
        !read_u16_le(bytes, size, offset + 32, &comment_len) ||
        !read_u16_le(bytes, size, offset + 34, &disk_start) ||
        !read_u32_le(bytes, size, offset + 40, &external_attrs) ||
        !read_u32_le(bytes, size, offset + 42, &local_header_offset_u32)) {
        return fail("truncated central directory entry");
    }
    if (version_needed < 20u) {
        return fail("central directory version needed < 2.0");
    }
    if (flags & kFlagEncrypted) {
        return fail("encrypted entries are not supported");
    }
    if (flags & kFlagDataDescriptor) {
        return fail("data descriptor flag is not supported");
    }
    if (method != 0u) {
        return fail("only STORE (compression method 0) is supported");
    }
    if (compressed_size == kZip32Sentinel ||
        uncompressed_size == kZip32Sentinel) {
        return fail("ZIP64 entries are not supported");
    }
    if (compressed_size != uncompressed_size) {
        return fail("compressed size != uncompressed size for STORE entry");
    }
    if (local_header_offset_u32 == kZip32Sentinel || disk_start == kZip16Sentinel) {
        return fail("ZIP64 central directory entry is not supported");
    }
    const std::size_t cd_end = offset + 46u + name_len + extra_len + comment_len;
    if (cd_end > size) {
        return fail("central directory entry extends past end of archive");
    }
    if (extra_len > 0u) {
        // Any non-empty extra field is suspicious for our supported feature
        // set; reject with a clear message so a ZIP64 archive fails fast.
        // The check is intentionally conservative: we never produce extras
        // ourselves, and a real ZIP64 archive would carry the size sentinel
        // (already caught above), but a malformed extra could still slip
        // through. We refuse it.
        return fail("non-empty extra field is not supported");
    }

    ZipEntry entry;
    entry.path_in_zip.assign(
        reinterpret_cast<const char*>(bytes + offset + 46u), name_len);
    entry.size = uncompressed_size;
    entry.crc32 = crc;
    entry.local_header_offset = local_header_offset_u32;
    *out_entry = std::move(entry);
    return true;
}

bool parse_end_of_central_directory(
    const std::uint8_t* bytes,
    std::size_t size,
    std::size_t eocd_offset,
    std::uint16_t* out_entry_count,
    std::uint32_t* out_cd_size,
    std::uint32_t* out_cd_offset,
    std::string* out_error) {
    auto fail = [&](const char* msg) {
        if (out_error) {
            *out_error = msg;
        }
        return false;
    };
    if (eocd_offset > size || size - eocd_offset < 22u) {
        return fail("end-of-central-directory record missing");
    }
    std::uint32_t sig = 0;
    if (!read_u32_le(bytes, size, eocd_offset, &sig) ||
        sig != kEndOfCentralDirSignature) {
        return fail("invalid end-of-central-directory signature");
    }
    std::uint16_t disk_number = 0;
    std::uint16_t cd_disk = 0;
    std::uint16_t cd_entries_on_disk = 0;
    std::uint16_t entry_count = 0;
    std::uint32_t cd_size = 0;
    std::uint32_t cd_offset = 0;
    std::uint16_t comment_len = 0;
    if (!read_u16_le(bytes, size, eocd_offset + 4, &disk_number) ||
        !read_u16_le(bytes, size, eocd_offset + 6, &cd_disk) ||
        !read_u16_le(bytes, size, eocd_offset + 8, &cd_entries_on_disk) ||
        !read_u16_le(bytes, size, eocd_offset + 10, &entry_count) ||
        !read_u32_le(bytes, size, eocd_offset + 12, &cd_size) ||
        !read_u32_le(bytes, size, eocd_offset + 16, &cd_offset) ||
        !read_u16_le(bytes, size, eocd_offset + 20, &comment_len)) {
        return fail("truncated end-of-central-directory record");
    }
    if (disk_number != 0u || cd_disk != 0u) {
        return fail("multi-disk archives are not supported");
    }
    if (entry_count == kZip16Sentinel || cd_size == kZip32Sentinel ||
        cd_offset == kZip32Sentinel) {
        return fail("ZIP64 archives are not supported");
    }
    if (cd_entries_on_disk != entry_count) {
        return fail("central directory record count mismatch");
    }
    if (comment_len > 0u) {
        // EOCD comment is non-empty; we don't write one, and reading an
        // unknown trailing comment risks silently accepting malformed input.
        return fail("archive comment is not supported");
    }
    if (static_cast<std::uint64_t>(cd_offset) + cd_size > size) {
        return fail("central directory extends past end of archive");
    }
    *out_entry_count = entry_count;
    *out_cd_size = cd_size;
    *out_cd_offset = cd_offset;
    return true;
}

bool find_eocd_offset(
    const std::uint8_t* bytes,
    std::size_t size,
    std::size_t* out_offset) {
    // The EOCD record is 22 bytes plus an optional comment of up to 65535
    // bytes. Scan backwards from the end of the buffer for the signature.
    if (size < 22u) {
        return false;
    }
    const std::size_t search_max = std::min<std::size_t>(size, 22u + 0xFFFFu);
    for (std::size_t i = 0; i < search_max - 4u; ++i) {
        const std::size_t off = size - 4u - i;
        std::uint32_t sig = 0;
        if (!read_u32_le(bytes, size, off, &sig)) {
            return false;
        }
        if (sig == kEndOfCentralDirSignature) {
            *out_offset = off;
            return true;
        }
    }
    return false;
}

} // namespace

bool ZipReader::open_from_bytes(
    const std::uint8_t* bytes,
    std::size_t size,
    ZipReader* out,
    std::string* out_error) {
    if (!out || !bytes || size == 0u) {
        if (out_error) {
            *out_error = "invalid arguments";
        }
        return false;
    }
    out->impl_ = std::make_unique<Impl>();
    out->impl_->bytes = bytes;
    out->impl_->size = size;
    out->impl_->owns = false;

    std::size_t eocd_offset = 0;
    if (!find_eocd_offset(bytes, size, &eocd_offset)) {
        if (out_error) {
            *out_error = "could not locate end-of-central-directory record";
        }
        return false;
    }
    std::uint16_t entry_count = 0;
    std::uint32_t cd_size = 0;
    std::uint32_t cd_offset = 0;
    if (!parse_end_of_central_directory(
            bytes, size, eocd_offset, &entry_count, &cd_size, &cd_offset,
            out_error)) {
        return false;
    }

    out->impl_->entries.reserve(entry_count);
    std::size_t pos = cd_offset;
    for (std::uint16_t i = 0; i < entry_count; ++i) {
        ZipEntry entry;
        if (!parse_central_directory_entry(
                bytes, size, pos, &entry, out_error)) {
            return false;
        }
        pos += 46u + entry.path_in_zip.size();
        if (pos > size) {
            if (out_error) {
                *out_error = "central directory overruns end of archive";
            }
            return false;
        }
        // Resolve the actual entry data from the local file header.
        ZipEntry local;
        if (!parse_local_file_header(
                bytes, size,
                static_cast<std::size_t>(entry.local_header_offset),
                &local, out_error)) {
            return false;
        }
        if (local.path_in_zip != entry.path_in_zip) {
            if (out_error) {
                *out_error = "central directory name does not match local header";
            }
            return false;
        }
        if (local.size != entry.size) {
            if (out_error) {
                *out_error = "size mismatch between local and central directory";
            }
            return false;
        }
        if (local.crc32 != entry.crc32) {
            if (out_error) {
                *out_error = "CRC mismatch between local and central directory";
            }
            return false;
        }
        // The data CRC must match the recorded value.
        if (Crc32::compute(local.data.data(), local.data.size()) !=
            entry.crc32) {
            if (out_error) {
                *out_error = "stored CRC does not match entry bytes";
            }
            return false;
        }
        // Adopt the local-header version so data is populated.
        out->impl_->entries.push_back(std::move(local));
    }
    return true;
}

bool ZipReader::open_from_file(
    const std::string& path,
    ZipReader* out,
    std::string* out_error) {
    if (!out) {
        if (out_error) {
            *out_error = "null output";
        }
        return false;
    }
    out->impl_ = std::make_unique<Impl>();
    FILE* fp = std::fopen(path.c_str(), "rb");
    if (!fp) {
        if (out_error) {
            *out_error = "failed to open file";
        }
        return false;
    }
    if (std::fseek(fp, 0, SEEK_END) != 0) {
        std::fclose(fp);
        if (out_error) {
            *out_error = "seek failed";
        }
        return false;
    }
    const long size_long = std::ftell(fp);
    if (size_long <= 0) {
        std::fclose(fp);
        if (out_error) {
            *out_error = "empty or unreadable file";
        }
        return false;
    }
    std::rewind(fp);
    out->impl_->owned_buffer.resize(static_cast<std::size_t>(size_long));
    if (std::fread(out->impl_->owned_buffer.data(), 1u,
                   out->impl_->owned_buffer.size(), fp) !=
        out->impl_->owned_buffer.size()) {
        std::fclose(fp);
        if (out_error) {
            *out_error = "short read";
        }
        return false;
    }
    std::fclose(fp);
    out->impl_->bytes = out->impl_->owned_buffer.data();
    out->impl_->size = out->impl_->owned_buffer.size();
    out->impl_->owns = true;

    std::size_t eocd_offset = 0;
    if (!find_eocd_offset(
            out->impl_->bytes, out->impl_->size, &eocd_offset)) {
        if (out_error) {
            *out_error = "could not locate end-of-central-directory record";
        }
        return false;
    }
    std::uint16_t entry_count = 0;
    std::uint32_t cd_size = 0;
    std::uint32_t cd_offset = 0;
    if (!parse_end_of_central_directory(
            out->impl_->bytes, out->impl_->size, eocd_offset,
            &entry_count, &cd_size, &cd_offset, out_error)) {
        return false;
    }

    out->impl_->entries.reserve(entry_count);
    std::size_t pos = cd_offset;
    for (std::uint16_t i = 0; i < entry_count; ++i) {
        ZipEntry entry;
        if (!parse_central_directory_entry(
                out->impl_->bytes, out->impl_->size, pos, &entry,
                out_error)) {
            return false;
        }
        pos += 46u + entry.path_in_zip.size();
        if (pos > out->impl_->size) {
            if (out_error) {
                *out_error = "central directory overruns end of archive";
            }
            return false;
        }
        ZipEntry local;
        if (!parse_local_file_header(
                out->impl_->bytes, out->impl_->size,
                static_cast<std::size_t>(entry.local_header_offset),
                &local, out_error)) {
            return false;
        }
        if (local.path_in_zip != entry.path_in_zip ||
            local.size != entry.size ||
            local.crc32 != entry.crc32) {
            if (out_error) {
                *out_error =
                    "mismatch between local and central directory entries";
            }
            return false;
        }
        if (Crc32::compute(local.data.data(), local.data.size()) !=
            entry.crc32) {
            if (out_error) {
                *out_error = "stored CRC does not match entry bytes";
            }
            return false;
        }
        out->impl_->entries.push_back(std::move(local));
    }
    return true;
}

} // namespace AnimationAPP
