#include "rendering/media/media_source_resolver.h"

#include "core/numeric_utils.h"
#include "io/media_decode_session.h"
#include "platform/log.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace AnimationAPP {

namespace {

constexpr std::size_t kMaxVideoSessions = 4u;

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

bool resolve_layer_source_path(
    AssetResolver& resolver,
    const std::string& uri_text,
    std::string* out_source_id,
    std::string* out_resolved_path,
    std::uint64_t* out_source_revision,
    std::string* out_error) {
    if (out_source_id) {
        *out_source_id = uri_text;
    }
    if (out_resolved_path) {
        *out_resolved_path = std::string();
    }
    if (out_source_revision) {
        *out_source_revision = 0u;
    }
    if (out_error) {
        *out_error = std::string();
    }

    if (uri_text.empty()) {
        if (out_error) {
            *out_error = "empty media uri";
        }
        return false;
    }

    const AssetURI uri = AssetURI::parse(uri_text);
    if (!uri.isValid()) {
        if (out_error) {
            *out_error = "invalid media uri";
        }
        return false;
    }

    const std::string resolved_path = resolver.resolve(uri);
    if (resolved_path.empty()) {
        if (out_error) {
            *out_error = "unresolved media uri";
        }
        return false;
    }

    const AssetFileRevision revision = resolver.sourceFileRevision(uri);
    if (uri.isLocal() && !revision.valid) {
        if (out_error) {
            *out_error = "missing local source";
        }
        return false;
    }

    if (out_resolved_path) {
        *out_resolved_path = resolved_path;
    }
    if (out_source_revision) {
        std::uint64_t hash = hash_string64(uri.toString());
        if (revision.valid) {
            hash = hash_combine(hash, hash_revision(revision));
        }
        *out_source_revision = hash;
    }
    return true;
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
        if (!media_seconds_in_range(content, source_seconds)) {
            return false;
        }
        out_request->sampling_mode = MediaFrameSamplingMode::SourceSeconds;
        out_request->source_seconds = source_seconds;
        out_request->cache_time_units =
            static_cast<std::int64_t>(std::llround(source_seconds * 1000000.0));
        return true;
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
        if (!media_seconds_in_range(content, source_seconds)) {
            return false;
        }
        out_request->sampling_mode = MediaFrameSamplingMode::SourceSeconds;
        out_request->source_seconds = source_seconds;
        out_request->cache_time_units =
            static_cast<std::int64_t>(std::llround(source_seconds * 1000000.0));
        return true;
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

MediaSourceResolver::MediaSourceResolver(AssetResolver* asset_resolver)
    : m_asset_resolver(asset_resolver ? asset_resolver : &AssetResolver::instance()) {}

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
    if (!resolve_layer_source_path(
            *m_asset_resolver,
            content->primary_uri,
            &out_source->source_id,
            &out_source->resolved_path,
            &out_source->source_revision,
            &out_source->status_detail)) {
        out_source->status = MediaLayerRuntimeStatus::MissingSource;
        return true;
    }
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

    out_source->status = MediaLayerRuntimeStatus::Ready;
    out_source->status_detail.clear();
    return true;
}

bool MediaSourceResolver::resolveCurrentFramebuffer(
    const MediaLayerSourceResult& source,
    std::uint32_t quality_tier,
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
    const MediaLayerContent& content = *source.content;
    switch (content.source_type) {
    case MediaSourceType::StaticImage:
        if (!read_image_rgba8(source.resolved_path.c_str(), &decoded_image)) {
            return false;
        }
        break;
    case MediaSourceType::ImageSequence:
        if (!decodeSequenceFrame(source, &decoded_image)) {
            return false;
        }
        break;
    case MediaSourceType::Video: {
        MediaDecodeSession* session = acquireVideoSession(source);
        if (!session) {
            return false;
        }
        switch (source.frame_request.sampling_mode) {
        case MediaFrameSamplingMode::SourceSeconds:
            if (!session->decodeFrameAtSeconds(
                    source.frame_request.source_seconds,
                    &decoded_image)) {
                return false;
            }
            break;
        case MediaFrameSamplingMode::SourceFrameIndex:
            if (!session->decodeFrameAtIndex(
                    source.frame_request.source_frame_index,
                    &decoded_image)) {
                return false;
            }
            break;
        case MediaFrameSamplingMode::StaticImage:
            return false;
        }
        break;
    }
    }

    if (decoded_image.width != static_cast<int>(content.width) ||
        decoded_image.height != static_cast<int>(content.height)) {
        ENGINE_LOG_ERROR(
            "MediaSourceResolver::resolveCurrentFramebuffer - decoded dimensions mismatch source=%s expected=%ux%u actual=%dx%d",
            source.source_id.c_str(),
            content.width,
            content.height,
            decoded_image.width,
            decoded_image.height);
        return false;
    }

    MediaFrameUploadKey upload_key;
    upload_key.source_id = source.source_id;
    upload_key.source_revision = source.source_revision;
    upload_key.stream_index = content.stream_index;
    upload_key.quality_tier = quality_tier;
    upload_key.width = content.width;
    upload_key.height = content.height;
    upload_key.alpha_mode = content.alpha_mode;
    upload_key.sampling_mode = source.frame_request.sampling_mode;
    upload_key.source_frame_index = source.frame_request.source_frame_index;
    upload_key.cache_time_units = source.frame_request.cache_time_units;

    if (!m_upload_cache.upload(upload_key, decoded_image, out_source_framebuffer)) {
        return false;
    }
    return true;
}

void MediaSourceResolver::shutdown() {
    m_upload_cache.shutdown();
    m_video_sessions.clear();
    m_use_tick = 1u;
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

MediaDecodeSession* MediaSourceResolver::acquireVideoSession(
    const MediaLayerSourceResult& source) {
    if (!source.content) {
        return nullptr;
    }

    for (VideoSessionEntry& entry : m_video_sessions) {
        if (!entry.valid) {
            continue;
        }
        if (entry.source_id != source.source_id ||
            entry.source_revision != source.source_revision ||
            entry.stream_index != source.content->stream_index) {
            continue;
        }
        entry.last_use_tick = m_use_tick++;
        return &entry.session;
    }

    VideoSessionEntry* target = nullptr;
    if (m_video_sessions.size() < kMaxVideoSessions) {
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

    if (!target->session.openVideoFile(
            source.resolved_path,
            static_cast<std::int64_t>(source.content->stream_index))) {
        ENGINE_LOG_ERROR(
            "MediaSourceResolver::acquireVideoSession - failed to open %s",
            source.resolved_path.c_str());
        target->valid = false;
        return nullptr;
    }

    target->source_id = source.source_id;
    target->resolved_path = source.resolved_path;
    target->source_revision = source.source_revision;
    target->stream_index = source.content->stream_index;
    target->last_use_tick = m_use_tick++;
    target->valid = true;
    return &target->session;
}

bool MediaSourceResolver::decodeSequenceFrame(
    const MediaLayerSourceResult& source,
    ImageRgba8* out_image) {
    if (!source.content || !out_image) {
        return false;
    }
    const MediaLayerContent& content = *source.content;
    if (source.frame_request.sampling_mode != MediaFrameSamplingMode::SourceFrameIndex) {
        return false;
    }

    const std::int64_t offset =
        source.frame_request.source_frame_index - content.source_in_frame;
    if (offset < 0 ||
        static_cast<std::size_t>(offset) >= content.sequence_entries.size()) {
        return false;
    }

    std::string entry_source_id;
    std::string entry_path;
    std::uint64_t entry_revision = 0u;
    std::string error;
    if (!resolve_layer_source_path(
            *m_asset_resolver,
            content.sequence_entries[static_cast<std::size_t>(offset)],
            &entry_source_id,
            &entry_path,
            &entry_revision,
            &error)) {
        ENGINE_LOG_ERROR(
            "MediaSourceResolver::decodeSequenceFrame - failed to resolve entry: %s",
            error.c_str());
        return false;
    }
    return read_image_rgba8(entry_path.c_str(), out_image);
}

} // namespace AnimationAPP
