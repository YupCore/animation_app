#pragma once

#include "assets/asset_resolver.h"
#include "io/media_decode_session.h"
#include "project/composition.h"
#include "rendering/layer_composite_types.h"
#include "rendering/media/media_frame_upload_cache.h"

#include <cstdint>
#include <string>
#include <vector>

namespace AnimationAPP {

enum class MediaLayerRuntimeStatus : std::uint8_t {
    Empty = 0u,
    Ready = 1u,
    MissingSource = 2u,
    MissingFrame = 3u,
    DecodeFailed = 4u,
};

const char* media_layer_runtime_status_name(MediaLayerRuntimeStatus status);

struct MediaLayerSourceResult {
    const Layer* layer = nullptr;
    const MediaLayerContent* content = nullptr;
    std::uint32_t composition_id = 0u;
    LayerCompositeState composite_state;
    MediaFrameRequest frame_request;
    std::string resolved_path;
    std::string source_id;
    std::string sample_resolved_path;
    std::string sample_source_id;
    std::string status_detail;
    std::uint64_t source_revision = 0u;
    std::uint64_t sample_source_revision = 0u;
    MediaLayerRuntimeStatus status = MediaLayerRuntimeStatus::Empty;
};

bool map_media_frame_request(
    const Composition& composition,
    const Layer& layer,
    const MediaLayerContent& content,
    FrameTime frame,
    MediaFrameRequest* out_request);

class MediaSourceResolver {
public:
    MediaSourceResolver(
        AssetResolver* asset_resolver = nullptr,
        std::size_t max_video_sessions = 12u,
        std::size_t resolved_source_budget = 256u);

    bool resolveLayer(
        const Composition& composition,
        const Layer& layer,
        FrameTime frame,
        MediaLayerSourceResult* out_source);
    bool resolveCurrentFramebuffer(
        const MediaLayerSourceResult& source,
        std::uint32_t quality_tier,
        const Framebuffer** out_source_framebuffer);

    void shutdown();
    void reloadShaders();

    static LayerCompositeState compositeStateForFramebuffer(
        LayerCompositeState state,
        const Framebuffer& source_framebuffer);

private:
    struct ResolvedSourceEntry {
        std::string uri_text;
        std::string source_id;
        std::string resolved_path;
        std::string status_detail;
        std::uint64_t content_revision_hint = 0u;
        std::uint64_t runtime_revision = 0u;
        std::uint64_t last_use_tick = 0u;
        std::uint64_t last_validation_tick = 0u;
        MediaLayerRuntimeStatus status = MediaLayerRuntimeStatus::Empty;
        bool is_local = false;
        bool valid = false;
    };

    struct VideoSessionEntry {
        std::string source_id;
        std::string resolved_path;
        std::uint64_t source_revision = 0u;
        std::uint32_t stream_index = 0u;
        MediaDecodeSession session;
        std::uint64_t last_use_tick = 0u;
        bool valid = false;
    };

    bool resolveSource(
        const std::string& uri_text,
        std::uint64_t content_revision_hint,
        ResolvedSourceEntry** out_entry);
    bool populateSampleSource(MediaLayerSourceResult* out_source);
    MediaDecodeSession* acquireVideoSession(
        const MediaLayerSourceResult& source);

    AssetResolver* m_asset_resolver = nullptr;
    std::vector<ResolvedSourceEntry> m_resolved_sources;
    std::vector<VideoSessionEntry> m_video_sessions;
    MediaFrameUploadCache m_upload_cache;
    std::uint64_t m_use_tick = 1u;
    std::size_t m_max_video_sessions = 12u;
    std::size_t m_resolved_source_budget = 256u;
};

} // namespace AnimationAPP
