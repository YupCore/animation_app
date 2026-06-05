#pragma once

#include "io/media_decode_session.h"
#include "io/media_decoder.h"
#include "project/layer.h"
#include "rendering/gl/framebuffer.h"
#include "rendering/media/nv12_to_rgba_pass.h"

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
    std::uint32_t width = 0u;
    std::uint32_t height = 0u;
    MediaAlphaMode alpha_mode = MediaAlphaMode::Straight;
    MediaFrameSamplingMode sampling_mode = MediaFrameSamplingMode::StaticImage;
    std::int64_t source_frame_index = 0;
    std::int64_t cache_time_units = 0;
    Nv12ColorTransfer color_transfer = Nv12ColorTransfer::Unknown;

    bool operator==(const MediaFrameUploadKey& other) const {
        return source_id == other.source_id &&
               source_revision == other.source_revision &&
               stream_index == other.stream_index &&
               width == other.width &&
               height == other.height &&
               alpha_mode == other.alpha_mode &&
               sampling_mode == other.sampling_mode &&
               source_frame_index == other.source_frame_index &&
               cache_time_units == other.cache_time_units &&
               color_transfer == other.color_transfer;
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
    ~MediaFrameUploadCache();

    const Framebuffer* find(const MediaFrameUploadKey& key);

    // Upload a decoded video frame. YUV plane data is converted to RGBA on
    // the GPU via the shader pass; pre-decoded RGBA pixels are uploaded
    // directly to a scratch texture and blit-flipped into the cache
    // entry. Either path is done with a single GPU operation: no CPU row
    // reversal, no CPU swscale, no separate alpha-fill loop.
    bool upload(
        const MediaFrameUploadKey& key,
        const DecodedVideoFrame& frame,
        const Framebuffer** out_framebuffer);

    // Convenience overload: wrap already-decoded RGBA8 pixels in a
    // DecodedVideoFrame and upload. Used by the still-image and image
    // sequence paths.
    bool upload(
        const MediaFrameUploadKey& key,
        const ImageRgba8& image,
        const Framebuffer** out_framebuffer);

    void shutdown();
    void reloadShaders();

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

    bool uploadYuv(
        const MediaFrameUploadKey& key,
        const DecodedVideoFrame& frame,
        Framebuffer& dst);
    bool uploadRgba(
        const DecodedVideoFrame& frame,
        Framebuffer& dst);
    bool ensureYuvScratch(
        int width,
        int height,
        int sample_bytes,
        bool planar_chroma);
    bool ensureRgbaScratch(int width, int height);
    static TextureDesc make_rgba_upload_desc(int width, int height);
    static TextureDesc make_y_upload_desc(int width, int height, int sample_bytes);
    static TextureDesc make_uv_upload_desc(
        int width,
        int height,
        int sample_bytes,
        bool planar_chroma);
    void destroyScratch();

    MediaFrameUploadCacheConfig m_config;

    std::vector<Entry> m_entries;
    std::size_t m_live_bytes = 0u;
    std::size_t m_peak_bytes = 0u;
    std::uint64_t m_use_tick = 1u;

    Nv12ToRgbaPass m_nv12_pass;
    Texture m_y_scratch;
    Texture m_uv_scratch;
    Texture m_v_scratch;
    Framebuffer m_rgba_scratch;
    int m_yuv_scratch_width = 0;
    int m_yuv_scratch_height = 0;
    int m_yuv_scratch_sample_bytes = 0;
    bool m_yuv_scratch_planar = false;
    int m_rgba_scratch_width = 0;
    int m_rgba_scratch_height = 0;
};

} // namespace AnimationAPP
