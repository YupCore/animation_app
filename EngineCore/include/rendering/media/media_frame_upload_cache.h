#pragma once

#include "io/media_decoder.h"
#include "project/layer.h"
#include "rendering/gl/framebuffer.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace AnimationAPP {

enum class MediaFrameSamplingMode : std::uint8_t {
    StaticImage = 0u,
    SourceFrameIndex = 1u,
    SourceSeconds = 2u,
};

struct MediaFrameRequest {
    MediaFrameSamplingMode sampling_mode = MediaFrameSamplingMode::StaticImage;
    std::int64_t source_frame_index = 0;
    double source_seconds = 0.0;
    std::int64_t cache_time_units = 0;
};

struct MediaFrameUploadKey {
    std::string source_id;
    std::uint64_t source_revision = 0u;
    std::uint32_t stream_index = 0u;
    std::uint32_t quality_tier = 0u;
    std::uint32_t width = 0u;
    std::uint32_t height = 0u;
    MediaAlphaMode alpha_mode = MediaAlphaMode::Straight;
    MediaFrameSamplingMode sampling_mode = MediaFrameSamplingMode::StaticImage;
    std::int64_t source_frame_index = 0;
    std::int64_t cache_time_units = 0;

    bool operator==(const MediaFrameUploadKey& other) const {
        return source_id == other.source_id &&
               source_revision == other.source_revision &&
               stream_index == other.stream_index &&
               quality_tier == other.quality_tier &&
               width == other.width &&
               height == other.height &&
               alpha_mode == other.alpha_mode &&
               sampling_mode == other.sampling_mode &&
               source_frame_index == other.source_frame_index &&
               cache_time_units == other.cache_time_units;
    }
};

struct MediaFrameUploadCacheConfig {
    std::size_t max_entries = 16u;
    std::size_t max_bytes = 256u * 1024u * 1024u;
};

class MediaFrameUploadCache {
public:
    explicit MediaFrameUploadCache(
        MediaFrameUploadCacheConfig config = {});

    const Framebuffer* find(const MediaFrameUploadKey& key);
    bool upload(
        const MediaFrameUploadKey& key,
        const ImageRgba8& image,
        const Framebuffer** out_framebuffer);
    void shutdown();

private:
    struct Entry {
        MediaFrameUploadKey key;
        Framebuffer framebuffer;
        std::size_t byte_size = 0u;
        std::uint64_t last_use_tick = 0u;
        bool valid = false;
    };

    Entry* findEntry(const MediaFrameUploadKey& key);
    Entry* acquireEntry(
        const MediaFrameUploadKey& key,
        std::size_t required_bytes);
    void destroyEntry(Entry* entry);
    bool evictLeastRecentlyUsed();

    MediaFrameUploadCacheConfig m_config;

    std::vector<Entry> m_entries;
    std::vector<std::uint8_t> m_flip_scratch;
    std::size_t m_live_bytes = 0u;
    std::size_t m_peak_bytes = 0u;
    std::uint64_t m_use_tick = 1u;
};

} // namespace AnimationAPP
