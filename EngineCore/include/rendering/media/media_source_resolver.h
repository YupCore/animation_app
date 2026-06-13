#pragma once

#include "assets/asset_resolver.h"
#include "project/composition.h"
#include "rendering/media/media_decode_worker.h"
#include "rendering/media/media_frame_upload_cache.h"
#include "rendering/visual_transform.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace AnimationAPP {

namespace media { struct HardwareCapabilities; }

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
    LayerRenderTransform render_transform;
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

    void beginFrameResolve();
    void prefetchPlaybackFrames(
        const MediaLayerSourceResult& source,
        const Composition& composition,
        FrameTime frame);
    void shutdown();
    void reloadShaders();
    void discardSource(const MediaLayerContent& content);
    void setPreviewFrameDropPolicy(bool allow_frame_drop);
    void setPreviewPlaybackActive(bool active);
    void setHardwareCapabilities(const media::HardwareCapabilities* hardware_caps);
    void setPreferredDecodeBackend(MediaDecodeBackend backend);
    bool hasPendingDecodeWork() const;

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

    struct VideoUploadEntry {
        MediaDecodeWorkerKey decode_key;
        MediaFrameUploadKey upload_key;
        std::uint64_t last_use_tick = 0u;
        bool valid = false;
    };

    bool resolveSource(
        const std::string& uri_text,
        std::uint64_t content_revision_hint,
        ResolvedSourceEntry** out_entry);
    bool populateSampleSource(MediaLayerSourceResult* out_source);
    bool loadStillImageFrame(
        const MediaLayerSourceResult& source,
        const MediaFrameUploadKey& upload_key,
        const Framebuffer** out_source_framebuffer,
        std::shared_ptr<const DecodedVideoFrame>* out_decoded_frame);
    void rememberActiveVideoDecodeKey(const MediaDecodeWorkerKey& key);
    const Framebuffer* findUploadedVideoFrame(
        const MediaDecodeWorkerKey& key);
    const Framebuffer* findLastUploadedVideoFrameForSource(
        const MediaDecodeWorkerKey& key);
    void rememberVideoUploadKey(
        const MediaDecodeWorkerKey& decode_key,
        const MediaFrameUploadKey& upload_key);

    AssetResolver* m_asset_resolver = nullptr;
    std::vector<ResolvedSourceEntry> m_resolved_sources;
    std::vector<VideoUploadEntry> m_video_uploads;
    std::vector<MediaDecodeWorkerKey> m_current_video_decode_keys;
    MediaDecodeWorker m_decode_worker;
    MediaFrameUploadCache m_upload_cache;
    // Monotonic LRU tick. uint64_t at 60 fps overflows in ~9.7 billion
    // years, which is a non-issue for an editor session. We intentionally
    // do not roll over; if a long-running service ever needs to, add
    // rollover handling here AND in FrameCache::m_current_tick so the two
    // caches stay consistent.
    std::uint64_t m_use_tick = 1u;
    std::size_t m_resolved_source_budget = 256u;
    bool m_allow_frame_drop = true;
    bool m_preview_playback_active = false;
};

} // namespace AnimationAPP
