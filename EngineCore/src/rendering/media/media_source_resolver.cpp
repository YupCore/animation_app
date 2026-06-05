#include "rendering/media/media_source_resolver.h"

#include "core/numeric_utils.h"
#include "io/media_decoder.h"
#include "platform/log.h"
#include "rendering/render_debug.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <vector>

namespace AnimationAPP {

namespace {

constexpr std::uint64_t kSourceValidationIntervalTicks = 60u;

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

std::uint64_t hash_string64(const std::string& value) {
    std::uint64_t hash = kHashSeed64;
    for (unsigned char ch : value) {
        hash = hash_combine(hash, static_cast<std::uint64_t>(ch));
    }
    return hash;
}

std::uint64_t hash_revision(const AssetFileRevision& revision) {
    if (!revision.valid) {
        return 0u;
    }
    std::uint64_t hash = kHashSeed64;
    hash = hash_combine(hash, revision.size_bytes);
    hash = hash_combine(hash, static_cast<std::uint64_t>(revision.mtime_ns));
    return hash;
}

std::uint64_t make_runtime_source_revision(
    const std::string& source_id,
    std::uint64_t content_revision_hint,
    const AssetFileRevision& live_revision) {
    std::uint64_t hash = hash_string64(source_id);
    hash = hash_combine(hash, content_revision_hint);
    if (live_revision.valid) {
        hash = hash_combine(hash, hash_revision(live_revision));
    }
    return hash;
}

bool build_media_layer_composite_state(
    const Layer& layer,
    const Composition& composition,
    const MediaLayerContent& content,
    FrameTime frame,
    LayerCompositeState* out_state) {
    if (!out_state || content.width == 0u || content.height == 0u) {
        return false;
    }

    const EvaluatedLayerProperties properties =
        evaluate_layer_properties(layer, frame);
    const LayerTransform& transform = properties.transform;
    out_state->layer_id = layer.id;
    out_state->opacity = std::clamp(properties.opacity, 0.0f, 1.0f);
    out_state->source_width = content.width;
    out_state->source_height = content.height;
    out_state->source_origin = glm::vec2(0.0f);
    out_state->source_texture_width = content.width;
    out_state->source_texture_height = content.height;

    glm::mat3 translation_to_position(1.0f);
    translation_to_position[2][0] = transform.position[0];
    translation_to_position[2][1] = transform.position[1];

    glm::mat3 translation_to_center(1.0f);
    translation_to_center[2][0] =
        (static_cast<float>(composition.width) - static_cast<float>(content.width)) * 0.5f;
    translation_to_center[2][1] =
        (static_cast<float>(composition.height) - static_cast<float>(content.height)) * 0.5f;

    glm::mat3 translation_to_anchor(1.0f);
    translation_to_anchor[2][0] = transform.anchor[0];
    translation_to_anchor[2][1] = transform.anchor[1];

    const float c = std::cos(transform.rotation_radians);
    const float s = std::sin(transform.rotation_radians);
    glm::mat3 rotation(1.0f);
    rotation[0][0] = c;
    rotation[1][0] = -s;
    rotation[0][1] = s;
    rotation[1][1] = c;

    glm::mat3 scale(1.0f);
    scale[0][0] = transform.scale[0];
    scale[1][1] = transform.scale[1];

    glm::mat3 translation_from_anchor(1.0f);
    translation_from_anchor[2][0] = -transform.anchor[0];
    translation_from_anchor[2][1] = -transform.anchor[1];

    const glm::mat3 layer_to_composition =
        translation_to_center *
        translation_to_position *
        translation_to_anchor *
        rotation *
        scale *
        translation_from_anchor;
    const float determinant = glm::determinant(layer_to_composition);
    if (std::abs(determinant) <= std::numeric_limits<float>::epsilon()) {
        return false;
    }

    out_state->composition_to_layer = glm::inverse(layer_to_composition);
    return true;
}

double composition_frame_offset(
    const Layer& layer,
    FrameTime frame) {
    return frame.to_frame_double() -
           static_cast<double>(layer.frame_range.start_frame);
}

double composition_fps_value(const Composition& composition) {
    if (composition.fps_num == 0u || composition.fps_den == 0u) {
        return 0.0;
    }
    return static_cast<double>(composition.fps_num) /
           static_cast<double>(composition.fps_den);
}

bool media_frame_index_in_range(
    const MediaLayerContent& content,
    std::int64_t source_frame_index) {
    return source_frame_index >= content.source_in_frame &&
           source_frame_index < content.source_out_frame_exclusive;
}

bool media_seconds_in_range(
    const MediaLayerContent& content,
    double source_seconds) {
    return std::isfinite(source_seconds) &&
           source_seconds >= content.source_in_seconds &&
           source_seconds < content.source_out_seconds;
}

bool same_video_source(
    const MediaDecodeWorkerKey& lhs,
    const MediaDecodeWorkerKey& rhs) {
    return lhs.source_id == rhs.source_id &&
           lhs.resolved_path == rhs.resolved_path &&
           lhs.source_revision == rhs.source_revision &&
           lhs.stream_index == rhs.stream_index;
}

MediaDecodeWorkerKey make_video_decode_key(
    const MediaLayerSourceResult& source,
    const MediaFrameRequest& request) {
    MediaDecodeWorkerKey key;
    key.source_id = source.sample_source_id;
    key.resolved_path = source.sample_resolved_path;
    key.source_revision = source.sample_source_revision;
    key.stream_index = source.content ? source.content->stream_index : 0u;
    key.sampling_mode = request.sampling_mode;
    key.source_frame_index = request.source_frame_index;
    key.cache_time_units = request.cache_time_units;
    key.source_seconds = request.source_seconds;
    return key;
}

std::int64_t source_seconds_to_frame_index(
    const MediaLayerContent& content,
    double source_seconds) {
    if (!std::isfinite(source_seconds) ||
        source_seconds < 0.0 ||
        content.source_fps_num == 0u ||
        content.source_fps_den == 0u) {
        return -1;
    }
    const double source_fps =
        static_cast<double>(content.source_fps_num) /
        static_cast<double>(content.source_fps_den);
    return static_cast<std::int64_t>(
        std::floor(source_seconds * source_fps + 1e-6));
}

bool fill_video_seconds_request(
    const MediaLayerContent& content,
    double source_seconds,
    MediaFrameRequest* out_request) {
    if (!out_request || !media_seconds_in_range(content, source_seconds)) {
        return false;
    }
    const std::int64_t source_frame_index =
        source_seconds_to_frame_index(content, source_seconds);
    if (source_frame_index < 0) {
        return false;
    }
    out_request->sampling_mode = MediaFrameSamplingMode::SourceSeconds;
    out_request->source_seconds = source_seconds;
    out_request->source_frame_index = source_frame_index;
    out_request->cache_time_units = source_frame_index;
    return true;
}

bool map_frame_stretch_request(
    const Layer& layer,
    const MediaLayerContent& content,
    FrameTime frame,
    MediaFrameRequest* out_request) {
    const double layer_length =
        static_cast<double>(
            layer.frame_range.end_frame_exclusive - layer.frame_range.start_frame);
    if (layer_length <= 0.0) {
        return false;
    }
    const double layer_offset = std::clamp(
        composition_frame_offset(layer, frame),
        0.0,
        std::max(0.0, layer_length - 1.0));
    const double t = layer_offset / layer_length;

    if (content.source_type == MediaSourceType::Video &&
        content.source_fps_num > 0u &&
        content.source_fps_den > 0u) {
        const double source_seconds =
            content.source_in_seconds +
            (content.source_out_seconds - content.source_in_seconds) * t;
        return fill_video_seconds_request(content, source_seconds, out_request);
    }

    const double source_frame =
        static_cast<double>(content.source_in_frame) +
        static_cast<double>(
            content.source_out_frame_exclusive - content.source_in_frame) * t;
    const std::int64_t resolved_frame =
        static_cast<std::int64_t>(std::floor(source_frame + 1e-6));
    if (!media_frame_index_in_range(content, resolved_frame)) {
        return false;
    }
    out_request->sampling_mode = MediaFrameSamplingMode::SourceFrameIndex;
    out_request->source_frame_index = resolved_frame;
    out_request->cache_time_units = resolved_frame;
    return true;
}

} // namespace

const char* media_layer_runtime_status_name(MediaLayerRuntimeStatus status) {
    switch (status) {
    case MediaLayerRuntimeStatus::Empty:
        return "empty";
    case MediaLayerRuntimeStatus::Ready:
        return "ready";
    case MediaLayerRuntimeStatus::MissingSource:
        return "missing_source";
    case MediaLayerRuntimeStatus::MissingFrame:
        return "missing_frame";
    case MediaLayerRuntimeStatus::DecodeFailed:
        return "decode_failed";
    }
    return "unknown";
}

bool map_media_frame_request(
    const Composition& composition,
    const Layer& layer,
    const MediaLayerContent& content,
    FrameTime frame,
    MediaFrameRequest* out_request) {
    if (!out_request || !layer.frame_range.contains(frame) ||
        !media_content_schema_valid(content)) {
        return false;
    }

    *out_request = MediaFrameRequest{};
    if (content.source_type == MediaSourceType::StaticImage) {
        out_request->sampling_mode = MediaFrameSamplingMode::StaticImage;
        return true;
    }

    if (content.timing_mode == MediaTimingMode::StretchToLayerRange) {
        return map_frame_stretch_request(layer, content, frame, out_request);
    }

    const double layer_offset = composition_frame_offset(layer, frame);
    if (layer_offset < 0.0) {
        return false;
    }

    if (content.timing_mode == MediaTimingMode::PreserveSourceTiming) {
        const double composition_fps = composition_fps_value(composition);
        if (composition_fps <= 0.0) {
            return false;
        }
        const double composition_seconds = layer_offset / composition_fps;
        const double source_seconds =
            content.source_in_seconds +
            composition_seconds * static_cast<double>(content.playback_rate);
        return fill_video_seconds_request(content, source_seconds, out_request);
    }

    double frame_rate = 0.0;
    switch (content.timing_mode) {
    case MediaTimingMode::UseCompositionFps:
        frame_rate = 1.0;
        break;
    case MediaTimingMode::InterpretAsFps: {
        const double composition_fps = composition_fps_value(composition);
        const double interpret_fps =
            content.interpret_fps_num > 0u && content.interpret_fps_den > 0u
                ? static_cast<double>(content.interpret_fps_num) /
                      static_cast<double>(content.interpret_fps_den)
                : 0.0;
        if (composition_fps <= 0.0 || interpret_fps <= 0.0) {
            return false;
        }
        frame_rate = interpret_fps / composition_fps;
        break;
    }
    case MediaTimingMode::PreserveSourceTiming:
    case MediaTimingMode::StretchToLayerRange:
        break;
    }

    const double source_frame =
        static_cast<double>(content.source_in_frame) +
        layer_offset * frame_rate * static_cast<double>(content.playback_rate);
    const std::int64_t resolved_frame =
        static_cast<std::int64_t>(std::floor(source_frame + 1e-6));
    if (!media_frame_index_in_range(content, resolved_frame)) {
        return false;
    }
    out_request->sampling_mode = MediaFrameSamplingMode::SourceFrameIndex;
    out_request->source_frame_index = resolved_frame;
    out_request->cache_time_units = resolved_frame;
    return true;
}

MediaSourceResolver::MediaSourceResolver(
    AssetResolver* asset_resolver,
    std::size_t max_video_sessions,
    std::size_t resolved_source_budget)
    : m_asset_resolver(asset_resolver ? asset_resolver : &AssetResolver::instance()),
      m_decode_worker((std::max)(std::size_t{1u}, max_video_sessions)),
      m_resolved_source_budget((std::max)(std::size_t{1u}, resolved_source_budget)) {}

bool MediaSourceResolver::resolveSource(
    const std::string& uri_text,
    std::uint64_t content_revision_hint,
    MediaSourceResolver::ResolvedSourceEntry** out_entry) {
    if (out_entry) {
        *out_entry = nullptr;
    }

    auto entry_it = std::find_if(
        m_resolved_sources.begin(),
        m_resolved_sources.end(),
        [&](const MediaSourceResolver::ResolvedSourceEntry& entry) {
            return entry.valid &&
                   entry.uri_text == uri_text &&
                   entry.content_revision_hint == content_revision_hint;
        });
    if (entry_it == m_resolved_sources.end()) {
        if (m_resolved_sources.size() >= m_resolved_source_budget) {
            auto victim_it = std::min_element(
                m_resolved_sources.begin(),
                m_resolved_sources.end(),
                [](const MediaSourceResolver::ResolvedSourceEntry& lhs,
                   const MediaSourceResolver::ResolvedSourceEntry& rhs) {
                    return lhs.last_use_tick < rhs.last_use_tick;
                });
            if (victim_it != m_resolved_sources.end()) {
                m_resolved_sources.erase(victim_it);
            }
        }
        m_resolved_sources.push_back(MediaSourceResolver::ResolvedSourceEntry{});
        entry_it = std::prev(m_resolved_sources.end());
        entry_it->uri_text = uri_text;
        entry_it->content_revision_hint = content_revision_hint;
        entry_it->valid = true;
    }

    MediaSourceResolver::ResolvedSourceEntry& entry = *entry_it;
    entry.last_use_tick = m_use_tick;
    const bool needs_validation =
        entry.last_validation_tick == 0u ||
        (m_use_tick - entry.last_validation_tick) >= kSourceValidationIntervalTicks;
    if (!needs_validation) {
        ++m_use_tick;
        if (out_entry) {
            *out_entry = &entry;
        }
        return entry.status == MediaLayerRuntimeStatus::Ready;
    }

    entry.source_id = uri_text;
    entry.resolved_path.clear();
    entry.status_detail.clear();
    entry.runtime_revision = 0u;
    entry.status = MediaLayerRuntimeStatus::MissingSource;
    entry.is_local = false;

    if (uri_text.empty()) {
        entry.status_detail = "empty media uri";
        entry.last_validation_tick = m_use_tick++;
        if (out_entry) {
            *out_entry = &entry;
        }
        return false;
    }

    const AssetURI uri = AssetURI::parse(uri_text);
    if (!uri.isValid()) {
        entry.status_detail = "invalid media uri";
        entry.last_validation_tick = m_use_tick++;
        if (out_entry) {
            *out_entry = &entry;
        }
        return false;
    }

    entry.is_local = uri.isLocal();
    entry.resolved_path = m_asset_resolver->resolve(uri);
    if (entry.resolved_path.empty()) {
        entry.status_detail = "unresolved media uri";
        entry.last_validation_tick = m_use_tick++;
        if (out_entry) {
            *out_entry = &entry;
        }
        return false;
    }

    AssetFileRevision live_revision;
    if (uri.isLocal()) {
        live_revision = m_asset_resolver->sourceFileRevision(uri);
        if (!live_revision.valid) {
            entry.status_detail = "missing local source";
            entry.last_validation_tick = m_use_tick++;
            if (out_entry) {
                *out_entry = &entry;
            }
            return false;
        }
    }

    entry.runtime_revision = make_runtime_source_revision(
        entry.source_id,
        content_revision_hint,
        live_revision);
    entry.status = MediaLayerRuntimeStatus::Ready;
    entry.last_validation_tick = m_use_tick++;
    if (out_entry) {
        *out_entry = &entry;
    }
    return true;
}

bool MediaSourceResolver::populateSampleSource(
    MediaLayerSourceResult* out_source) {
    if (!out_source || !out_source->content) {
        return false;
    }

    const MediaLayerContent& content = *out_source->content;
    switch (content.source_type) {
    case MediaSourceType::StaticImage:
    case MediaSourceType::Video:
        out_source->sample_source_id = out_source->source_id;
        out_source->sample_resolved_path = out_source->resolved_path;
        out_source->sample_source_revision = out_source->source_revision;
        return true;
    case MediaSourceType::ImageSequence:
        break;
    }

    if (out_source->frame_request.sampling_mode !=
        MediaFrameSamplingMode::SourceFrameIndex) {
        out_source->status = MediaLayerRuntimeStatus::MissingFrame;
        out_source->status_detail = "image sequence requires frame-index sampling";
        return true;
    }

    const std::int64_t offset =
        out_source->frame_request.source_frame_index - content.source_in_frame;
    if (offset < 0 ||
        static_cast<std::size_t>(offset) >= content.sequence_entries.size()) {
        out_source->status = MediaLayerRuntimeStatus::MissingFrame;
        out_source->status_detail = "sequence frame index out of range";
        return true;
    }

    MediaSourceResolver::ResolvedSourceEntry* sample_entry = nullptr;
    if (!resolveSource(
            content.sequence_entries[static_cast<std::size_t>(offset)],
            content.source_revision,
            &sample_entry)) {
        out_source->status = MediaLayerRuntimeStatus::MissingSource;
        out_source->status_detail = sample_entry
            ? sample_entry->status_detail
            : "unresolved sequence entry";
        return true;
    }
    if (!sample_entry) {
        return false;
    }

    out_source->sample_source_id = sample_entry->source_id;
    out_source->sample_resolved_path = sample_entry->resolved_path;
    out_source->sample_source_revision = sample_entry->runtime_revision;
    return true;
}

bool MediaSourceResolver::resolveLayer(
    const Composition& composition,
    const Layer& layer,
    FrameTime frame,
    MediaLayerSourceResult* out_source) {
    if (!out_source) {
        return false;
    }
    *out_source = MediaLayerSourceResult{};

    const MediaLayerContent* content = media_content(layer);
    if (!content) {
        return false;
    }
    if (!layer.frame_range.contains(frame)) {
        return true;
    }
    if (!media_content_schema_valid(*content)) {
        out_source->layer = &layer;
        out_source->content = content;
        out_source->status = MediaLayerRuntimeStatus::DecodeFailed;
        out_source->status_detail = "invalid media layer schema";
        return true;
    }
    if (!build_media_layer_composite_state(
            layer,
            composition,
            *content,
            frame,
            &out_source->composite_state)) {
        return false;
    }

    out_source->layer = &layer;
    out_source->content = content;
    out_source->composition_id = composition.id;
    MediaSourceResolver::ResolvedSourceEntry* primary_source = nullptr;
    if (!resolveSource(
            content->primary_uri,
            content->source_revision,
            &primary_source)) {
        out_source->status =
            primary_source ? primary_source->status
                           : MediaLayerRuntimeStatus::MissingSource;
        out_source->status_detail =
            primary_source ? primary_source->status_detail
                           : "unresolved media source";
        return true;
    }
    if (!primary_source) {
        return false;
    }
    out_source->source_id = primary_source->source_id;
    out_source->resolved_path = primary_source->resolved_path;
    out_source->source_revision = primary_source->runtime_revision;
    if (!map_media_frame_request(
            composition,
            layer,
            *content,
            frame,
            &out_source->frame_request)) {
        out_source->status = MediaLayerRuntimeStatus::MissingFrame;
        out_source->status_detail = "mapped source sample out of range";
        return true;
    }
    if (!populateSampleSource(out_source)) {
        return false;
    }
    if (out_source->status != MediaLayerRuntimeStatus::Empty &&
        out_source->status != MediaLayerRuntimeStatus::Ready) {
        return true;
    }

    out_source->status = MediaLayerRuntimeStatus::Ready;
    out_source->status_detail.clear();
    return true;
}

bool MediaSourceResolver::resolveCurrentFramebuffer(
    const MediaLayerSourceResult& source,
    std::uint32_t /*quality_tier*/,
    const Framebuffer** out_source_framebuffer) {
    if (out_source_framebuffer) {
        *out_source_framebuffer = nullptr;
    }
    if (!source.layer || !source.content) {
        return true;
    }
    if (source.status != MediaLayerRuntimeStatus::Ready) {
        return true;
    }

    ImageRgba8 decoded_image;
    std::shared_ptr<const DecodedVideoFrame> decoded_frame;
    bool use_decoded_frame = false;
    const MediaLayerContent& content = *source.content;
    MediaFrameUploadKey upload_key;
    upload_key.source_id = source.sample_source_id;
    upload_key.source_revision = source.sample_source_revision;
    upload_key.stream_index = content.stream_index;
    upload_key.width = content.width;
    upload_key.height = content.height;
    upload_key.alpha_mode = content.alpha_mode;
    upload_key.sampling_mode = source.frame_request.sampling_mode;
    upload_key.source_frame_index = source.frame_request.source_frame_index;
    upload_key.cache_time_units = source.frame_request.cache_time_units;
    // Default to Unknown (sRGB inverse fallback). Populated from the
    // decoded frame for video sources below.
    upload_key.color_transfer = Nv12ColorTransfer::Unknown;

    switch (content.source_type) {
    case MediaSourceType::StaticImage: {
        if (const Framebuffer* cached = m_upload_cache.find(upload_key)) {
            if (out_source_framebuffer) {
                *out_source_framebuffer = cached;
            }
            return true;
        }
        if (!read_image_rgba8(
                source.sample_resolved_path.c_str(),
                &decoded_image)) {
            return false;
        }
        auto frame = std::make_shared<DecodedVideoFrame>();
        frame->width = decoded_image.width;
        frame->height = decoded_image.height;
        frame->has_yuv_planes = false;
        frame->pixels = std::move(decoded_image.pixels);
        decoded_frame = std::move(frame);
        use_decoded_frame = true;
        break;
    }
    case MediaSourceType::ImageSequence: {
        if (const Framebuffer* cached = m_upload_cache.find(upload_key)) {
            if (out_source_framebuffer) {
                *out_source_framebuffer = cached;
            }
            return true;
        }
        if (!read_image_rgba8(
                source.sample_resolved_path.c_str(),
                &decoded_image)) {
            return false;
        }
        auto frame = std::make_shared<DecodedVideoFrame>();
        frame->width = decoded_image.width;
        frame->height = decoded_image.height;
        frame->has_yuv_planes = false;
        frame->pixels = std::move(decoded_image.pixels);
        decoded_frame = std::move(frame);
        use_decoded_frame = true;
        break;
    }
    case MediaSourceType::Video: {
        MediaDecodeWorkerRequest decode_request;
        decode_request.allow_frame_drop = m_allow_frame_drop;
        decode_request.key =
            make_video_decode_key(source, source.frame_request);
        rememberActiveVideoDecodeKey(decode_request.key);
        if (const Framebuffer* cached =
                findUploadedVideoFrame(decode_request.key)) {
            if (out_source_framebuffer) {
                *out_source_framebuffer = cached;
            }
            return true;
        }
        const MediaDecodeWorkerStatus status =
            m_decode_worker.requestFrame(decode_request, &decoded_frame);
        if (status == MediaDecodeWorkerStatus::Pending) {
            if (!m_allow_frame_drop) {
                const auto wait_start = std::chrono::steady_clock::now();
                const MediaDecodeWorkerStatus wait_status =
                    m_decode_worker.waitForFrame(decode_request, &decoded_frame);
                const auto wait_end = std::chrono::steady_clock::now();
                if (playback_trace_enabled()) {
                    const std::uint64_t wait_us =
                        static_cast<std::uint64_t>(
                            std::chrono::duration_cast<std::chrono::microseconds>(
                                wait_end - wait_start)
                                .count());
                    const MediaDecodeWorkerStats stats = m_decode_worker.stats();
                    ENGINE_LOG(
                        "[playback.trace] decode_wait policy=no_drop status=%s source=%s source_frame=%lld cache_time=%lld wait_us=%llu queued=%llu in_flight=%llu ready=%llu completed=%llu failed=%llu",
                        decode_worker_status_name(wait_status),
                        source.sample_source_id.c_str(),
                        static_cast<long long>(
                            source.frame_request.source_frame_index),
                        static_cast<long long>(
                            source.frame_request.cache_time_units),
                        static_cast<unsigned long long>(wait_us),
                        static_cast<unsigned long long>(stats.queued),
                        static_cast<unsigned long long>(stats.in_flight),
                        static_cast<unsigned long long>(stats.ready),
                        static_cast<unsigned long long>(stats.completed),
                        static_cast<unsigned long long>(stats.failed));
                }
                if (wait_status == MediaDecodeWorkerStatus::Ready) {
                    upload_key.color_transfer = static_cast<Nv12ColorTransfer>(
                        static_cast<std::uint8_t>(
                            decoded_frame->color_transfer));
                    use_decoded_frame = true;
                    break;
                }
                if (wait_status == MediaDecodeWorkerStatus::Failed) {
                    return false;
                }
            }
            if (const Framebuffer* cached =
                    findLastUploadedVideoFrameForSource(decode_request.key)) {
                if (playback_trace_enabled()) {
                    const MediaDecodeWorkerStats stats = m_decode_worker.stats();
                    ENGINE_LOG(
                        "[playback.trace] decode_pending policy=drop fallback=last_uploaded source=%s source_frame=%lld cache_time=%lld queued=%llu in_flight=%llu ready=%llu stale_jobs=%llu stale_results=%llu",
                        source.sample_source_id.c_str(),
                        static_cast<long long>(
                            source.frame_request.source_frame_index),
                        static_cast<long long>(
                            source.frame_request.cache_time_units),
                        static_cast<unsigned long long>(stats.queued),
                        static_cast<unsigned long long>(stats.in_flight),
                        static_cast<unsigned long long>(stats.ready),
                        static_cast<unsigned long long>(stats.stale_jobs_dropped),
                        static_cast<unsigned long long>(stats.stale_results_dropped));
                }
                if (out_source_framebuffer) {
                    *out_source_framebuffer = cached;
                }
            } else if (playback_trace_enabled()) {
                const MediaDecodeWorkerStats stats = m_decode_worker.stats();
                ENGINE_LOG(
                    "[playback.trace] decode_pending policy=drop fallback=none source=%s source_frame=%lld cache_time=%lld queued=%llu in_flight=%llu ready=%llu stale_jobs=%llu stale_results=%llu",
                    source.sample_source_id.c_str(),
                    static_cast<long long>(
                        source.frame_request.source_frame_index),
                    static_cast<long long>(
                        source.frame_request.cache_time_units),
                    static_cast<unsigned long long>(stats.queued),
                    static_cast<unsigned long long>(stats.in_flight),
                    static_cast<unsigned long long>(stats.ready),
                    static_cast<unsigned long long>(stats.stale_jobs_dropped),
                    static_cast<unsigned long long>(stats.stale_results_dropped));
            }
            return true;
        }
        if (status == MediaDecodeWorkerStatus::Failed) {
            return false;
        }
        upload_key.color_transfer = static_cast<Nv12ColorTransfer>(
            static_cast<std::uint8_t>(decoded_frame->color_transfer));
        use_decoded_frame = true;
        break;
    }
    }

    if (!use_decoded_frame) {
        return false;
    }
    if (!decoded_frame ||
        decoded_frame->width != static_cast<int>(content.width) ||
        decoded_frame->height != static_cast<int>(content.height)) {
        ENGINE_LOG_ERROR(
            "MediaSourceResolver::resolveCurrentFramebuffer - decoded dimensions mismatch source=%s expected=%ux%u actual=%dx%d",
            source.source_id.c_str(),
            content.width,
            content.height,
            decoded_frame ? decoded_frame->width : 0,
            decoded_frame ? decoded_frame->height : 0);
        return false;
    }

    const auto upload_start = std::chrono::steady_clock::now();
    const bool uploaded =
        m_upload_cache.upload(upload_key, *decoded_frame, out_source_framebuffer);
    const auto upload_end = std::chrono::steady_clock::now();
    if (!uploaded) {
        return false;
    }
    if (playback_trace_enabled()) {
        const std::uint64_t upload_us = static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::microseconds>(
                upload_end - upload_start)
                .count());
        const std::size_t payload_bytes =
            decoded_frame->has_yuv_planes
                ? decoded_frame->plane_data.size()
                : decoded_frame->pixels.size();
        ENGINE_LOG(
            "[playback.trace] media_upload source=%s frame=%lld format=%s bytes=%llu upload_us=%llu",
            source.sample_source_id.c_str(),
            static_cast<long long>(source.frame_request.source_frame_index),
            decoded_frame->has_yuv_planes ? "yuv" : "rgba",
            static_cast<unsigned long long>(payload_bytes),
            static_cast<unsigned long long>(upload_us));
    }
    if (content.source_type == MediaSourceType::Video) {
        MediaDecodeWorkerKey decode_key =
            make_video_decode_key(source, source.frame_request);
        rememberVideoUploadKey(decode_key, upload_key);
    }
    return true;
}

void MediaSourceResolver::beginFrameResolve() {
    m_current_video_decode_keys.clear();
}

void MediaSourceResolver::prefetchPlaybackFrames(
    const MediaLayerSourceResult& source,
    const Composition& composition,
    FrameTime frame) {
    if (!m_preview_playback_active ||
        !source.layer ||
        !source.content ||
        source.content->source_type != MediaSourceType::Video ||
        source.status != MediaLayerRuntimeStatus::Ready) {
        return;
    }

    constexpr std::int64_t kLookAheadFrames = 4;
    constexpr std::int64_t kMaxLookAheadCompositionFrames = 16;
    std::uint32_t requested = 0u;
    std::uint32_t ready = 0u;
    std::uint32_t pending = 0u;
    std::uint32_t failed = 0u;
    std::uint32_t skipped_duplicate = 0u;
    const MediaDecodeWorkerKey current_key =
        make_video_decode_key(source, source.frame_request);
    std::vector<MediaDecodeWorkerKey> requested_keys;
    requested_keys.reserve(static_cast<std::size_t>(kLookAheadFrames));
    for (std::int64_t offset = 1;
         offset <= kMaxLookAheadCompositionFrames &&
         requested < static_cast<std::uint32_t>(kLookAheadFrames);
         ++offset) {
        FrameTime future_frame = frame;
        future_frame.frame_index += offset;
        MediaFrameRequest future_request;
        if (!map_media_frame_request(
                composition,
                *source.layer,
                *source.content,
                future_frame,
                &future_request)) {
            break;
        }

        MediaDecodeWorkerRequest decode_request;
        decode_request.allow_frame_drop = m_allow_frame_drop;
        decode_request.prefetch = true;
        decode_request.key = make_video_decode_key(source, future_request);
        if (decode_request.key == current_key ||
            std::any_of(
                requested_keys.begin(),
                requested_keys.end(),
                [&](const MediaDecodeWorkerKey& key) {
                    return key == decode_request.key;
                })) {
            ++skipped_duplicate;
            continue;
        }
        requested_keys.push_back(decode_request.key);
        std::shared_ptr<const DecodedVideoFrame> ignored;
        const MediaDecodeWorkerStatus status =
            m_decode_worker.requestFrame(decode_request, &ignored);
        ++requested;
        switch (status) {
        case MediaDecodeWorkerStatus::Ready:
            ++ready;
            break;
        case MediaDecodeWorkerStatus::Pending:
            ++pending;
            break;
        case MediaDecodeWorkerStatus::Failed:
            ++failed;
            break;
        }
    }
    if (playback_trace_enabled() && requested > 0u) {
        const MediaDecodeWorkerStats stats = m_decode_worker.stats();
        ENGINE_LOG(
            "[playback.trace] decode_prefetch source=%s comp_frame=%lld allow_drop=%d requested=%u ready=%u pending=%u failed=%u skipped_duplicate=%u queued=%llu in_flight=%llu worker_ready=%llu completed=%llu stale_jobs=%llu stale_results=%llu",
            source.sample_source_id.c_str(),
            static_cast<long long>(frame.frame_index),
            m_allow_frame_drop ? 1 : 0,
            requested,
            ready,
            pending,
            failed,
            skipped_duplicate,
            static_cast<unsigned long long>(stats.queued),
            static_cast<unsigned long long>(stats.in_flight),
            static_cast<unsigned long long>(stats.ready),
            static_cast<unsigned long long>(stats.completed),
            static_cast<unsigned long long>(stats.stale_jobs_dropped),
            static_cast<unsigned long long>(stats.stale_results_dropped));
    }
}

void MediaSourceResolver::shutdown() {
    m_decode_worker.shutdown();
    m_upload_cache.shutdown();
    m_resolved_sources.clear();
    m_video_uploads.clear();
    m_current_video_decode_keys.clear();
    m_use_tick = 1u;
}

void MediaSourceResolver::reloadShaders() {
    ENGINE_LOG("MediaSourceResolver::reloadShaders - reloading upload cache shaders");
    m_upload_cache.reloadShaders();
}

void MediaSourceResolver::setPreviewFrameDropPolicy(bool allow_frame_drop) {
    m_allow_frame_drop = allow_frame_drop;
}

void MediaSourceResolver::setPreviewPlaybackActive(bool active) {
    m_preview_playback_active = active;
}

bool MediaSourceResolver::hasPendingDecodeWork() const {
    for (const MediaDecodeWorkerKey& key : m_current_video_decode_keys) {
        if (m_decode_worker.hasReadyResultFor(key)) {
            return true;
        }
    }
    return false;
}

void MediaSourceResolver::rememberActiveVideoDecodeKey(
    const MediaDecodeWorkerKey& key) {
    for (const MediaDecodeWorkerKey& current_key : m_current_video_decode_keys) {
        if (current_key == key) {
            return;
        }
    }
    m_current_video_decode_keys.push_back(key);
}

const Framebuffer* MediaSourceResolver::findUploadedVideoFrame(
    const MediaDecodeWorkerKey& key) {
    for (VideoUploadEntry& entry : m_video_uploads) {
        if (!entry.valid || !(entry.decode_key == key)) {
            continue;
        }
        const Framebuffer* cached = m_upload_cache.find(entry.upload_key);
        if (!cached) {
            entry.valid = false;
            continue;
        }
        entry.last_use_tick = m_use_tick++;
        return cached;
    }
    return nullptr;
}

const Framebuffer* MediaSourceResolver::findLastUploadedVideoFrameForSource(
    const MediaDecodeWorkerKey& key) {
    VideoUploadEntry* best = nullptr;
    for (VideoUploadEntry& entry : m_video_uploads) {
        if (!entry.valid || !same_video_source(entry.decode_key, key)) {
            continue;
        }
        if (!best || entry.last_use_tick > best->last_use_tick) {
            best = &entry;
        }
    }
    while (best) {
        const Framebuffer* cached = m_upload_cache.find(best->upload_key);
        if (cached) {
            best->last_use_tick = m_use_tick++;
            return cached;
        }
        best->valid = false;
        best = nullptr;
        for (VideoUploadEntry& entry : m_video_uploads) {
            if (!entry.valid || !same_video_source(entry.decode_key, key)) {
                continue;
            }
            if (!best || entry.last_use_tick > best->last_use_tick) {
                best = &entry;
            }
        }
    }
    return nullptr;
}

void MediaSourceResolver::rememberVideoUploadKey(
    const MediaDecodeWorkerKey& decode_key,
    const MediaFrameUploadKey& upload_key) {
    for (VideoUploadEntry& entry : m_video_uploads) {
        if (!entry.valid || !(entry.decode_key == decode_key)) {
            continue;
        }
        entry.upload_key = upload_key;
        entry.last_use_tick = m_use_tick++;
        return;
    }

    VideoUploadEntry* target = nullptr;
    for (VideoUploadEntry& entry : m_video_uploads) {
        if (!entry.valid) {
            target = &entry;
            break;
        }
    }
    if (!target && m_video_uploads.size() < 32u) {
        m_video_uploads.push_back(VideoUploadEntry{});
        target = &m_video_uploads.back();
    }
    if (!target) {
        auto victim_it = std::min_element(
            m_video_uploads.begin(),
            m_video_uploads.end(),
            [](const VideoUploadEntry& lhs, const VideoUploadEntry& rhs) {
                return lhs.last_use_tick < rhs.last_use_tick;
            });
        if (victim_it == m_video_uploads.end()) {
            return;
        }
        target = &(*victim_it);
    }

    target->decode_key = decode_key;
    target->upload_key = upload_key;
    target->last_use_tick = m_use_tick++;
    target->valid = true;
}

LayerCompositeState MediaSourceResolver::compositeStateForFramebuffer(
    LayerCompositeState state,
    const Framebuffer& source_framebuffer) {
    state.source_origin = glm::vec2(0.0f);
    state.source_texture_width =
        static_cast<std::uint32_t>(source_framebuffer.getWidth());
    state.source_texture_height =
        static_cast<std::uint32_t>(source_framebuffer.getHeight());
    return state;
}

} // namespace AnimationAPP
