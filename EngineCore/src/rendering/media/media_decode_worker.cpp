#include "rendering/media/media_decode_worker.h"

#include "common/log.h"
#include "io/media/codec_capability_probe.h"
#include "rendering/render_debug.h"

#include <algorithm>
#include <utility>

namespace AnimationAPP {

namespace {

const char* decode_worker_status_name(MediaDecodeWorkerStatus status) {
    switch (status) {
    case MediaDecodeWorkerStatus::Ready:
        return "ready";
    case MediaDecodeWorkerStatus::Pending:
        return "pending";
    case MediaDecodeWorkerStatus::Failed:
        return "failed";
    }
    return "unknown";
}

} // namespace

bool MediaDecodeWorkerKey::operator==(
    const MediaDecodeWorkerKey& other) const {
    if (source_id != other.source_id ||
        resolved_path != other.resolved_path ||
        source_revision != other.source_revision ||
        stream_index != other.stream_index ||
        sampling_mode != other.sampling_mode ||
        source_frame_index != other.source_frame_index) {
        return false;
    }
    if (sampling_mode == MediaFrameSamplingMode::SourceSeconds) {
        return true;
    }
    return cache_time_units == other.cache_time_units &&
           source_seconds == other.source_seconds;
}

MediaDecodeWorker::MediaDecodeWorker(
    std::size_t max_video_sessions,
    MediaDecodeWorkerCacheConfig cache_config,
    bool start_worker)
    : m_max_video_sessions((std::max)(std::size_t{1u}, max_video_sessions)),
      m_cache_config(cache_config) {
    m_cache_config.max_frames =
        (std::max)(std::size_t{1u}, m_cache_config.max_frames);
    m_cache_config.max_bytes =
        (std::max)(std::size_t{1u}, m_cache_config.max_bytes);
    if (start_worker) {
        m_running = true;
        m_worker_started = true;
        m_worker = std::thread(&MediaDecodeWorker::workerMain, this);
    }
}

MediaDecodeWorker::~MediaDecodeWorker() {
    shutdown();
}

MediaDecodeWorkerStatus MediaDecodeWorker::requestFrame(
    const MediaDecodeWorkerRequest& request,
    std::shared_ptr<const DecodedVideoFrame>* out_frame) {
    if (out_frame) {
        out_frame->reset();
    }
    if (request.key.resolved_path.empty() ||
        request.key.sampling_mode == MediaFrameSamplingMode::StaticImage) {
        return MediaDecodeWorkerStatus::Failed;
    }

    std::lock_guard<std::mutex> lock(m_mutex);
    if (DecodedEntry* decoded = findDecodedLocked(request.key)) {
        decoded->last_use_tick = m_use_tick++;
        if (!decoded->ready_signal_consumed) {
            decoded->ready_signal_consumed = true;
            if (m_ready_signal_count > 0u) {
                --m_ready_signal_count;
            }
        }
        if (out_frame) {
            *out_frame = decoded->frame;
        }
        return MediaDecodeWorkerStatus::Ready;
    }
    if (FailedEntry* failed = findFailedLocked(request.key)) {
        failed->last_use_tick = m_use_tick++;
        if (!failed->ready_signal_consumed) {
            failed->ready_signal_consumed = true;
            if (m_ready_signal_count > 0u) {
                --m_ready_signal_count;
            }
        }
        return MediaDecodeWorkerStatus::Failed;
    }
    const bool drop_current_request =
        request.allow_frame_drop && !request.prefetch;
    const std::size_t queue_before = m_queue.size();
    bool no_drop_current_after_prefetch_prune = false;
    if (drop_current_request) {
        const auto old_size = m_queue.size();
        m_queue.erase(
            std::remove_if(
                m_queue.begin(),
                m_queue.end(),
                [&](const WorkItem& item) {
                    return !item.prefetch ||
                           !sameDecodeStream(item.key, request.key) ||
                           !decodeKeyAfter(item.key, request.key);
                }),
            m_queue.end());
        m_stats.stale_jobs_dropped +=
            static_cast<std::uint64_t>(old_size - m_queue.size());
        if (m_in_flight.has_value() &&
            m_in_flight->key == request.key &&
            !workItemDiscardedLocked(*m_in_flight)) {
            m_stats.queued = static_cast<std::uint64_t>(m_queue.size());
            if (playback_trace_enabled()) {
                ENGINE_LOG(
                    "[playback.trace] decode_worker request current_in_flight source=%s frame=%lld queue_before=%llu queue_after=%llu dropped=%llu in_flight=1",
                    request.key.source_id.c_str(),
                    static_cast<long long>(request.key.source_frame_index),
                    static_cast<unsigned long long>(queue_before),
                    static_cast<unsigned long long>(m_queue.size()),
                    static_cast<unsigned long long>(old_size - m_queue.size()));
            }
            return MediaDecodeWorkerStatus::Pending;
        }
    } else if (!request.allow_frame_drop && !request.prefetch) {
        const auto old_size = m_queue.size();
        m_queue.erase(
            std::remove_if(
                m_queue.begin(),
                m_queue.end(),
                [&](const WorkItem& item) {
                    return item.prefetch &&
                           (!sameDecodeStream(item.key, request.key) ||
                            !decodeKeyAfter(item.key, request.key));
                }),
            m_queue.end());
        m_stats.stale_jobs_dropped +=
            static_cast<std::uint64_t>(old_size - m_queue.size());
        m_stats.queued = static_cast<std::uint64_t>(m_queue.size());
        no_drop_current_after_prefetch_prune =
            old_size != m_queue.size() &&
            std::none_of(
                m_queue.begin(),
                m_queue.end(),
                [](const WorkItem& item) { return !item.prefetch; });
        if (playback_trace_enabled() && old_size != m_queue.size()) {
            ENGINE_LOG(
                "[playback.trace] decode_worker no_drop_prune_prefetch source=%s frame=%lld queue_before=%llu queue_after=%llu dropped=%llu",
                request.key.source_id.c_str(),
                static_cast<long long>(request.key.source_frame_index),
                static_cast<unsigned long long>(old_size),
                static_cast<unsigned long long>(m_queue.size()),
                static_cast<unsigned long long>(old_size - m_queue.size()));
        }
        if (isQueuedOrInFlightLocked(request.key)) {
            return MediaDecodeWorkerStatus::Pending;
        }
    } else if (isQueuedOrInFlightLocked(request.key)) {
        if (playback_trace_enabled() && request.prefetch) {
            ENGINE_LOG(
                "[playback.trace] decode_worker request duplicate_prefetch source=%s frame=%lld queued=%llu in_flight=%d",
                request.key.source_id.c_str(),
                static_cast<long long>(request.key.source_frame_index),
                static_cast<unsigned long long>(m_queue.size()),
                m_in_flight.has_value() ? 1 : 0);
        }
        return MediaDecodeWorkerStatus::Pending;
    }

    WorkItem item;
    item.key = request.key;
    item.allow_frame_drop = request.allow_frame_drop;
    item.prefetch = request.prefetch;
    item.generation = ++m_generation;
    if (drop_current_request) {
        m_latest_drop_generation = item.generation;
        m_queue.push_front(std::move(item));
    } else if (no_drop_current_after_prefetch_prune) {
        m_queue.push_front(std::move(item));
    } else {
        m_queue.push_back(std::move(item));
    }
    if (request.allow_frame_drop && request.prefetch) {
        trimDropPrefetchQueueLocked();
    }
    m_stats.queued = static_cast<std::uint64_t>(m_queue.size());
    if (playback_trace_enabled() &&
        (drop_current_request || request.prefetch)) {
        ENGINE_LOG(
            "[playback.trace] decode_worker enqueue kind=%s source=%s frame=%lld queue_before=%llu queue_after=%llu in_flight=%d generation=%llu latest_drop_generation=%llu stale_jobs=%llu",
            drop_current_request ? "current" : "prefetch",
            request.key.source_id.c_str(),
            static_cast<long long>(request.key.source_frame_index),
            static_cast<unsigned long long>(queue_before),
            static_cast<unsigned long long>(m_queue.size()),
            m_in_flight.has_value() ? 1 : 0,
            static_cast<unsigned long long>(m_generation),
            static_cast<unsigned long long>(m_latest_drop_generation),
            static_cast<unsigned long long>(m_stats.stale_jobs_dropped));
    }
    m_cv.notify_one();
    return MediaDecodeWorkerStatus::Pending;
}

MediaDecodeWorkerStatus MediaDecodeWorker::waitForFrame(
    const MediaDecodeWorkerRequest& request,
    std::shared_ptr<const DecodedVideoFrame>* out_frame) {
    MediaDecodeWorkerStatus status = requestFrame(request, out_frame);
    if (status != MediaDecodeWorkerStatus::Pending) {
        if (playback_trace_enabled()) {
            ENGINE_LOG(
                "[playback.trace] decode_worker wait immediate status=%s source=%s frame=%lld",
                decode_worker_status_name(status),
                request.key.source_id.c_str(),
                static_cast<long long>(request.key.source_frame_index));
        }
        return status;
    }

    std::unique_lock<std::mutex> lock(m_mutex);
    const auto ready = [&] {
        return !m_running ||
               findDecodedLocked(request.key) != nullptr ||
               findFailedLocked(request.key) != nullptr;
    };
    m_cv.wait(lock, ready);
    if (DecodedEntry* decoded = findDecodedLocked(request.key)) {
        decoded->last_use_tick = m_use_tick++;
        if (!decoded->ready_signal_consumed) {
            decoded->ready_signal_consumed = true;
            if (m_ready_signal_count > 0u) {
                --m_ready_signal_count;
            }
        }
        if (out_frame) {
            *out_frame = decoded->frame;
        }
        if (playback_trace_enabled()) {
            ENGINE_LOG(
                "[playback.trace] decode_worker wait completed status=ready source=%s frame=%lld queued=%llu in_flight=%d ready=%llu",
                request.key.source_id.c_str(),
                static_cast<long long>(request.key.source_frame_index),
                static_cast<unsigned long long>(m_queue.size()),
                m_in_flight.has_value() ? 1 : 0,
                static_cast<unsigned long long>(m_ready_signal_count));
        }
        return MediaDecodeWorkerStatus::Ready;
    }
    if (FailedEntry* failed = findFailedLocked(request.key)) {
        failed->last_use_tick = m_use_tick++;
        if (!failed->ready_signal_consumed) {
            failed->ready_signal_consumed = true;
            if (m_ready_signal_count > 0u) {
                --m_ready_signal_count;
            }
        }
    }
    if (playback_trace_enabled()) {
        ENGINE_LOG(
            "[playback.trace] decode_worker wait completed status=failed source=%s frame=%lld queued=%llu in_flight=%d ready=%llu running=%d",
            request.key.source_id.c_str(),
            static_cast<long long>(request.key.source_frame_index),
            static_cast<unsigned long long>(m_queue.size()),
            m_in_flight.has_value() ? 1 : 0,
            static_cast<unsigned long long>(m_ready_signal_count),
            m_running ? 1 : 0);
    }
    return MediaDecodeWorkerStatus::Failed;
}

bool MediaDecodeWorker::hasPendingOrReadyWork() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return !m_queue.empty() || m_in_flight.has_value() ||
           m_ready_signal_count > 0u;
}

bool MediaDecodeWorker::hasReadyResultFor(
    const MediaDecodeWorkerKey& key) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    for (const DecodedEntry& entry : m_decoded_cache) {
        if (entry.key == key && !entry.ready_signal_consumed) {
            return true;
        }
    }
    for (const FailedEntry& entry : m_failed_cache) {
        if (entry.key == key && !entry.ready_signal_consumed) {
            return true;
        }
    }
    return false;
}

MediaDecodeWorkerStats MediaDecodeWorker::stats() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    MediaDecodeWorkerStats stats = m_stats;
    stats.queued = static_cast<std::uint64_t>(m_queue.size());
    stats.in_flight = m_in_flight.has_value() ? 1u : 0u;
    stats.ready = m_ready_signal_count;
    return stats;
}

void MediaDecodeWorker::setHardwareCapabilities(
    const media::HardwareCapabilities* hardware_caps) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_hardware_caps = hardware_caps
        ? std::make_shared<media::HardwareCapabilities>(*hardware_caps)
        : nullptr;
    for (const FailedEntry& failed : m_failed_cache) {
        if (!failed.ready_signal_consumed && m_ready_signal_count > 0u) {
            --m_ready_signal_count;
        }
    }
    m_failed_cache.clear();
}

void MediaDecodeWorker::setPreferredBackend(MediaDecodeBackend backend) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_preferred_backend == backend) {
        return;
    }
    m_preferred_backend = backend;
    m_video_sessions.clear();
    for (const FailedEntry& failed : m_failed_cache) {
        if (!failed.ready_signal_consumed && m_ready_signal_count > 0u) {
            --m_ready_signal_count;
        }
    }
    m_failed_cache.clear();
}

void MediaDecodeWorker::discardSource(const std::string& source_id) {
    if (source_id.empty()) {
        return;
    }

    std::lock_guard<std::mutex> lock(m_mutex);
    const std::uint64_t discard_generation = ++m_generation;
    const auto matches_source = [&](const MediaDecodeWorkerKey& key) {
        return key.source_id == source_id;
    };

    const auto queue_before = m_queue.size();
    m_queue.erase(
        std::remove_if(
            m_queue.begin(),
            m_queue.end(),
            [&](const WorkItem& item) { return matches_source(item.key); }),
        m_queue.end());
    m_stats.stale_jobs_dropped +=
        static_cast<std::uint64_t>(queue_before - m_queue.size());
    m_stats.queued = static_cast<std::uint64_t>(m_queue.size());

    bool has_in_flight_match = false;
    if (m_in_flight.has_value() && matches_source(m_in_flight->key)) {
        has_in_flight_match = true;
        m_discarded_sources.push_back(DiscardedSource{
            source_id,
            discard_generation,
        });
        while (m_discarded_sources.size() > 64u) {
            m_discarded_sources.erase(m_discarded_sources.begin());
        }
    }

    auto decoded_it = m_decoded_cache.begin();
    while (decoded_it != m_decoded_cache.end()) {
        if (!matches_source(decoded_it->key)) {
            ++decoded_it;
            continue;
        }
        if (!decoded_it->ready_signal_consumed && m_ready_signal_count > 0u) {
            --m_ready_signal_count;
        }
        m_live_bytes -= (std::min)(m_live_bytes, decoded_it->byte_size);
        decoded_it = m_decoded_cache.erase(decoded_it);
    }

    auto failed_it = m_failed_cache.begin();
    while (failed_it != m_failed_cache.end()) {
        if (!matches_source(failed_it->key)) {
            ++failed_it;
            continue;
        }
        if (!failed_it->ready_signal_consumed && m_ready_signal_count > 0u) {
            --m_ready_signal_count;
        }
        failed_it = m_failed_cache.erase(failed_it);
    }

    for (VideoSessionEntry& entry : m_video_sessions) {
        if (entry.valid && entry.source_id == source_id) {
            entry.session.reset();
            entry.valid = false;
        }
    }

    if (has_in_flight_match) {
        m_cv.notify_all();
    }
}

void MediaDecodeWorker::shutdown() {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_running = false;
        m_queue.clear();
    }
    m_cv.notify_all();
    if (m_worker.joinable()) {
        m_worker.join();
    }
    std::lock_guard<std::mutex> lock(m_mutex);
    m_worker_started = false;
    m_in_flight.reset();
    m_decoded_cache.clear();
    m_failed_cache.clear();
    m_video_sessions.clear();
    m_discarded_sources.clear();
    m_ready_signal_count = 0u;
    m_live_bytes = 0u;
}

void MediaDecodeWorker::workerMain() {
    while (true) {
        WorkItem item;
        {
            std::unique_lock<std::mutex> lock(m_mutex);
            m_cv.wait(lock, [this] {
                return !m_running || !m_queue.empty();
            });
            if (!m_running && m_queue.empty()) {
                return;
            }
            item = std::move(m_queue.front());
            m_queue.pop_front();
            m_in_flight = item;
            m_stats.queued = static_cast<std::uint64_t>(m_queue.size());
            m_stats.in_flight = 1u;
        }

        std::shared_ptr<const DecodedVideoFrame> frame;
        const bool decoded = decode(item, &frame);

        {
            std::lock_guard<std::mutex> lock(m_mutex);
            if (workItemDiscardedLocked(item)) {
                ++m_stats.stale_results_dropped;
            } else if (item.allow_frame_drop &&
                !item.prefetch &&
                item.generation < m_latest_drop_generation) {
                ++m_stats.stale_results_dropped;
            } else if (decoded) {
                insertDecodedLocked(item.key, std::move(frame));
                ++m_stats.completed;
            } else {
                insertFailedLocked(item.key);
                ++m_stats.failed;
            }
            if (m_in_flight.has_value() &&
                m_in_flight->generation == item.generation) {
                m_in_flight.reset();
            }
            m_stats.in_flight = m_in_flight.has_value() ? 1u : 0u;
        }
        m_cv.notify_all();
    }
}

bool MediaDecodeWorker::decode(
    const WorkItem& item,
    std::shared_ptr<const DecodedVideoFrame>* out_frame) {
    if (!out_frame) {
        return false;
    }
    MediaDecodeSession* session = acquireVideoSession(item.key);
    if (!session) {
        return false;
    }
    switch (item.key.sampling_mode) {
    case MediaFrameSamplingMode::SourceSeconds:
        return session->decodeFrameAtSecondsShared(
            item.key.source_seconds, out_frame);
    case MediaFrameSamplingMode::SourceFrameIndex:
        return session->decodeFrameAtIndexShared(
            item.key.source_frame_index, out_frame);
    case MediaFrameSamplingMode::StaticImage:
        return false;
    }
    return false;
}

MediaDecodeSession* MediaDecodeWorker::acquireVideoSession(
    const MediaDecodeWorkerKey& key) {
    for (VideoSessionEntry& entry : m_video_sessions) {
        if (!entry.valid) {
            continue;
        }
        if (entry.source_id != key.source_id ||
            entry.source_revision != key.source_revision ||
            entry.stream_index != key.stream_index) {
            continue;
        }
        entry.last_use_tick = m_session_use_tick++;
        return &entry.session;
    }

    VideoSessionEntry* target = nullptr;
    if (m_video_sessions.size() < m_max_video_sessions) {
        m_video_sessions.push_back(VideoSessionEntry{});
        target = &m_video_sessions.back();
    } else {
        auto victim_it = std::min_element(
            m_video_sessions.begin(),
            m_video_sessions.end(),
            [](const VideoSessionEntry& lhs, const VideoSessionEntry& rhs) {
                return lhs.last_use_tick < rhs.last_use_tick;
            });
        if (victim_it == m_video_sessions.end()) {
            return nullptr;
        }
        victim_it->session.reset();
        target = &(*victim_it);
    }

    std::shared_ptr<const media::HardwareCapabilities> hardware_caps;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        hardware_caps = m_hardware_caps;
    }

    MediaDecodeOpenOptions open_options;
    open_options.stream_index = static_cast<std::int64_t>(key.stream_index);
    open_options.hardware_caps = hardware_caps.get();
    open_options.preferred_backend = m_preferred_backend;
    if (!target->session.openVideoFile(key.resolved_path, open_options)) {
        ENGINE_LOG_ERROR(
            "MediaDecodeWorker::acquireVideoSession - failed to open %s",
            key.resolved_path.c_str());
        target->valid = false;
        return nullptr;
    }
    target->source_id = key.source_id;
    target->resolved_path = key.resolved_path;
    target->source_revision = key.source_revision;
    target->stream_index = key.stream_index;
    target->last_use_tick = m_session_use_tick++;
    target->valid = true;
    return &target->session;
}

bool MediaDecodeWorker::sameDecodeStream(
    const MediaDecodeWorkerKey& lhs,
    const MediaDecodeWorkerKey& rhs) {
    return lhs.source_id == rhs.source_id &&
           lhs.resolved_path == rhs.resolved_path &&
           lhs.source_revision == rhs.source_revision &&
           lhs.stream_index == rhs.stream_index &&
           lhs.sampling_mode == rhs.sampling_mode;
}

bool MediaDecodeWorker::decodeKeyAfter(
    const MediaDecodeWorkerKey& lhs,
    const MediaDecodeWorkerKey& rhs) {
    if (!sameDecodeStream(lhs, rhs)) {
        return false;
    }
    switch (lhs.sampling_mode) {
    case MediaFrameSamplingMode::SourceFrameIndex:
    case MediaFrameSamplingMode::SourceSeconds:
        return lhs.source_frame_index > rhs.source_frame_index;
    case MediaFrameSamplingMode::StaticImage:
        return false;
    }
    return lhs.cache_time_units > rhs.cache_time_units;
}

bool MediaDecodeWorker::isQueuedOrInFlightLocked(
    const MediaDecodeWorkerKey& key) const {
    if (m_in_flight.has_value() &&
        m_in_flight->key == key &&
        !workItemDiscardedLocked(*m_in_flight)) {
        return true;
    }
    return std::any_of(
        m_queue.begin(),
        m_queue.end(),
        [&](const WorkItem& item) {
            return item.key == key;
        });
}

bool MediaDecodeWorker::workItemDiscardedLocked(const WorkItem& item) const {
    for (const DiscardedSource& discarded : m_discarded_sources) {
        if (discarded.source_id == item.key.source_id &&
            item.generation <= discarded.generation) {
            return true;
        }
    }
    return false;
}

MediaDecodeWorker::DecodedEntry* MediaDecodeWorker::findDecodedLocked(
    const MediaDecodeWorkerKey& key) {
    for (DecodedEntry& entry : m_decoded_cache) {
        if (entry.key == key) {
            return &entry;
        }
    }
    return nullptr;
}

MediaDecodeWorker::FailedEntry* MediaDecodeWorker::findFailedLocked(
    const MediaDecodeWorkerKey& key) {
    for (FailedEntry& entry : m_failed_cache) {
        if (entry.key == key) {
            return &entry;
        }
    }
    return nullptr;
}

void MediaDecodeWorker::insertDecodedLocked(
    const MediaDecodeWorkerKey& key,
    std::shared_ptr<const DecodedVideoFrame> frame) {
    if (!frame) {
        return;
    }
    if (DecodedEntry* existing = findDecodedLocked(key)) {
        m_live_bytes -= (std::min)(m_live_bytes, existing->byte_size);
        existing->frame = std::move(frame);
        existing->byte_size = estimateFrameBytes(*existing->frame);
        existing->last_use_tick = m_use_tick++;
        existing->ready_signal_consumed = false;
        m_live_bytes += existing->byte_size;
        ++m_ready_signal_count;
        trimCacheLocked();
        return;
    }
    DecodedEntry entry;
    entry.key = key;
    entry.frame = std::move(frame);
    entry.byte_size = estimateFrameBytes(*entry.frame);
    entry.last_use_tick = m_use_tick++;
    m_live_bytes += entry.byte_size;
    m_decoded_cache.push_back(std::move(entry));
    ++m_ready_signal_count;
    trimCacheLocked();
}

void MediaDecodeWorker::insertFailedLocked(const MediaDecodeWorkerKey& key) {
    if (findFailedLocked(key)) {
        return;
    }
    FailedEntry entry;
    entry.key = key;
    entry.last_use_tick = m_use_tick++;
    m_failed_cache.push_back(std::move(entry));
    ++m_ready_signal_count;
    while (m_failed_cache.size() > m_cache_config.max_frames) {
        if (!m_failed_cache.front().ready_signal_consumed &&
            m_ready_signal_count > 0u) {
            --m_ready_signal_count;
        }
        m_failed_cache.erase(m_failed_cache.begin());
    }
}

void MediaDecodeWorker::trimDropPrefetchQueueLocked() {
    std::size_t prefetch_count = 0u;
    for (const WorkItem& item : m_queue) {
        if (item.allow_frame_drop && item.prefetch) {
            ++prefetch_count;
        }
    }
    while (prefetch_count > m_max_drop_prefetch_queue) {
        auto victim_it = std::find_if(
            m_queue.begin(),
            m_queue.end(),
            [](const WorkItem& item) {
                return item.allow_frame_drop && item.prefetch;
            });
        if (victim_it == m_queue.end()) {
            return;
        }
        m_queue.erase(victim_it);
        --prefetch_count;
        ++m_stats.stale_jobs_dropped;
    }
}

void MediaDecodeWorker::trimCacheLocked() {
    while ((!m_decoded_cache.empty() &&
            m_decoded_cache.size() > m_cache_config.max_frames) ||
           m_live_bytes > m_cache_config.max_bytes) {
        auto victim_it = std::min_element(
            m_decoded_cache.begin(),
            m_decoded_cache.end(),
            [](const DecodedEntry& lhs, const DecodedEntry& rhs) {
                return lhs.last_use_tick < rhs.last_use_tick;
            });
        if (victim_it == m_decoded_cache.end()) {
            return;
        }
        if (!victim_it->ready_signal_consumed &&
            m_ready_signal_count > 0u) {
            --m_ready_signal_count;
        }
        m_live_bytes -= (std::min)(m_live_bytes, victim_it->byte_size);
        m_decoded_cache.erase(victim_it);
    }
}

std::size_t MediaDecodeWorker::estimateFrameBytes(
    const DecodedVideoFrame& frame) {
    return frame.payloadByteSize();
}

} // namespace AnimationAPP
