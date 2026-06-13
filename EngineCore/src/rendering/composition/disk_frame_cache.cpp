#include "rendering/composition/disk_frame_cache.h"

#include "assets/asset_resolver.h"
#include "common/log.h"
#include "gpu/gl_helpers.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <system_error>
#include <type_traits>
#include <utility>

namespace fs = std::filesystem;

namespace AnimationAPP {

namespace {

constexpr char kDiskFrameCacheExtension[] = ".rgba";
constexpr std::uint32_t kDiskFrameCacheVersion = 1u;
constexpr std::uint32_t kDiskFrameCachePixelFormatRgba8 = 1u;
constexpr std::uint32_t kDiskFrameCacheColorSpaceLinear = 1u;
constexpr std::array<char, 16u> kDiskFrameCacheMagic = {
    'A', 'A', 'P', 'P', '_', 'R', 'G', 'B',
    'A', '_', 'C', 'A', 'C', 'H', 'E', '\0'};

#pragma pack(push, 1)
struct DiskFrameCacheHeader {
    std::array<char, 16u> magic = kDiskFrameCacheMagic;
    std::uint32_t version = kDiskFrameCacheVersion;
    std::uint32_t width = 0u;
    std::uint32_t height = 0u;
    std::uint32_t row_bytes = 0u;
    std::uint32_t pixel_format = kDiskFrameCachePixelFormatRgba8;
    std::uint32_t color_space = kDiskFrameCacheColorSpaceLinear;
    std::uint64_t cache_key_hash = 0u;
    std::uint64_t source_desc_revision = 0u;
    std::uint64_t content_revision = 0u;
    std::uint64_t effect_revision = 0u;
    std::uint64_t payload_bytes = 0u;
};
#pragma pack(pop)

static_assert(std::is_trivially_copyable<DiskFrameCacheHeader>::value, "Disk frame cache header must be POD");

std::uint64_t pixel_bytes(std::uint32_t width, std::uint32_t height) {
    if (width == 0u || height == 0u) {
        return 0u;
    }
    if (width > (std::numeric_limits<std::uint64_t>::max() / 4ull) / height) {
        return 0u;
    }
    return static_cast<std::uint64_t>(width) *
           static_cast<std::uint64_t>(height) * 4ull;
}

std::int64_t file_time_ns(const fs::file_time_type& value) {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               value.time_since_epoch())
        .count();
}

void remove_file_if_exists(const std::string& path) {
    if (path.empty()) {
        return;
    }
    std::error_code ec;
    fs::remove(fs::path(path), ec);
}

template <typename T>
void release_vector_storage(std::vector<T>& values) {
    std::vector<T>().swap(values);
}

} // namespace

DiskFrameCache::DiskFrameCache(DiskFrameCacheConfig config)
    : m_config(std::move(config)) {}

void DiskFrameCache::setConfig(DiskFrameCacheConfig config) {
    m_config = std::move(config);
}

bool DiskFrameCache::loadInto(const FrameCacheKey& key, Framebuffer& target) {
    if (key.tier != FrameCacheTier::PostEffectLayer || !target.isValid()) {
        return false;
    }

    const Texture* target_texture = target.getColorTexture();
    if (!target_texture || !target_texture->isValid()) {
        return false;
    }
    const TextureDesc& target_desc = target_texture->getDesc();
    if (target_desc.width != static_cast<int>(key.output_width) ||
        target_desc.height != static_cast<int>(key.output_height) ||
        target_desc.format != GL_RGBA ||
        (target_desc.type != GL_UNSIGNED_BYTE && target_desc.type != GL_FLOAT)) {
        return false;
    }

    const std::string path = cachePathForKey(key);
    if (path.empty()) {
        return false;
    }

    std::error_code ec;
    if (!fs::is_regular_file(fs::path(path), ec) || ec) {
        return false;
    }

    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        return false;
    }

    DiskFrameCacheHeader header;
    in.read(reinterpret_cast<char*>(&header), sizeof(header));
    if (!in || header.magic != kDiskFrameCacheMagic ||
        header.version != kDiskFrameCacheVersion ||
        header.pixel_format != kDiskFrameCachePixelFormatRgba8 ||
        header.color_space != kDiskFrameCacheColorSpaceLinear ||
        header.cache_key_hash != hash_frame_cache_key(key) ||
        header.source_desc_revision != key.source_desc_revision ||
        header.content_revision != key.content_revision ||
        header.effect_revision != key.effect_revision ||
        header.width != key.output_width ||
        header.height != key.output_height ||
        header.row_bytes != header.width * 4u) {
        in.close();
        remove_file_if_exists(path);
        return false;
    }

    const std::uint64_t expected_payload = pixel_bytes(header.width, header.height);
    if (expected_payload == 0u || header.payload_bytes != expected_payload ||
        expected_payload > static_cast<std::uint64_t>((std::numeric_limits<std::size_t>::max)())) {
        in.close();
        remove_file_if_exists(path);
        return false;
    }

    const std::size_t payload_bytes = static_cast<std::size_t>(expected_payload);
    if (m_byte_scratch.size() != payload_bytes) {
        m_byte_scratch.resize(payload_bytes);
    }
    in.read(
        reinterpret_cast<char*>(m_byte_scratch.data()),
        static_cast<std::streamsize>(payload_bytes));
    if (!in || in.peek() != std::ifstream::traits_type::eof()) {
        in.close();
        remove_file_if_exists(path);
        releaseScratchStorage();
        return false;
    }
    in.close();

    if (!uploadTopToBottomRgba8(
            m_byte_scratch,
            static_cast<int>(header.width),
            static_cast<int>(header.height),
            target)) {
        releaseScratchStorage();
        return false;
    }

    fs::last_write_time(fs::path(path), fs::file_time_type::clock::now(), ec);
    releaseScratchStorage();
    return true;
}

bool DiskFrameCache::store(const FrameCacheKey& key, const Framebuffer& source) {
    if (key.tier != FrameCacheTier::PostEffectLayer || !source.isValid()) {
        return false;
    }

    const int width = source.getWidth();
    const int height = source.getHeight();
    if (width <= 0 || height <= 0) {
        return false;
    }

    const std::uint64_t payload_bytes64 = pixel_bytes(
        static_cast<std::uint32_t>(width),
        static_cast<std::uint32_t>(height));
    if (payload_bytes64 == 0u ||
        payload_bytes64 > static_cast<std::uint64_t>((std::numeric_limits<std::size_t>::max)())) {
        return false;
    }
    const std::size_t payload_bytes = static_cast<std::size_t>(payload_bytes64);
    const std::uint64_t entry_bytes =
        static_cast<std::uint64_t>(sizeof(DiskFrameCacheHeader)) + payload_bytes64;
    if (m_config.max_bytes != 0u && entry_bytes > m_config.max_bytes) {
        ENGINE_LOG_WARN(
            "DiskFrameCache::store - entry exceeds budget key=%s bytes=%llu budget=%llu",
            frame_cache_key_hash_hex(key).c_str(),
            static_cast<unsigned long long>(entry_bytes),
            static_cast<unsigned long long>(m_config.max_bytes));
        return false;
    }

    const std::string path = cachePathForKey(key);
    if (path.empty()) {
        return false;
    }

    const fs::path parent = fs::path(path).parent_path();
    std::error_code ec;
    fs::create_directories(parent, ec);
    if (ec) {
        ENGINE_LOG_WARN(
            "DiskFrameCache::store - failed to create cache dir %s",
            parent.string().c_str());
        return false;
    }

    cleanupForBudget(entry_bytes, path);

    if (m_byte_scratch.size() != payload_bytes) {
        m_byte_scratch.resize(payload_bytes);
    }
    if (!GlHelpers::readFramebufferRgba8TopToBottom(
            source,
            m_readback_scratch,
            m_byte_scratch.data(),
            width * 4)) {
        ENGINE_LOG_WARN(
            "DiskFrameCache::store - readback failed key=%s",
            frame_cache_key_hash_hex(key).c_str());
        releaseScratchStorage();
        return false;
    }

    DiskFrameCacheHeader header;
    header.width = static_cast<std::uint32_t>(width);
    header.height = static_cast<std::uint32_t>(height);
    header.row_bytes = static_cast<std::uint32_t>(width * 4);
    header.cache_key_hash = hash_frame_cache_key(key);
    header.source_desc_revision = key.source_desc_revision;
    header.content_revision = key.content_revision;
    header.effect_revision = key.effect_revision;
    header.payload_bytes = payload_bytes64;

    if (!writeFile(path, &header, sizeof(header), m_byte_scratch.data(), payload_bytes)) {
        ENGINE_LOG_WARN(
            "DiskFrameCache::store - write failed key=%s path=%s",
            frame_cache_key_hash_hex(key).c_str(),
            path.c_str());
        releaseScratchStorage();
        return false;
    }

    releaseScratchStorage();
    return true;
}

void DiskFrameCache::trimToBudget() {
    cleanupForBudget(0u, std::string());
}

void DiskFrameCache::shutdown() {
    releaseScratchStorage();
}

void DiskFrameCache::releaseScratchStorage() {
    m_readback_scratch = ReadbackBuffer{};
    release_vector_storage(m_byte_scratch);
    release_vector_storage(m_upload_byte_scratch);
    release_vector_storage(m_upload_float_scratch);
}

std::string DiskFrameCache::resolveRootPath() const {
    if (!m_config.root_path.empty()) {
        return m_config.root_path;
    }
    return AssetResolver::instance().getDiskFrameCacheRoot();
}

std::string DiskFrameCache::cachePathForKey(const FrameCacheKey& key) const {
    const std::string root = resolveRootPath();
    const std::string hash = frame_cache_key_hash_hex(key);
    if (root.empty() || hash.size() < 2u) {
        return std::string();
    }

    std::string normalized_root = root;
    const char last = normalized_root.back();
    if (last != '/' && last != '\\') {
        normalized_root.push_back('/');
    }

    const fs::path path =
        fs::path(normalized_root) /
        hash.substr(0u, 2u) /
        (hash + kDiskFrameCacheExtension);
    return path.string();
}

std::vector<DiskFrameCache::CacheFileEntry> DiskFrameCache::scanEntries() const {
    std::vector<CacheFileEntry> entries;
    const std::string root = resolveRootPath();
    if (root.empty()) {
        return entries;
    }

    std::error_code ec;
    const fs::path root_path(root);
    if (!fs::exists(root_path, ec) || ec) {
        return entries;
    }

    for (const fs::directory_entry& entry :
         fs::recursive_directory_iterator(root_path, ec)) {
        if (ec || !entry.is_regular_file()) {
            continue;
        }
        if (entry.path().extension() != kDiskFrameCacheExtension) {
            continue;
        }
        const std::uint64_t size_bytes = entry.file_size(ec);
        if (ec) {
            continue;
        }
        const fs::file_time_type write_time = entry.last_write_time(ec);
        if (ec) {
            continue;
        }
        entries.push_back(CacheFileEntry{
            entry.path().string(),
            size_bytes,
            file_time_ns(write_time),
        });
    }

    std::sort(
        entries.begin(),
        entries.end(),
        [](const CacheFileEntry& lhs, const CacheFileEntry& rhs) {
            if (lhs.last_write_ns != rhs.last_write_ns) {
                return lhs.last_write_ns < rhs.last_write_ns;
            }
            return lhs.path < rhs.path;
        });
    return entries;
}

void DiskFrameCache::cleanupForBudget(
    std::uint64_t incoming_bytes,
    const std::string& keep_path) const {
    if (m_config.max_bytes == 0u) {
        return;
    }

    std::vector<CacheFileEntry> entries = scanEntries();
    std::uint64_t total_bytes = 0u;
    std::uint64_t keep_bytes = 0u;
    for (const CacheFileEntry& entry : entries) {
        total_bytes += entry.size_bytes;
        if (!keep_path.empty() && entry.path == keep_path) {
            keep_bytes = entry.size_bytes;
        }
    }

    auto over_budget = [&]() {
        return total_bytes - keep_bytes + incoming_bytes > m_config.max_bytes;
    };

    for (const CacheFileEntry& entry : entries) {
        if (!over_budget()) {
            break;
        }
        if (!keep_path.empty() && entry.path == keep_path) {
            continue;
        }
        std::error_code ec;
        fs::remove(fs::path(entry.path), ec);
        if (ec) {
            continue;
        }
        total_bytes =
            (total_bytes > entry.size_bytes) ? (total_bytes - entry.size_bytes) : 0u;
    }
}

bool DiskFrameCache::writeFile(
    const std::string& path,
    const void* header_bytes,
    std::size_t header_byte_count,
    const std::uint8_t* payload_bytes,
    std::size_t payload_byte_count) const {
    if (path.empty() ||
        !header_bytes ||
        header_byte_count == 0u ||
        !payload_bytes ||
        payload_byte_count == 0u) {
        return false;
    }

    const std::string temp_path = path + ".tmp";
    std::ofstream out(temp_path, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        return false;
    }
    out.write(
        reinterpret_cast<const char*>(header_bytes),
        static_cast<std::streamsize>(header_byte_count));
    out.write(
        reinterpret_cast<const char*>(payload_bytes),
        static_cast<std::streamsize>(payload_byte_count));
    out.close();
    if (!out) {
        remove_file_if_exists(temp_path);
        return false;
    }

    std::error_code ec;
    fs::remove(fs::path(path), ec);
    ec.clear();
    fs::rename(fs::path(temp_path), fs::path(path), ec);
    if (ec) {
        remove_file_if_exists(temp_path);
        return false;
    }
    return true;
}

bool DiskFrameCache::uploadTopToBottomRgba8(
    const std::vector<std::uint8_t>& pixels,
    int width,
    int height,
    Framebuffer& target) {
    if (!target.isValid() || width <= 0 || height <= 0) {
        return false;
    }

    const Texture* const_texture = target.getColorTexture();
    Texture* texture = target.getColorTexture();
    if (!const_texture || !texture || !const_texture->isValid()) {
        return false;
    }
    const TextureDesc& desc = const_texture->getDesc();
    if (desc.width != width ||
        desc.height != height ||
        desc.format != GL_RGBA) {
        return false;
    }

    const std::size_t byte_count =
        static_cast<std::size_t>(width) *
        static_cast<std::size_t>(height) * 4u;
    if (pixels.size() != byte_count) {
        return false;
    }

    const std::size_t row_bytes = static_cast<std::size_t>(width) * 4u;

    if (desc.type == GL_UNSIGNED_BYTE) {
        if (m_upload_byte_scratch.size() != byte_count) {
            m_upload_byte_scratch.resize(byte_count);
        }
        for (int y = 0; y < height; ++y) {
            const std::size_t src_offset = static_cast<std::size_t>(y) * row_bytes;
            const std::size_t dst_offset =
                static_cast<std::size_t>(height - 1 - y) * row_bytes;
            std::copy_n(
                pixels.data() + src_offset,
                static_cast<std::ptrdiff_t>(row_bytes),
                m_upload_byte_scratch.data() + dst_offset);
        }
        texture->update(m_upload_byte_scratch.data(), 0, 0, width, height);
        return true;
    }

    if (desc.type != GL_FLOAT) {
        return false;
    }

    const std::size_t float_count = byte_count;
    if (m_upload_float_scratch.size() != float_count) {
        m_upload_float_scratch.resize(float_count);
    }
    for (int y = 0; y < height; ++y) {
        const std::size_t src_offset = static_cast<std::size_t>(y) * row_bytes;
        const std::size_t dst_offset =
            static_cast<std::size_t>(height - 1 - y) * row_bytes;
        for (std::size_t channel = 0u; channel < row_bytes; ++channel) {
            m_upload_float_scratch[dst_offset + channel] =
                static_cast<float>(pixels[src_offset + channel]) / 255.0f;
        }
    }
    texture->update(m_upload_float_scratch.data(), 0, 0, width, height);
    return true;
}

} // namespace AnimationAPP
