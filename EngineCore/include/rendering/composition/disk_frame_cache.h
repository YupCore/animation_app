#pragma once

#include "rendering/composition/frame_cache.h"
#include "gpu/framebuffer.h"
#include "rendering/presentation/readback_buffer.h"

#include <cstdint>
#include <string>
#include <vector>

namespace AnimationAPP {

struct DiskFrameCacheConfig {
    std::uint64_t max_bytes = 1024ull * 1024ull * 1024ull;
    std::string root_path;
};

class DiskFrameCache {
public:
    explicit DiskFrameCache(DiskFrameCacheConfig config = {});

    void setConfig(DiskFrameCacheConfig config);

    bool loadInto(const FrameCacheKey& key, Framebuffer& target);
    bool store(const FrameCacheKey& key, const Framebuffer& source);

    void trimToBudget();
    void shutdown();

private:
    struct CacheFileEntry {
        std::string path;
        std::uint64_t size_bytes = 0u;
        std::int64_t last_write_ns = 0;
    };

    std::string resolveRootPath() const;
    std::string cachePathForKey(const FrameCacheKey& key) const;
    std::vector<CacheFileEntry> scanEntries() const;
    void cleanupForBudget(
        std::uint64_t incoming_bytes,
        const std::string& keep_path) const;
    void releaseScratchStorage();
    bool writeFile(
        const std::string& path,
        const void* header_bytes,
        std::size_t header_byte_count,
        const std::uint8_t* payload_bytes,
        std::size_t payload_byte_count) const;
    bool uploadTopToBottomRgba8(
        const std::vector<std::uint8_t>& pixels,
        int width,
        int height,
        Framebuffer& target);

    DiskFrameCacheConfig m_config;
    ReadbackBuffer m_readback_scratch;
    std::vector<std::uint8_t> m_byte_scratch;
    std::vector<std::uint8_t> m_upload_byte_scratch;
    std::vector<float> m_upload_float_scratch;
};

} // namespace AnimationAPP
