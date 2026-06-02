#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace AnimationAPP {

struct ZipEntry {
    std::string path_in_zip;             // normalized, forward slashes, no leading '/'
    std::uint64_t size = 0;              // uncompressed size
    std::uint32_t crc32 = 0;
    std::uint64_t local_header_offset = 0;  // writer-internal
    std::vector<std::uint8_t> data;      // reader: holds entry bytes
};

// Writes a STORE-only ZIP archive (compression method = 0). All entry data must
// be known up front; the writer emits a complete local file header, raw bytes,
// the central directory, and the end-of-central-directory record. No data
// descriptors, no extra fields, no ZIP64.
class ZipWriter {
public:
    ZipWriter() = default;
    ~ZipWriter() = default;

    ZipWriter(const ZipWriter&) = delete;
    ZipWriter& operator=(const ZipWriter&) = delete;

    // Queue an entry. Both overloads compute the CRC-32 internally. The path
    // is normalized (backslashes -> forward slashes, no leading slash) and
    // validated (rejects empty, `..`, absolute, or paths containing drive
    // letters). Returns false on validation failure or duplicate path.
    bool add_entry(const std::string& path_in_zip,
                   const std::uint8_t* data,
                   std::size_t size);
    bool add_entry(const std::string& path_in_zip,
                   std::vector<std::uint8_t> data);

    std::size_t entry_count() const { return entries_.size(); }

    // Emits the archive to a file. Returns true on success.
    bool finish_to_file(const std::string& path) const;

    // Emits the archive to an in-memory buffer. Returns true on success.
    bool finish_to_bytes(std::vector<std::uint8_t>* out_bytes) const;

private:
    std::vector<ZipEntry> entries_;
};

// Reads a ZIP archive produced by ZipWriter or any conformant STORE-only
// archive. Validates signatures, refuses encryption / data descriptors /
// ZIP64 / unknown compression methods with a clear error string.
class ZipReader {
public:
    ZipReader();
    ~ZipReader();

    ZipReader(const ZipReader&) = delete;
    ZipReader& operator=(const ZipReader&) = delete;

    // Open an archive from disk. Returns false on any read, parse, or
    // validation failure; *out_error (if non-null) receives a human-readable
    // description.
    static bool open_from_file(const std::string& path,
                               ZipReader* out,
                               std::string* out_error);

    // Open an archive from an in-memory buffer. The buffer must remain valid
    // for the lifetime of the returned reader (entries reference its bytes
    // lazily).
    static bool open_from_bytes(const std::uint8_t* bytes,
                               std::size_t size,
                               ZipReader* out,
                               std::string* out_error);

    std::size_t entry_count() const;
    const ZipEntry& entry_at(std::size_t i) const;
    bool find_entry(const std::string& path_in_zip, ZipEntry* out) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;

    static bool parse_archive(const std::uint8_t* bytes,
                             std::size_t size,
                             std::string* out_error,
                             std::vector<ZipEntry>* out_entries);
};

} // namespace AnimationAPP
