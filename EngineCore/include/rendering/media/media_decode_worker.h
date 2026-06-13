#pragma once

#include "io/media/media_decode_session.h"
#include "rendering/media/media_frame_upload_cache.h"

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace AnimationAPP {

namespace media { struct HardwareCapabilities; }

struct MediaDecodeWorkerCacheConfig {
    std::size_t max_frames = 4u;
    std::size_t max_bytes = 96u * 1024u * 1024u;
};

struct MediaDecodeWorkerKey {
    std::string source_id;
    std::string resolved_path;
    std::uint64_t source_revision = 0u;
    std::uint32_t stream_index = 0u;
    MediaFrameSamplingMode sampling_mode = MediaFrameSamplingMode::StaticImage;
    std::int64_t source_frame_index = 0;
    std::int64_t cache_time_units = 0;
    double source_seconds = 0.0;

    bool operator==(const MediaDecodeWorkerKey& other) const;
};

struct MediaDecodeWorkerRequest {
    MediaDecodeWorkerKey key;
    bool allow_frame_drop = true;
    bool prefetch = false;
};

struct MediaDecodeWorkerStats {
    std::uint64_t queued = 0u;
    std::uint64_t in_flight = 0u;
    std::uint64_t ready = 0u;
    std::uint64_t stale_jobs_dropped = 0u;
    std::uint64_t stale_results_dropped = 0u;
    std::uint64_t completed = 0u;
    std::uint64_t failed = 0u;
};

enum class MediaDecodeWorkerStatus : std::uint8_t {
    Ready = 0u,
    Pending = 1u,
    Failed = 2u,
};

class MediaDecodeWorker {
public:
    explicit MediaDecodeWorker(
        std::size_t max_video_sessions = 12u,
        MediaDecodeWorkerCacheConfig cache_config = {},
        bool start_worker = true);
    ~MediaDecodeWorker();

    MediaDecodeWorker(const MediaDecodeWorker&) = delete;
    MediaDecodeWorker& operator=(const MediaDecodeWorker&) = delete;

    MediaDecodeWorkerStatus requestFrame(
        const MediaDecodeWorkerRequest& request,
        std::shared_ptr<const DecodedVideoFrame>* out_frame);
    MediaDecodeWorkerStatus waitForFrame(
        const MediaDecodeWorkerRequest& request,
        std::shared_ptr<const DecodedVideoFrame>* out_frame);
    bool hasPendingOrReadyWork() const;
    bool hasReadyResultFor(const MediaDecodeWorkerKey& key) const;
    MediaDecodeWorkerStats stats() const;
    void setHardwareCapabilities(const media::HardwareCapabilities* hardware_caps);
    void setPreferredBackend(MediaDecodeBackend backend);
    void discardSource(const std::string& source_id);
    void shutdown();

private:
    struct WorkItem {
        MediaDecodeWorkerKey key;
        bool allow_frame_drop = true;
        bool prefetch = false;
        std::uint64_t generation = 0u;
    };

    struct DecodedEntry {
        MediaDecodeWorkerKey key;
        std::shared_ptr<const DecodedVideoFrame> frame;
        std::size_t byte_size = 0u;
        std::uint64_t last_use_tick = 0u;
        bool ready_signal_consumed = false;
    };

    struct FailedEntry {
        MediaDecodeWorkerKey key;
        std::uint64_t last_use_tick = 0u;
        bool ready_signal_consumed = false;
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

    struct DiscardedSource {
        std::string source_id;
        std::uint64_t generation = 0u;
    };

    void workerMain();
    bool decode(
        const WorkItem& item,
        std::shared_ptr<const DecodedVideoFrame>* out_frame);
    MediaDecodeSession* acquireVideoSession(const MediaDecodeWorkerKey& key);
    static bool sameDecodeStream(
        const MediaDecodeWorkerKey& lhs,
        const MediaDecodeWorkerKey& rhs);
    static bool decodeKeyAfter(
        const MediaDecodeWorkerKey& lhs,
        const MediaDecodeWorkerKey& rhs);
    bool isQueuedOrInFlightLocked(const MediaDecodeWorkerKey& key) const;
    bool workItemDiscardedLocked(const WorkItem& item) const;
    DecodedEntry* findDecodedLocked(const MediaDecodeWorkerKey& key);
    FailedEntry* findFailedLocked(const MediaDecodeWorkerKey& key);
    void insertDecodedLocked(
        const MediaDecodeWorkerKey& key,
        std::shared_ptr<const DecodedVideoFrame> frame);
    void insertFailedLocked(const MediaDecodeWorkerKey& key);
    void trimDropPrefetchQueueLocked();
    void trimCacheLocked();
    static std::size_t estimateFrameBytes(const DecodedVideoFrame& frame);

    std::size_t m_max_video_sessions = 12u;
    MediaDecodeWorkerCacheConfig m_cache_config;
    mutable std::mutex m_mutex;
    std::condition_variable m_cv;
    std::thread m_worker;
    bool m_running = false;
    bool m_worker_started = false;
    std::deque<WorkItem> m_queue;
    std::optional<WorkItem> m_in_flight;
    std::vector<DecodedEntry> m_decoded_cache;
    std::vector<FailedEntry> m_failed_cache;
    std::vector<VideoSessionEntry> m_video_sessions;
    std::vector<DiscardedSource> m_discarded_sources;
    std::shared_ptr<const media::HardwareCapabilities> m_hardware_caps;
    MediaDecodeBackend m_preferred_backend = MediaDecodeBackend::None;
    std::uint64_t m_generation = 0u;
    std::uint64_t m_latest_drop_generation = 0u;
    std::uint64_t m_ready_signal_count = 0u;
    std::uint64_t m_use_tick = 1u;
    std::uint64_t m_session_use_tick = 1u;
    std::size_t m_live_bytes = 0u;
    std::size_t m_max_drop_prefetch_queue = 4u;
    MediaDecodeWorkerStats m_stats;
};

} // namespace AnimationAPP
