#include "engine_api.h"
#include "engine/engine_api_validation.h"
#include "engine/engine_command_handler.h"
#include "engine/engine_instance.h"
#include "platform/log.h"
#include "rendering/render_debug.h"

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <mutex>
#include <new>
#include <string>
#include <vector>

namespace {

std::mutex g_last_error_mutex;
std::string g_last_error;

void SetLastError(const std::string& message);
void ClearLastError();

AnimationAPP::EngineApiErrorSink LastErrorSink()
{
    return AnimationAPP::EngineApiErrorSink{SetLastError, ClearLastError};
}

AnimationAPP::EngineInstance* EngineFromHandle(void* handle)
{
    return static_cast<AnimationAPP::EngineInstance*>(handle);
}

EngineStatus RejectIfMediaExportActive(
    AnimationAPP::EngineInstance* engine,
    const char* context)
{
    if (!engine || !engine->isMediaExportActive()) {
        return ENGINE_STATUS_OK;
    }
    SetLastError(std::string(context) + ": media export is active");
    return ENGINE_STATUS_ENGINE_FAILURE;
}

bool AdvancePlaybackFrames(
    AnimationAPP::EngineInstance* engine,
    std::uint32_t frame_count)
{
    if (!engine || !engine->hasActiveProject() || frame_count == 0u) {
        return false;
    }
    AnimationAPP::ProjectDocument& document =
        engine->projectSession().document();
    AnimationAPP::Composition* composition =
        AnimationAPP::find_composition_by_id(
            document,
            document.active_composition_id);
    if (!composition || composition->duration_frames == 0u) {
        return false;
    }
    const std::int64_t duration =
        static_cast<std::int64_t>(composition->duration_frames);
    std::int64_t current_frame = composition->active_frame.frame_index;
    if (current_frame < 0) {
        current_frame = 0;
    } else if (current_frame >= duration) {
        current_frame %= duration;
    }
    std::int64_t next_frame =
        (current_frame + static_cast<std::int64_t>(frame_count)) % duration;
    if (next_frame < 0) {
        next_frame = 0;
    }
    if (next_frame == composition->active_frame.frame_index) {
        return false;
    }
    return engine->setActiveFrame(
        composition->id,
        AnimationAPP::FrameTime(next_frame));
}

AnimationAPP::LayerTransform LayerTransformFromEngineTransformOverride(
    const EngineTransformOverride& transform)
{
    AnimationAPP::LayerTransform native_transform;
    native_transform.anchor = {
        transform.anchor[0],
        transform.anchor[1],
    };
    native_transform.position = {
        transform.position[0],
        transform.position[1],
    };
    native_transform.scale = {
        transform.scale[0],
        transform.scale[1],
    };
    native_transform.rotation_radians = transform.rotation_radians;
    return native_transform;
}

void WriteEngineTransformOverride(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    std::uint32_t target_kind,
    std::uint64_t source_instance_id,
    const AnimationAPP::LayerTransform& native_transform,
    EngineTransformOverride* out_transform)
{
    if (!out_transform) {
        return;
    }
    *out_transform = engine_transform_override_defaults_v1();
    out_transform->composition_id = composition_id;
    out_transform->layer_id = layer_id;
    out_transform->target_kind = target_kind;
    out_transform->source_instance_id = source_instance_id;
    out_transform->anchor[0] = native_transform.anchor[0];
    out_transform->anchor[1] = native_transform.anchor[1];
    out_transform->position[0] = native_transform.position[0];
    out_transform->position[1] = native_transform.position[1];
    out_transform->scale[0] = native_transform.scale[0];
    out_transform->scale[1] = native_transform.scale[1];
    out_transform->rotation_radians = native_transform.rotation_radians;
}

void SetLastError(const std::string& message)
{
    std::lock_guard<std::mutex> lock(g_last_error_mutex);
    g_last_error = message;
}

void ClearLastError()
{
    std::lock_guard<std::mutex> lock(g_last_error_mutex);
    g_last_error.clear();
}

char* DuplicateCString(const std::string& value)
{
    char* copy = new (std::nothrow) char[value.size() + 1u];
    if (!copy) {
        return nullptr;
    }
    std::memcpy(copy, value.c_str(), value.size() + 1u);
    return copy;
}

void FreeImportedMediaSummaryContents(EngineImportedMediaSummary* summary)
{
    if (!summary) {
        return;
    }
    delete[] const_cast<char*>(summary->primary_uri);
    delete[] const_cast<char*>(summary->display_name);
    delete[] const_cast<char*>(summary->sequence_pattern);
    if (summary->sequence_entries) {
        for (std::uint32_t index = 0u; index < summary->sequence_entry_count; ++index) {
            delete[] const_cast<char*>(summary->sequence_entries[index]);
        }
        delete[] const_cast<const char**>(summary->sequence_entries);
    }
    *summary = engine_imported_media_summary_defaults_v1();
}

bool CopyImportedMediaSummary(
    const AnimationAPP::ImportedMediaSource& source,
    EngineImportedMediaSummary* out_summary)
{
    if (!out_summary) {
        return false;
    }

    EngineImportedMediaSummary summary =
        engine_imported_media_summary_defaults_v1();
    const AnimationAPP::MediaLayerContent& content = source.content;
    summary.source_type = static_cast<std::uint32_t>(content.source_type);
    summary.timing_mode = static_cast<std::uint32_t>(content.timing_mode);
    summary.alpha_mode = static_cast<std::uint32_t>(content.alpha_mode);
    summary.stream_index = content.stream_index;
    summary.width = content.width;
    summary.height = content.height;
    summary.source_fps_numerator = content.source_fps_num;
    summary.source_fps_denominator = content.source_fps_den;
    summary.interpret_fps_numerator = content.interpret_fps_num;
    summary.interpret_fps_denominator = content.interpret_fps_den;
    summary.duration_frames = content.duration_frames;
    summary.default_layer_duration_frames = source.default_layer_duration_frames;
    summary.sequence_entry_count =
        static_cast<std::uint32_t>(content.sequence_entries.size());
    summary.source_in_frame = content.source_in_frame;
    summary.source_out_frame_exclusive = content.source_out_frame_exclusive;
    summary.source_in_seconds = content.source_in_seconds;
    summary.source_out_seconds = content.source_out_seconds;
    summary.playback_rate = content.playback_rate;
    summary.source_revision = content.source_revision;
    summary.primary_uri = DuplicateCString(content.primary_uri);
    summary.display_name = DuplicateCString(source.display_name);
    summary.sequence_pattern = DuplicateCString(content.sequence_pattern);
    if (!summary.primary_uri || !summary.display_name || !summary.sequence_pattern) {
        FreeImportedMediaSummaryContents(&summary);
        return false;
    }
    if (!content.sequence_entries.empty()) {
        const char** entries = new (std::nothrow) const char*[content.sequence_entries.size()];
        if (!entries) {
            FreeImportedMediaSummaryContents(&summary);
            return false;
        }
        std::fill(
            entries,
            entries + content.sequence_entries.size(),
            nullptr);
        summary.sequence_entries = entries;
        for (std::size_t index = 0u; index < content.sequence_entries.size(); ++index) {
            entries[index] = DuplicateCString(content.sequence_entries[index]);
            if (!entries[index]) {
                FreeImportedMediaSummaryContents(&summary);
                return false;
            }
        }
    }
    *out_summary = summary;
    return true;
}

void ReleaseImportedMediaBatchContents(EngineImportedMediaBatch* batch)
{
    if (!batch) {
        return;
    }
    if (batch->items) {
        for (std::uint32_t index = 0u; index < batch->item_count; ++index) {
            FreeImportedMediaSummaryContents(&batch->items[index]);
        }
        delete[] batch->items;
    }
    *batch = engine_imported_media_batch_defaults_v1();
}

bool CopyImportedMediaBatch(
    const std::vector<AnimationAPP::ImportedMediaSource>& sources,
    EngineImportedMediaBatch* out_batch)
{
    if (!out_batch) {
        return false;
    }
    *out_batch = engine_imported_media_batch_defaults_v1();
    if (sources.empty()) {
        return true;
    }

    EngineImportedMediaSummary* items =
        new (std::nothrow) EngineImportedMediaSummary[sources.size()];
    if (!items) {
        return false;
    }
    for (std::size_t index = 0u; index < sources.size(); ++index) {
        items[index] = engine_imported_media_summary_defaults_v1();
    }
    EngineImportedMediaBatch batch = engine_imported_media_batch_defaults_v1();
    batch.items = items;
    batch.item_count = static_cast<std::uint32_t>(sources.size());
    for (std::size_t index = 0u; index < sources.size(); ++index) {
        if (!CopyImportedMediaSummary(sources[index], &items[index])) {
            ReleaseImportedMediaBatchContents(&batch);
            return false;
        }
    }
    *out_batch = batch;
    return true;
}

void FreeMissingMediaSummaryContents(EngineMissingMediaSummary* summary)
{
    if (!summary) {
        return;
    }
    delete[] const_cast<char*>(summary->layer_name);
    delete[] const_cast<char*>(summary->source_uri);
    *summary = engine_missing_media_summary_defaults_v1();
}

void ReleaseMissingMediaBatchContents(EngineMissingMediaBatch* batch)
{
    if (!batch) {
        return;
    }
    if (batch->items) {
        for (std::uint32_t index = 0u; index < batch->item_count; ++index) {
            FreeMissingMediaSummaryContents(&batch->items[index]);
        }
        delete[] batch->items;
    }
    *batch = engine_missing_media_batch_defaults_v1();
}

bool CopyMissingMediaSummary(
    const AnimationAPP::MissingMediaLayerSummary& source,
    EngineMissingMediaSummary* out_summary)
{
    if (!out_summary) {
        return false;
    }
    EngineMissingMediaSummary summary =
        engine_missing_media_summary_defaults_v1();
    summary.composition_id = source.composition_id;
    summary.layer_id = source.layer_id;
    summary.layer_name = DuplicateCString(source.layer_name);
    summary.source_uri = DuplicateCString(source.source_uri);
    if (!summary.layer_name || !summary.source_uri) {
        FreeMissingMediaSummaryContents(&summary);
        return false;
    }
    *out_summary = summary;
    return true;
}

bool CopyMissingMediaBatch(
    const std::vector<AnimationAPP::MissingMediaLayerSummary>& layers,
    EngineMissingMediaBatch* out_batch)
{
    if (!out_batch) {
        return false;
    }
    *out_batch = engine_missing_media_batch_defaults_v1();
    if (layers.empty()) {
        return true;
    }

    EngineMissingMediaSummary* items =
        new (std::nothrow) EngineMissingMediaSummary[layers.size()];
    if (!items) {
        return false;
    }
    for (std::size_t index = 0u; index < layers.size(); ++index) {
        items[index] = engine_missing_media_summary_defaults_v1();
    }
    EngineMissingMediaBatch batch = engine_missing_media_batch_defaults_v1();
    batch.items = items;
    batch.item_count = static_cast<std::uint32_t>(layers.size());
    for (std::size_t index = 0u; index < layers.size(); ++index) {
        if (!CopyMissingMediaSummary(layers[index], &items[index])) {
            ReleaseMissingMediaBatchContents(&batch);
            return false;
        }
    }
    *out_batch = batch;
    return true;
}

EngineResponse HandleEngineCommand(
    AnimationAPP::EngineInstance* engine,
    EngineCommandType type,
    const std::uint8_t* payload,
    std::size_t payload_size)
{
    if (!engine) {
        EngineResponse response{};
        response.statusCode = 1;
        return response;
    }
    AnimationAPP::EngineCommandHandler handler(LastErrorSink());
    return handler.handle(*engine, type, payload, payload_size);
}

} // namespace
extern "C" {

void* engine_create(const EngineInitParams* params) {
    if (!params) {
        SetLastError("engine_create: null init params");
        return nullptr;
    }
    if (!AnimationAPP::is_presentation_size_allowed(
            params->viewport_width,
            params->viewport_height)) {
        SetLastError("engine_create: presentation size exceeds 67M pixel budget");
        return nullptr;
    }

    std::unique_ptr<AnimationAPP::EngineInstance> instance =
        AnimationAPP::EngineInstance::create(params);
    if (!instance) {
        SetLastError("engine_create: renderer initialization failed");
        return nullptr;
    }
    ClearLastError();

    ENGINE_LOG("engine_create: OK (%dx%d)", params->viewport_width, params->viewport_height);
    return instance.release();
}

void engine_destroy(void* handle) {
    if (!handle) return;
    auto* instance = EngineFromHandle(handle);
    instance->shutdown();
    delete instance;
}

EngineStatus engine_resize(void* handle, int width, int height) {
    if (!handle) {
        SetLastError("engine_resize: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (width <= 0 || height <= 0) {
        SetLastError("engine_resize: dimensions must be > 0");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!AnimationAPP::is_presentation_size_allowed(width, height)) {
        SetLastError(
            "engine_resize: presentation size exceeds 67M pixel budget");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    auto* engine = EngineFromHandle(handle);
    if (!engine) {
        SetLastError("engine_resize: invalid renderer handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }

    engine->setViewport(0, 0, width, height);
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_set_viewport_camera_context(
    void* handle,
    const EngineViewportCameraContext* context) {
    if (!handle) {
        SetLastError("engine_set_viewport_camera_context: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    const EngineStatus validation_status =
        AnimationAPP::validate_viewport_camera_context(
            context,
            "engine_set_viewport_camera_context",
            LastErrorSink());
    if (validation_status != ENGINE_STATUS_OK) {
        return validation_status;
    }

    auto* engine = EngineFromHandle(handle);
    if (!engine) {
        SetLastError(
            "engine_set_viewport_camera_context: invalid renderer handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!engine->setViewportCameraContext(*context)) {
        SetLastError(
            "engine_set_viewport_camera_context: renderer rejected camera context");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_pan_viewport_by(
    void* handle,
    float output_dx,
    float output_dy) {
    if (!handle) {
        SetLastError("engine_pan_viewport_by: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!std::isfinite(output_dx) || !std::isfinite(output_dy)) {
        SetLastError("engine_pan_viewport_by: delta must be finite");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    auto* engine = EngineFromHandle(handle);
    if (!engine) {
        SetLastError("engine_pan_viewport_by: invalid renderer handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!engine->panViewportByOutput(
            static_cast<double>(output_dx),
            static_cast<double>(output_dy))) {
        SetLastError("engine_pan_viewport_by: renderer rejected pan command");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_zoom_viewport_at(
    void* handle,
    float anchor_output_x,
    float anchor_output_y,
    float zoom_factor) {
    if (!handle) {
        SetLastError("engine_zoom_viewport_at: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!std::isfinite(anchor_output_x) ||
        !std::isfinite(anchor_output_y) ||
        !std::isfinite(zoom_factor) ||
        zoom_factor <= 0.0f) {
        SetLastError(
            "engine_zoom_viewport_at: anchor and zoom_factor must be finite and zoom_factor > 0");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    auto* engine = EngineFromHandle(handle);
    if (!engine) {
        SetLastError("engine_zoom_viewport_at: invalid renderer handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!engine->zoomViewportAtOutput(
            static_cast<double>(anchor_output_x),
            static_cast<double>(anchor_output_y),
            static_cast<double>(zoom_factor))) {
        SetLastError("engine_zoom_viewport_at: renderer rejected zoom command");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_reset_viewport_camera(void* handle) {
    if (!handle) {
        SetLastError("engine_reset_viewport_camera: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    auto* engine = EngineFromHandle(handle);
    if (!engine) {
        SetLastError("engine_reset_viewport_camera: invalid renderer handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!engine->resetViewportCamera()) {
        SetLastError(
            "engine_reset_viewport_camera: renderer rejected reset command");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_set_viewport_actual_size(void* handle) {
    if (!handle) {
        SetLastError("engine_set_viewport_actual_size: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    auto* engine = EngineFromHandle(handle);
    if (!engine) {
        SetLastError("engine_set_viewport_actual_size: invalid renderer handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!engine->setViewportActualSize()) {
        SetLastError(
            "engine_set_viewport_actual_size: renderer rejected actual-size command");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_set_viewport_sampling_mode(
    void* handle,
    EngineViewportSamplingMode mode) {
    if (!handle) {
        SetLastError("engine_set_viewport_sampling_mode: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (mode != ENGINE_VIEWPORT_SAMPLING_PIXELATED &&
        mode != ENGINE_VIEWPORT_SAMPLING_FILTERED) {
        SetLastError("engine_set_viewport_sampling_mode: unsupported sampling mode");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    auto* engine = EngineFromHandle(handle);
    if (!engine) {
        SetLastError(
            "engine_set_viewport_sampling_mode: invalid renderer handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    const AnimationAPP::ViewportSamplingMode renderer_mode =
        mode == ENGINE_VIEWPORT_SAMPLING_FILTERED
            ? AnimationAPP::ViewportSamplingMode::Filtered
            : AnimationAPP::ViewportSamplingMode::Pixelated;
    if (!engine->setViewportSamplingMode(renderer_mode)) {
        SetLastError(
            "engine_set_viewport_sampling_mode: renderer rejected sampling command");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_set_present_transparency_background(
    void* handle,
    int mode,
    float r,
    float g,
    float b) {
    if (!handle) {
        SetLastError("engine_set_present_transparency_background: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if ((mode != 0 && mode != 1) ||
        !std::isfinite(r) ||
        !std::isfinite(g) ||
        !std::isfinite(b)) {
        SetLastError("engine_set_present_transparency_background: invalid arguments");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    auto* engine = EngineFromHandle(handle);
    if (!engine) {
        SetLastError(
            "engine_set_present_transparency_background: invalid renderer handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    engine->setTransparencyBackground(
        mode == 1
            ? AnimationAPP::TransparencyBackgroundMode::Solid
            : AnimationAPP::TransparencyBackgroundMode::Checker,
        r,
        g,
        b);
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_set_transform_overlay_settings(
    void* handle,
    const EngineTransformOverlaySettings* settings) {
    if (!handle) {
        SetLastError("engine_set_transform_overlay_settings: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    const EngineStatus validation_status =
        AnimationAPP::validate_transform_overlay_settings(
            settings,
            "engine_set_transform_overlay_settings",
            LastErrorSink());
    if (validation_status != ENGINE_STATUS_OK) {
        return validation_status;
    }

    auto* engine = EngineFromHandle(handle);
    if (!engine) {
        SetLastError(
            "engine_set_transform_overlay_settings: invalid renderer handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!engine->setTransformOverlaySettings(*settings)) {
        SetLastError(
            "engine_set_transform_overlay_settings: renderer rejected overlay settings");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_get_viewport_camera_snapshot(
    void* handle,
    EngineViewportCameraSnapshot* out_snapshot) {
    if (!handle) {
        SetLastError("engine_get_viewport_camera_snapshot: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!out_snapshot) {
        SetLastError("engine_get_viewport_camera_snapshot: null output snapshot");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (out_snapshot->struct_size < sizeof(EngineViewportCameraSnapshot)) {
        SetLastError("engine_get_viewport_camera_snapshot: unsupported snapshot struct_size");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (out_snapshot->version != ENGINE_VIEWPORT_CAMERA_SNAPSHOT_VERSION_1) {
        SetLastError("engine_get_viewport_camera_snapshot: unsupported snapshot version");
        return ENGINE_STATUS_UNSUPPORTED;
    }

    auto* engine = EngineFromHandle(handle);
    if (!engine) {
        SetLastError("engine_get_viewport_camera_snapshot: invalid renderer handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!engine->getViewportCameraSnapshot(out_snapshot)) {
        SetLastError("engine_get_viewport_camera_snapshot: renderer failed to produce snapshot");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineFrameInfo engine_render_frame(void* handle, int force_present, void* dst, int stride) {
    EngineFrameInfo info{};
    if (!handle || !dst) return info;

    auto* engine = EngineFromHandle(handle);
    if (!engine) return info;

    info.width = engine->viewportWidth();
    info.height = engine->viewportHeight();
    info.composition_id = engine->activeCompositionId();
    info.frame_index = engine->activeFrameIndex();

    if (!engine->hasActiveProject()) {
        return info;
    }

    auto finish_info = [&]() { return info; };

    const bool shouldRender = force_present != 0 || engine->needsContinuousRendering();
    if (shouldRender && AnimationAPP::render_debug_enabled()) {
        ENGINE_LOG(
            "[render.debug] engine_render_frame render force=%d output=%dx%d",
            force_present != 0 ? 1 : 0,
            info.width,
            info.height);
    }

    if (!shouldRender) return finish_info();

    const auto render_start = std::chrono::steady_clock::now();
    const AnimationAPP::RenderFrameResult frame_result =
        engine->renderFrame(force_present != 0);
    const auto render_end = std::chrono::steady_clock::now();
    if (frame_result.unchanged()) {
        return finish_info();
    }
    if (frame_result.failed()) {
        SetLastError("engine_render_frame: renderer failed to render frame");
        return info;
    }
    const auto readback_start = std::chrono::steady_clock::now();
    bool readback_published = false;
    if (frame_result.presentationPublished()) {
        info.readback_queued = 1;
        readback_published = engine->readPixels(dst, stride);
    }
    const auto readback_end = std::chrono::steady_clock::now();
    info.render_time_us = static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::microseconds>(
            render_end - render_start)
            .count());
    info.readback_time_us = static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::microseconds>(
            readback_end - readback_start)
            .count());
    info.composition_id = engine->activeCompositionId();
    info.frame_index = engine->activeFrameIndex();

    info.rendered = frame_result.rendered() ? 1 : 0;
    info.content_rendered = frame_result.contentRendered() ? 1 : 0;
    info.overlay_rendered = frame_result.overlayRendered() ? 1 : 0;
    info.presentation_published = readback_published ? 1 : 0;
    if (AnimationAPP::render_debug_enabled()) {
        ENGINE_LOG(
            "[render.debug] engine_render_frame rendered force=%d readback_us=%llu",
            force_present != 0 ? 1 : 0,
            static_cast<unsigned long long>(info.readback_time_us));
        AnimationAPP::render_debug_log_gl_errors("engine_render_frame");
    }

    return info;
}

EngineStatus engine_pump_presentation(
    void* handle,
    const EnginePresentationPumpParams* params,
    void* dst,
    int stride,
    EnginePresentationPumpResult* out_result) {
    if (!handle) {
        SetLastError("engine_pump_presentation: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!params || !out_result) {
        SetLastError("engine_pump_presentation: null params or output");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->struct_size < sizeof(EnginePresentationPumpParams) ||
        out_result->struct_size < sizeof(EnginePresentationPumpResult)) {
        SetLastError("engine_pump_presentation: unsupported struct size");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    EnginePresentationPumpResult result{};
    result.struct_size = static_cast<std::uint32_t>(
        sizeof(EnginePresentationPumpResult));
    auto* engine = EngineFromHandle(handle);
    if (!engine) {
        SetLastError("engine_pump_presentation: invalid renderer handle");
        *out_result = result;
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!engine->hasActiveProject()) {
        *out_result = result;
        ClearLastError();
        return ENGINE_STATUS_OK;
    }

    if (params->playback_active != 0 &&
        params->playback_advance_frames > 0u) {
        result.playback_frame_advanced =
            AdvancePlaybackFrames(engine, params->playback_advance_frames) ? 1 : 0;
    }

    const bool force_present = params->force_present != 0;
    engine->setPreviewFrameDropPolicy(params->allow_frame_drop != 0);
    engine->setPreviewPlaybackActive(params->playback_active != 0);
    const bool playback_frame_advanced =
        result.playback_frame_advanced != 0;
    const bool should_render =
        force_present ||
        playback_frame_advanced ||
        engine->needsContinuousRendering();
    AnimationAPP::RenderFrameResult frame_result =
        AnimationAPP::RenderFrameResult::kUnchanged;

    const auto render_start = std::chrono::steady_clock::now();
    if (should_render) {
        frame_result =
            engine->renderFrame(force_present || playback_frame_advanced);
    }
    const auto render_end = std::chrono::steady_clock::now();
    if (frame_result.failed()) {
        SetLastError("engine_pump_presentation: renderer failed to render frame");
        *out_result = result;
        return ENGINE_STATUS_ENGINE_FAILURE;
    }

    const std::uint64_t current_render_time_us = static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::microseconds>(
            render_end - render_start)
            .count());
    result.render_time_us = current_render_time_us;
    result.rendered = frame_result.rendered() ? 1 : 0;
    result.content_rendered = frame_result.contentRendered() ? 1 : 0;
    result.overlay_rendered = frame_result.overlayRendered() ? 1 : 0;
    result.queued_composition_id = engine->activeCompositionId();
    result.queued_frame_index = engine->activeFrameIndex();

    const bool should_readback =
        dst != nullptr &&
        (frame_result.presentationPublished() ||
         engine->hasPendingPresentationReadback());
    if (should_readback) {
        AnimationAPP::ReadbackPboMetadata queued_metadata{};
        if (frame_result.presentationPublished()) {
            queued_metadata.composition_id = result.queued_composition_id;
            queued_metadata.frame_index = result.queued_frame_index;
            queued_metadata.render_time_us = current_render_time_us;
            queued_metadata.content_rendered = frame_result.contentRendered();
            queued_metadata.valid = true;
            result.readback_queued = 1;
        }
        AnimationAPP::ReadbackPboMetadata published_metadata{};
        const auto readback_start = std::chrono::steady_clock::now();
        const bool readback_published = engine->readPixels(
            dst,
            stride,
            queued_metadata,
            &published_metadata,
            params->allow_frame_drop != 0);
        const auto readback_end = std::chrono::steady_clock::now();
        result.readback_time_us = static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::microseconds>(
                readback_end - readback_start)
                .count());
        if (readback_published && published_metadata.valid) {
            result.readback_published = 1;
            result.published_composition_id = published_metadata.composition_id;
            result.published_frame_index = published_metadata.frame_index;
            result.render_time_us = published_metadata.render_time_us;
            result.content_rendered = published_metadata.content_rendered ? 1 : 0;
        } else if (params->allow_frame_drop != 0) {
            result.readback_skipped = 1;
        }
    }

    *out_result = result;
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_render_frame_to_current_surface(
    void* handle,
    int force_present,
    EngineFrameInfo* out_info) {
    if (!handle) {
        SetLastError("engine_render_frame_to_current_surface: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!out_info) {
        SetLastError("engine_render_frame_to_current_surface: null output info");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    *out_info = EngineFrameInfo{};
    auto* engine = EngineFromHandle(handle);
    if (!engine) {
        SetLastError("engine_render_frame_to_current_surface: invalid renderer handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }

    EngineFrameInfo info{};
    info.width = engine->viewportWidth();
    info.height = engine->viewportHeight();
    info.composition_id = engine->activeCompositionId();
    info.frame_index = engine->activeFrameIndex();

    if (!engine->hasActiveProject()) {
        *out_info = info;
        ClearLastError();
        return ENGINE_STATUS_OK;
    }

    const bool should_render =
        force_present != 0 || engine->needsContinuousRendering();
    AnimationAPP::RenderFrameResult frame_result =
        AnimationAPP::RenderFrameResult::kUnchanged;
    const auto render_start = std::chrono::steady_clock::now();
    if (should_render) {
        frame_result = engine->renderFrame(force_present != 0);
    }
    const auto render_end = std::chrono::steady_clock::now();
    if (frame_result.failed()) {
        SetLastError("engine_render_frame_to_current_surface: renderer failed to render frame");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }

    const auto present_start = std::chrono::steady_clock::now();
    if (!engine->presentOutputToCurrentSurface(info.width, info.height)) {
      SetLastError("engine_render_frame_to_current_surface: failed to present output");
      return ENGINE_STATUS_ENGINE_FAILURE;
    }
    const auto present_end = std::chrono::steady_clock::now();

    info.render_time_us = static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::microseconds>(
            render_end - render_start)
            .count());
    info.readback_time_us = static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::microseconds>(
            present_end - present_start)
            .count());
    info.composition_id = engine->activeCompositionId();
    info.frame_index = engine->activeFrameIndex();
    info.rendered = frame_result.rendered() ? 1 : 0;
    info.content_rendered = frame_result.contentRendered() ? 1 : 0;
    info.overlay_rendered = frame_result.overlayRendered() ? 1 : 0;
    info.presentation_published = 1;
    *out_info = info;
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_get_active_composition_timing(
    void* handle,
    EngineCompositionTiming* out_timing) {
    if (!handle || !out_timing) {
        SetLastError("engine_get_active_composition_timing: invalid arguments");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    *out_timing = EngineCompositionTiming{};
    auto* engine = EngineFromHandle(handle);
    if (!engine) {
        SetLastError("engine_get_active_composition_timing: invalid renderer handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!engine->activeCompositionTiming(out_timing)) {
        SetLastError("engine_get_active_composition_timing: no active composition timing");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_render_raster_payload_thumbnail_rgba8(
    void* handle,
    const EngineRasterPayloadThumbnailRequest* request,
    void* dst,
    size_t dst_size,
    EngineRasterPayloadThumbnailResult* out_result) {
    if (!handle) {
        SetLastError("engine_render_raster_payload_thumbnail_rgba8: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!request || !dst || !out_result) {
        SetLastError("engine_render_raster_payload_thumbnail_rgba8: null argument");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (request->struct_size != sizeof(EngineRasterPayloadThumbnailRequest) ||
        request->version != ENGINE_RASTER_PAYLOAD_THUMBNAIL_REQUEST_VERSION_1) {
        SetLastError("engine_render_raster_payload_thumbnail_rgba8: unsupported request version");
        return ENGINE_STATUS_UNSUPPORTED;
    }
    if (request->payload_id == 0u ||
        request->output_size == 0u ||
        request->output_size > 1024u) {
        SetLastError("engine_render_raster_payload_thumbnail_rgba8: invalid request");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    const size_t required_size =
        static_cast<size_t>(request->output_size) *
        static_cast<size_t>(request->output_size) * 4u;
    if (dst_size < required_size) {
        SetLastError("engine_render_raster_payload_thumbnail_rgba8: output buffer too small");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    auto* engine = EngineFromHandle(handle);
    if (!engine) {
        SetLastError("engine_render_raster_payload_thumbnail_rgba8: invalid renderer handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!engine->renderRasterPayloadThumbnailRgba8(
            *request,
            static_cast<std::uint8_t*>(dst),
            dst_size,
            out_result)) {
        SetLastError("engine_render_raster_payload_thumbnail_rgba8: renderer failed to build thumbnail");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_get_media_export_capabilities(
    void* handle,
    EngineMediaExportCapabilities* out_capabilities,
    EngineMediaExportCapability* out_entries,
    uint32_t entry_capacity)
{
    if (!handle) {
        SetLastError("engine_get_media_export_capabilities: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    const EngineStatus validation_status =
        AnimationAPP::validate_media_export_capabilities_output(
            out_capabilities,
            out_entries,
            entry_capacity,
            "engine_get_media_export_capabilities",
            LastErrorSink());
    if (validation_status != ENGINE_STATUS_OK) {
        return validation_status;
    }

    auto* engine = EngineFromHandle(handle);
    if (!engine) {
        SetLastError("engine_get_media_export_capabilities: invalid renderer handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }

    EngineMediaExportCapabilities count_only =
        engine_media_export_capabilities_defaults_v1();
    if (!engine->getMediaExportCapabilities(&count_only, nullptr, 0u)) {
        SetLastError("engine_get_media_export_capabilities: renderer failed to query capabilities");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    if (out_entries && entry_capacity < count_only.capability_count) {
        *out_capabilities = count_only;
        SetLastError("engine_get_media_export_capabilities: capability buffer too small");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!engine->getMediaExportCapabilities(
            out_capabilities,
            out_entries,
            entry_capacity)) {
        SetLastError("engine_get_media_export_capabilities: renderer failed to write capabilities");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_start_media_export(
    void* handle,
    const EngineMediaExportRequest* request)
{
    if (!handle) {
        SetLastError("engine_start_media_export: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    const EngineStatus validation_status =
        AnimationAPP::validate_media_export_request(
            request,
            "engine_start_media_export",
            LastErrorSink());
    if (validation_status != ENGINE_STATUS_OK) {
        return validation_status;
    }

    auto* engine = EngineFromHandle(handle);
    if (!engine) {
        SetLastError("engine_start_media_export: invalid renderer handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }

    std::string error_text;
    if (!engine->startMediaExport(*request, &error_text)) {
        SetLastError(
            error_text.empty()
                ? "engine_start_media_export: renderer failed to start export"
                : "engine_start_media_export: " + error_text);
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_poll_media_export(
    void* handle,
    EngineMediaExportProgress* out_progress)
{
    if (!handle) {
        SetLastError("engine_poll_media_export: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    const EngineStatus validation_status =
        AnimationAPP::validate_media_export_progress_output(
            out_progress,
            "engine_poll_media_export",
            LastErrorSink());
    if (validation_status != ENGINE_STATUS_OK) {
        return validation_status;
    }

    auto* engine = EngineFromHandle(handle);
    if (!engine) {
        SetLastError("engine_poll_media_export: invalid renderer handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!engine->pollMediaExport(out_progress)) {
        SetLastError("engine_poll_media_export: renderer failed to read export progress");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_post_movement(void* handle, const EnginePointerEvent* event) {
    if (!handle) {
        SetLastError("engine_post_movement: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    const EngineStatus pointer_status =
        AnimationAPP::validate_pointer_event(
            event,
            "engine_post_movement",
            LastErrorSink());
    if (pointer_status != ENGINE_STATUS_OK) {
        return pointer_status;
    }

    auto* engine = EngineFromHandle(handle);
    if (!engine) {
        SetLastError("engine_post_movement: invalid renderer handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }

    if (!engine->handlePointer(*event)) {
        SetLastError("engine_post_movement: failed to route pointer event to active raster layer");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_decode_input_batch_v2(
    const uint8_t* payload,
    size_t payload_size,
    EngineInputBatchViewV2* out_view) {
    const EngineStatus status = AnimationAPP::decode_input_batch_v2(
        payload,
        payload_size,
        out_view,
        "engine_decode_input_batch_v2",
        LastErrorSink());
    if (status == ENGINE_STATUS_OK) {
        ClearLastError();
    }
    return status;
}

void engine_post_key(void* handle, const EngineKeyEvent* event) {
    if (!handle || !event) return;

    auto* engine = EngineFromHandle(handle);
    if (!engine) return;

    //engine->handleKey(*event); //TODO
}

EngineStatus engine_create_project(void* handle, const EngineCompositionSettingsParams* params) {
    if (!handle) {
        SetLastError("engine_create_project: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }

    auto* engine = EngineFromHandle(handle);
    if (!engine) {
        SetLastError("engine_create_project: invalid renderer handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    {
        const EngineStatus export_status =
            RejectIfMediaExportActive(engine, "engine_create_project");
        if (export_status != ENGINE_STATUS_OK) {
            return export_status;
        }
    }

    AnimationAPP::CompositionCreateParams settings;
    const EngineStatus validation_status =
        AnimationAPP::validate_composition_settings_params(
            params,
            &settings,
            "engine_create_project",
            LastErrorSink(),
            false);
    if (validation_status != ENGINE_STATUS_OK) {
        return validation_status;
    }

    if (!engine->createProject(settings)) {
        SetLastError("engine_create_project: renderer failed to create project");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_get_project_snapshot(
    void* handle,
    EngineProjectSnapshot* out_snapshot,
    EngineCompositionSummary* out_compositions,
    uint32_t composition_capacity) {
    if (!handle) {
        SetLastError("engine_get_project_snapshot: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!out_snapshot) {
        SetLastError("engine_get_project_snapshot: null output snapshot");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (out_snapshot->struct_size < sizeof(EngineProjectSnapshot)) {
        SetLastError("engine_get_project_snapshot: unsupported snapshot struct_size");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (out_snapshot->version != ENGINE_PROJECT_SNAPSHOT_VERSION_1) {
        SetLastError("engine_get_project_snapshot: unsupported snapshot version");
        return ENGINE_STATUS_UNSUPPORTED;
    }
    if (!out_compositions && composition_capacity != 0u) {
        SetLastError("engine_get_project_snapshot: composition buffer missing");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    auto* engine = EngineFromHandle(handle);
    EngineProjectSnapshot count_snapshot =
        engine_project_snapshot_defaults_v1();
    if (!engine->getProjectSnapshot(&count_snapshot, nullptr, 0u)) {
        SetLastError("engine_get_project_snapshot: renderer failed to query project snapshot");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    if (out_compositions &&
        composition_capacity < count_snapshot.composition_count) {
        *out_snapshot = count_snapshot;
        SetLastError("engine_get_project_snapshot: composition buffer too small");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!engine->getProjectSnapshot(
            out_snapshot,
            out_compositions,
            composition_capacity)) {
        SetLastError("engine_get_project_snapshot: renderer failed to write project snapshot");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_save_project(void* handle, const char* path) {
    if (!handle) {
        SetLastError("engine_save_project: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!path || !*path) {
        SetLastError("engine_save_project: empty path");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    auto* engine = EngineFromHandle(handle);
    if (!engine) {
        SetLastError("engine_save_project: invalid renderer handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!engine->saveProjectToFile(path)) {
        SetLastError(std::string("engine_save_project: failed to save project to '") + path + "'");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_load_project(void* handle, const char* path) {
    if (!handle) {
        SetLastError("engine_load_project: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!path || !*path) {
        SetLastError("engine_load_project: empty path");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    auto* engine = EngineFromHandle(handle);
    if (!engine) {
        SetLastError("engine_load_project: invalid renderer handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    {
        const EngineStatus export_status =
            RejectIfMediaExportActive(engine, "engine_load_project");
        if (export_status != ENGINE_STATUS_OK) {
            return export_status;
        }
    }
    if (!engine->loadProjectFromFile(path)) {
        SetLastError(std::string("engine_load_project: failed to load project from '") + path + "'");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_create_composition(
    void* handle,
    const EngineCompositionSettingsParams* params,
    uint32_t* out_composition_id) {
    if (!handle) {
        SetLastError("engine_create_composition: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!out_composition_id) {
        SetLastError("engine_create_composition: null output composition id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    *out_composition_id = 0u;

    AnimationAPP::CompositionCreateParams native_params;
    const EngineStatus validation_status =
        AnimationAPP::validate_composition_settings_params(
            params,
            &native_params,
            "engine_create_composition",
            LastErrorSink(),
            false);
    if (validation_status != ENGINE_STATUS_OK) {
        return validation_status;
    }

    auto* engine = EngineFromHandle(handle);
    {
        const EngineStatus export_status =
            RejectIfMediaExportActive(engine, "engine_create_composition");
        if (export_status != ENGINE_STATUS_OK) {
            return export_status;
        }
    }
    if (!engine->createComposition(native_params, out_composition_id)) {
        SetLastError("engine_create_composition: renderer failed to create composition");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_update_composition_settings(
    void* handle,
    const EngineCompositionSettingsParams* params) {
    if (!handle) {
        SetLastError("engine_update_composition_settings: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }

    AnimationAPP::CompositionCreateParams native_params;
    const EngineStatus validation_status =
        AnimationAPP::validate_composition_settings_params(
            params,
            &native_params,
            "engine_update_composition_settings",
            LastErrorSink());
    if (validation_status != ENGINE_STATUS_OK) {
        return validation_status;
    }

    auto* engine = EngineFromHandle(handle);
    {
        const EngineStatus export_status =
            RejectIfMediaExportActive(engine, "engine_update_composition_settings");
        if (export_status != ENGINE_STATUS_OK) {
            return export_status;
        }
    }
    if (!engine->updateCompositionSettings(
            params->composition_id,
            native_params)) {
        SetLastError("engine_update_composition_settings: renderer failed to update composition settings");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_rename_composition(
    void* handle,
    uint32_t composition_id,
    const char* name) {
    if (!handle) {
        SetLastError("engine_rename_composition: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (composition_id == 0u) {
        SetLastError("engine_rename_composition: invalid composition id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!AnimationAPP::has_non_whitespace_text(name)) {
        SetLastError("engine_rename_composition: name must contain non-whitespace text");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    auto* engine = EngineFromHandle(handle);
    {
        const EngineStatus export_status =
            RejectIfMediaExportActive(engine, "engine_rename_composition");
        if (export_status != ENGINE_STATUS_OK) {
            return export_status;
        }
    }
    if (!engine->renameComposition(composition_id, name)) {
        SetLastError("engine_rename_composition: renderer failed to rename composition");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_delete_composition(
    void* handle,
    uint32_t composition_id) {
    if (!handle) {
        SetLastError("engine_delete_composition: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (composition_id == 0u) {
        SetLastError("engine_delete_composition: invalid composition id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    auto* engine = EngineFromHandle(handle);
    {
        const EngineStatus export_status =
            RejectIfMediaExportActive(engine, "engine_delete_composition");
        if (export_status != ENGINE_STATUS_OK) {
            return export_status;
        }
    }
    if (!engine->deleteComposition(composition_id)) {
        SetLastError("engine_delete_composition: renderer failed to delete composition");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_set_default_composition(
    void* handle,
    uint32_t composition_id) {
    if (!handle) {
        SetLastError("engine_set_default_composition: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (composition_id == 0u) {
        SetLastError("engine_set_default_composition: invalid composition id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    auto* engine = EngineFromHandle(handle);
    {
        const EngineStatus export_status =
            RejectIfMediaExportActive(engine, "engine_set_default_composition");
        if (export_status != ENGINE_STATUS_OK) {
            return export_status;
        }
    }
    if (!engine->setDefaultComposition(composition_id)) {
        SetLastError("engine_set_default_composition: renderer failed to set default composition");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_create_raster_layer(
    void* handle,
    const EngineLayerCreateParams* params,
    uint32_t* out_layer_id) {
    if (!handle) {
        SetLastError("engine_create_raster_layer: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!out_layer_id) {
        SetLastError("engine_create_raster_layer: null output layer id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    *out_layer_id = 0u;

    const EngineStatus validation_status =
        AnimationAPP::validate_layer_create_params(
            params,
            "engine_create_raster_layer",
            LastErrorSink());
    if (validation_status != ENGINE_STATUS_OK) {
        return validation_status;
    }
    if (params->source_composition_id != 0u) {
        SetLastError("engine_create_raster_layer: source_composition_id must be zero");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    auto* engine = EngineFromHandle(handle);
    {
        const EngineStatus export_status =
            RejectIfMediaExportActive(engine, "engine_create_raster_layer");
        if (export_status != ENGINE_STATUS_OK) {
            return export_status;
        }
    }
    if (!engine->createRasterLayer(
            params->composition_id,
            AnimationAPP::to_exposure_creation_mode(params->creation_mode),
            params->label_slot,
            out_layer_id)) {
        SetLastError("engine_create_raster_layer: renderer failed to create raster layer");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_create_composition_layer(
    void* handle,
    const EngineLayerCreateParams* params,
    uint32_t* out_layer_id) {
    if (!handle) {
        SetLastError("engine_create_composition_layer: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!out_layer_id) {
        SetLastError("engine_create_composition_layer: null output layer id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    *out_layer_id = 0u;

    const EngineStatus validation_status =
        AnimationAPP::validate_layer_create_params(
            params,
            "engine_create_composition_layer",
            LastErrorSink());
    if (validation_status != ENGINE_STATUS_OK) {
        return validation_status;
    }
    if (params->source_composition_id == 0u) {
        SetLastError("engine_create_composition_layer: source_composition_id must be > 0");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    auto* engine = EngineFromHandle(handle);
    {
        const EngineStatus export_status =
            RejectIfMediaExportActive(engine, "engine_create_composition_layer");
        if (export_status != ENGINE_STATUS_OK) {
            return export_status;
        }
    }
    if (!engine->createCompositionLayer(
            params->composition_id,
            params->source_composition_id,
            params->label_slot,
            out_layer_id)) {
        SetLastError("engine_create_composition_layer: renderer failed to create composition layer");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_import_media_file(
    void* handle,
    const EngineMediaImportFileParams* params,
    EngineImportedMediaBatch* out_batch) {
    if (!handle) {
        SetLastError("engine_import_media_file: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!out_batch) {
        SetLastError("engine_import_media_file: null output batch");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    ReleaseImportedMediaBatchContents(out_batch);

    const EngineStatus validation_status =
        AnimationAPP::validate_media_import_file_params(
            params,
            "engine_import_media_file",
            LastErrorSink());
    if (validation_status != ENGINE_STATUS_OK) {
        return validation_status;
    }

    auto* engine = EngineFromHandle(handle);
    {
        const EngineStatus export_status =
            RejectIfMediaExportActive(engine, "engine_import_media_file");
        if (export_status != ENGINE_STATUS_OK) {
            return export_status;
        }
    }
    AnimationAPP::ImportedMediaSource imported_source;
    if (!engine->importMediaFile(
            params->composition_id,
            params->path,
            &imported_source)) {
        SetLastError("engine_import_media_file: media probe failed");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    std::vector<AnimationAPP::ImportedMediaSource> sources;
    sources.push_back(std::move(imported_source));
    if (!CopyImportedMediaBatch(sources, out_batch)) {
        SetLastError("engine_import_media_file: failed to allocate output batch");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_import_media_folder(
    void* handle,
    const EngineMediaImportFolderParams* params,
    EngineImportedMediaBatch* out_batch) {
    if (!handle) {
        SetLastError("engine_import_media_folder: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!out_batch) {
        SetLastError("engine_import_media_folder: null output batch");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    ReleaseImportedMediaBatchContents(out_batch);

    const EngineStatus validation_status =
        AnimationAPP::validate_media_import_folder_params(
            params,
            "engine_import_media_folder",
            LastErrorSink());
    if (validation_status != ENGINE_STATUS_OK) {
        return validation_status;
    }

    auto* engine = EngineFromHandle(handle);
    {
        const EngineStatus export_status =
            RejectIfMediaExportActive(engine, "engine_import_media_folder");
        if (export_status != ENGINE_STATUS_OK) {
            return export_status;
        }
    }
    std::vector<AnimationAPP::ImportedMediaSource> sources;
    if (!engine->importMediaFolder(
            params->composition_id,
            params->folder_path,
            &sources)) {
        SetLastError("engine_import_media_folder: no importable sequences found");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    if (!CopyImportedMediaBatch(sources, out_batch)) {
        SetLastError("engine_import_media_folder: failed to allocate output batch");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_import_still_as_paint_layer(
    void* handle,
    const EnginePaintLayerImportFileParams* params,
    uint32_t* out_layer_id) {
    if (!handle) {
        SetLastError("engine_import_still_as_paint_layer: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!out_layer_id) {
        SetLastError("engine_import_still_as_paint_layer: null output layer id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    *out_layer_id = 0u;

    const EngineStatus validation_status =
        AnimationAPP::validate_paint_layer_import_file_params(
            params,
            "engine_import_still_as_paint_layer",
            LastErrorSink());
    if (validation_status != ENGINE_STATUS_OK) {
        return validation_status;
    }

    auto* engine = EngineFromHandle(handle);
    {
        const EngineStatus export_status =
            RejectIfMediaExportActive(engine, "engine_import_still_as_paint_layer");
        if (export_status != ENGINE_STATUS_OK) {
            return export_status;
        }
    }
    if (!engine->importStillAsPaintLayer(
            params->composition_id,
            params->path,
            params->start_frame,
            params->label_slot,
            out_layer_id)) {
        SetLastError("engine_import_still_as_paint_layer: renderer failed to import still");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_import_sequence_folder_as_paint_layer(
    void* handle,
    const EnginePaintLayerImportFolderParams* params,
    uint32_t* out_layer_id) {
    if (!handle) {
        SetLastError("engine_import_sequence_folder_as_paint_layer: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!out_layer_id) {
        SetLastError("engine_import_sequence_folder_as_paint_layer: null output layer id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    *out_layer_id = 0u;

    const EngineStatus validation_status =
        AnimationAPP::validate_paint_layer_import_folder_params(
            params,
            "engine_import_sequence_folder_as_paint_layer",
            LastErrorSink());
    if (validation_status != ENGINE_STATUS_OK) {
        return validation_status;
    }

    auto* engine = EngineFromHandle(handle);
    {
        const EngineStatus export_status =
            RejectIfMediaExportActive(
                engine,
                "engine_import_sequence_folder_as_paint_layer");
        if (export_status != ENGINE_STATUS_OK) {
            return export_status;
        }
    }
    if (!engine->importSequenceFolderAsPaintLayer(
            params->composition_id,
            params->folder_path,
            params->start_frame,
            params->label_slot,
            out_layer_id)) {
        SetLastError(
            "engine_import_sequence_folder_as_paint_layer: renderer failed to import sequence");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_get_project_imported_media(
    void* handle,
    EngineImportedMediaBatch* out_batch) {
    if (!handle) {
        SetLastError("engine_get_project_imported_media: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!out_batch) {
        SetLastError("engine_get_project_imported_media: null output batch");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    ReleaseImportedMediaBatchContents(out_batch);

    auto* engine = EngineFromHandle(handle);
    std::vector<AnimationAPP::ImportedMediaSource> sources;
    if (!engine->getImportedMediaSources(&sources)) {
        SetLastError("engine_get_project_imported_media: failed to read project media");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    if (!CopyImportedMediaBatch(sources, out_batch)) {
        SetLastError("engine_get_project_imported_media: failed to allocate output batch");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

void engine_release_imported_media_batch(EngineImportedMediaBatch* batch) {
    ReleaseImportedMediaBatchContents(batch);
}

EngineStatus engine_get_project_missing_media(
    void* handle,
    EngineMissingMediaBatch* out_batch) {
    if (!handle) {
        SetLastError("engine_get_project_missing_media: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!out_batch) {
        SetLastError("engine_get_project_missing_media: null output batch");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    ReleaseMissingMediaBatchContents(out_batch);

    auto* engine = EngineFromHandle(handle);
    std::vector<AnimationAPP::MissingMediaLayerSummary> layers;
    if (!engine->getMissingMediaLayers(&layers)) {
        SetLastError("engine_get_project_missing_media: failed to read missing media");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    if (!CopyMissingMediaBatch(layers, out_batch)) {
        SetLastError("engine_get_project_missing_media: failed to allocate output batch");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

void engine_release_missing_media_batch(EngineMissingMediaBatch* batch) {
    ReleaseMissingMediaBatchContents(batch);
}

EngineStatus engine_create_media_layer(
    void* handle,
    const EngineMediaLayerCreateParams* params,
    uint32_t* out_layer_id) {
    if (!handle) {
        SetLastError("engine_create_media_layer: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!out_layer_id) {
        SetLastError("engine_create_media_layer: null output layer id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    *out_layer_id = 0u;

    const EngineStatus validation_status =
        AnimationAPP::validate_media_layer_create_params(
            params,
            "engine_create_media_layer",
            LastErrorSink());
    if (validation_status != ENGINE_STATUS_OK) {
        return validation_status;
    }

    AnimationAPP::ImportedMediaSource source;
    source.display_name = AnimationAPP::has_non_whitespace_text(params->name)
        ? std::string(params->name)
        : std::string();
    source.default_layer_duration_frames = params->layer_duration_frames;
    AnimationAPP::MediaLayerContent& content = source.content;
    content.source_type =
        static_cast<AnimationAPP::MediaSourceType>(params->source_type);
    content.primary_uri = params->primary_uri ? params->primary_uri : "";
    content.sequence_pattern = params->sequence_pattern ? params->sequence_pattern : "";
    if (params->sequence_entry_count > 0u) {
        if (!params->sequence_entries) {
            SetLastError("engine_create_media_layer: sequence_entries missing");
            return ENGINE_STATUS_INVALID_ARGUMENT;
        }
        content.sequence_entries.reserve(params->sequence_entry_count);
        for (std::uint32_t index = 0u; index < params->sequence_entry_count; ++index) {
            const char* entry = params->sequence_entries[index];
            if (!AnimationAPP::has_non_whitespace_text(entry)) {
                SetLastError("engine_create_media_layer: sequence entry must contain text");
                return ENGINE_STATUS_INVALID_ARGUMENT;
            }
            content.sequence_entries.emplace_back(entry);
        }
    }
    content.stream_index = params->stream_index;
    content.width = params->width;
    content.height = params->height;
    content.source_fps_num = params->source_fps_numerator;
    content.source_fps_den = params->source_fps_denominator;
    content.interpret_fps_num = params->interpret_fps_numerator;
    content.interpret_fps_den = params->interpret_fps_denominator;
    content.duration_frames = params->duration_frames;
    content.source_in_frame = params->source_in_frame;
    content.source_out_frame_exclusive = params->source_out_frame_exclusive;
    content.source_in_seconds = params->source_in_seconds;
    content.source_out_seconds = params->source_out_seconds;
    content.playback_rate = params->playback_rate;
    content.timing_mode =
        static_cast<AnimationAPP::MediaTimingMode>(params->timing_mode);
    content.source_revision = params->source_revision;
    content.alpha_mode =
        static_cast<AnimationAPP::MediaAlphaMode>(params->alpha_mode);

    auto* engine = EngineFromHandle(handle);
    const std::string explicit_name =
        AnimationAPP::has_non_whitespace_text(params->name)
            ? std::string(params->name)
            : std::string();
    {
        const EngineStatus export_status =
            RejectIfMediaExportActive(engine, "engine_create_media_layer");
        if (export_status != ENGINE_STATUS_OK) {
            return export_status;
        }
    }
    if (!engine->createMediaLayer(
            params->composition_id,
            source,
            params->start_frame,
            params->layer_duration_frames,
            params->label_slot,
            explicit_name,
            out_layer_id)) {
        SetLastError("engine_create_media_layer: renderer failed to create media layer");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_get_transform_override(
    void* handle,
    uint32_t composition_id,
    uint32_t layer_id,
    uint32_t target_kind,
    uint64_t source_instance_id,
    EngineTransformOverride* out_transform) {
    if (!handle) {
        SetLastError("engine_get_transform_override: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!out_transform) {
        SetLastError("engine_get_transform_override: null output transform");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    *out_transform = engine_transform_override_defaults_v1();
    if (composition_id == 0u || layer_id == 0u ||
        target_kind > static_cast<uint32_t>(ENGINE_TRANSFORM_TARGET_SOURCE_INSTANCE) ||
        (target_kind == static_cast<uint32_t>(ENGINE_TRANSFORM_TARGET_SOURCE_INSTANCE) &&
         source_instance_id == 0u)) {
        SetLastError("engine_get_transform_override: ids must be set");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    auto* engine = EngineFromHandle(handle);
    AnimationAPP::LayerTransform native_transform;
    if (!engine->getTransformOverride(
            composition_id,
            layer_id,
            static_cast<AnimationAPP::TransformTargetKind>(target_kind),
            source_instance_id,
            &native_transform)) {
        SetLastError("engine_get_transform_override: renderer failed to read transform");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    WriteEngineTransformOverride(
        composition_id,
        layer_id,
        target_kind,
        source_instance_id,
        native_transform,
        out_transform);
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_set_transform_override(
    void* handle,
    const EngineTransformOverride* transform) {
    if (!handle) {
        SetLastError("engine_set_transform_override: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    const EngineStatus validation_status =
        AnimationAPP::validate_transform_override(
            transform,
            "engine_set_transform_override",
            LastErrorSink());
    if (validation_status != ENGINE_STATUS_OK) {
        return validation_status;
    }

    auto* engine = EngineFromHandle(handle);
    {
        const EngineStatus export_status =
            RejectIfMediaExportActive(engine, "engine_set_transform_override");
        if (export_status != ENGINE_STATUS_OK) {
            return export_status;
        }
    }
    if (!engine->setTransformOverride(
            transform->composition_id,
            transform->layer_id,
            static_cast<AnimationAPP::TransformTargetKind>(transform->target_kind),
            transform->source_instance_id,
            LayerTransformFromEngineTransformOverride(*transform))) {
        SetLastError("engine_set_transform_override: renderer failed to update transform");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_reset_transform_override(
    void* handle,
    uint32_t composition_id,
    uint32_t layer_id,
    uint32_t target_kind,
    uint64_t source_instance_id) {
    if (!handle) {
        SetLastError("engine_reset_transform_override: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (composition_id == 0u || layer_id == 0u ||
        target_kind > static_cast<uint32_t>(ENGINE_TRANSFORM_TARGET_SOURCE_INSTANCE) ||
        (target_kind == static_cast<uint32_t>(ENGINE_TRANSFORM_TARGET_SOURCE_INSTANCE) &&
         source_instance_id == 0u)) {
        SetLastError("engine_reset_transform_override: ids must be set");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    auto* engine = EngineFromHandle(handle);
    {
        const EngineStatus export_status =
            RejectIfMediaExportActive(engine, "engine_reset_transform_override");
        if (export_status != ENGINE_STATUS_OK) {
            return export_status;
        }
    }
    if (!engine->resetTransformOverride(
            composition_id,
            layer_id,
            static_cast<AnimationAPP::TransformTargetKind>(target_kind),
            source_instance_id)) {
        SetLastError("engine_reset_transform_override: renderer failed to reset transform");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_add_layer_effect(
    void* handle,
    const EngineLayerEffectParams* params,
    uint32_t* out_effect_index) {
    if (!handle) {
        SetLastError("engine_add_layer_effect: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!out_effect_index) {
        SetLastError("engine_add_layer_effect: null output effect index");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    *out_effect_index = 0u;
    const EngineStatus validation_status =
        AnimationAPP::validate_layer_effect_params(
            params,
            "engine_add_layer_effect",
            LastErrorSink(),
            false);
    if (validation_status != ENGINE_STATUS_OK) {
        return validation_status;
    }

    AnimationAPP::Effect effect;
    effect.type = static_cast<AnimationAPP::EffectType>(params->effect_type);
    effect.enabled = params->enabled != 0u;
    effect.param0 = params->param0;
    effect.param1 = params->param1;
    effect.param2 = params->param2;
    effect.param3 = params->param3;

    auto* engine = EngineFromHandle(handle);
    {
        const EngineStatus export_status =
            RejectIfMediaExportActive(engine, "engine_add_layer_effect");
        if (export_status != ENGINE_STATUS_OK) {
            return export_status;
        }
    }
    if (!engine->addLayerEffect(
            params->composition_id,
            params->layer_id,
            effect,
            out_effect_index)) {
        SetLastError("engine_add_layer_effect: renderer failed to add effect");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_update_layer_effect(
    void* handle,
    const EngineLayerEffectParams* params) {
    if (!handle) {
        SetLastError("engine_update_layer_effect: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    const EngineStatus validation_status =
        AnimationAPP::validate_layer_effect_params(
            params,
            "engine_update_layer_effect",
            LastErrorSink(),
            true);
    if (validation_status != ENGINE_STATUS_OK) {
        return validation_status;
    }

    AnimationAPP::Effect effect;
    effect.type = static_cast<AnimationAPP::EffectType>(params->effect_type);
    effect.enabled = params->enabled != 0u;
    effect.param0 = params->param0;
    effect.param1 = params->param1;
    effect.param2 = params->param2;
    effect.param3 = params->param3;

    auto* engine = EngineFromHandle(handle);
    {
        const EngineStatus export_status =
            RejectIfMediaExportActive(engine, "engine_update_layer_effect");
        if (export_status != ENGINE_STATUS_OK) {
            return export_status;
        }
    }
    if (!engine->updateLayerEffect(
            params->composition_id,
            params->layer_id,
            params->effect_index,
            effect)) {
        SetLastError("engine_update_layer_effect: renderer failed to update effect");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_remove_layer_effect(
    void* handle,
    uint32_t composition_id,
    uint32_t layer_id,
    uint32_t effect_index) {
    if (!handle) {
        SetLastError("engine_remove_layer_effect: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (composition_id == 0u || layer_id == 0u) {
        SetLastError("engine_remove_layer_effect: composition_id and layer_id must be > 0");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    auto* engine = EngineFromHandle(handle);
    {
        const EngineStatus export_status =
            RejectIfMediaExportActive(engine, "engine_remove_layer_effect");
        if (export_status != ENGINE_STATUS_OK) {
            return export_status;
        }
    }
    if (!engine->removeLayerEffect(composition_id, layer_id, effect_index)) {
        SetLastError("engine_remove_layer_effect: renderer failed to remove effect");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_set_layer_effect_enabled(
    void* handle,
    uint32_t composition_id,
    uint32_t layer_id,
    uint32_t effect_index,
    uint32_t enabled) {
    if (!handle) {
        SetLastError("engine_set_layer_effect_enabled: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (composition_id == 0u || layer_id == 0u || enabled > 1u) {
        SetLastError("engine_set_layer_effect_enabled: invalid arguments");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    auto* engine = EngineFromHandle(handle);
    {
        const EngineStatus export_status =
            RejectIfMediaExportActive(engine, "engine_set_layer_effect_enabled");
        if (export_status != ENGINE_STATUS_OK) {
            return export_status;
        }
    }
    if (!engine->setLayerEffectEnabled(
            composition_id,
            layer_id,
            effect_index,
            enabled != 0u)) {
        SetLastError("engine_set_layer_effect_enabled: renderer failed to toggle effect");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_precompose_layers(
    void* handle,
    uint32_t composition_id,
    const uint32_t* layer_ids,
    uint32_t layer_count,
    const char* name,
    uint32_t label_slot,
    uint32_t* out_composition_id,
    uint32_t* out_layer_id) {
    if (!handle) {
        SetLastError("engine_precompose_layers: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (composition_id == 0u || !layer_ids || layer_count < 2u) {
        SetLastError("engine_precompose_layers: invalid composition or layer ids");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!AnimationAPP::has_non_whitespace_text(name)) {
        SetLastError("engine_precompose_layers: name must contain non-whitespace text");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (label_slot > 16u) {
        SetLastError("engine_precompose_layers: label_slot must be between 0 and 16");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    const std::string composition_name(name);
    if (!out_composition_id || !out_layer_id) {
        SetLastError("engine_precompose_layers: null output id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    *out_composition_id = 0u;
    *out_layer_id = 0u;

    auto* engine = EngineFromHandle(handle);
    {
        const EngineStatus export_status =
            RejectIfMediaExportActive(engine, "engine_precompose_layers");
        if (export_status != ENGINE_STATUS_OK) {
            return export_status;
        }
    }
    if (!engine->precomposeLayers(
            composition_id,
            layer_ids,
            layer_count,
            composition_name,
            label_slot,
            out_composition_id,
            out_layer_id)) {
        SetLastError("engine_precompose_layers: renderer failed to precompose layers");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_set_active_composition(
    void* handle,
    uint32_t composition_id) {
    if (!handle) {
        SetLastError("engine_set_active_composition: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (composition_id == 0u) {
        SetLastError("engine_set_active_composition: invalid composition id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    auto* engine = EngineFromHandle(handle);
    {
        const EngineStatus export_status =
            RejectIfMediaExportActive(engine, "engine_set_active_composition");
        if (export_status != ENGINE_STATUS_OK) {
            return export_status;
        }
    }
    if (!engine->setActiveComposition(composition_id)) {
        SetLastError("engine_set_active_composition: renderer failed to set active composition");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_set_active_layer(
    void* handle,
    uint32_t composition_id,
    uint32_t layer_id) {
    if (!handle) {
        SetLastError("engine_set_active_layer: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (composition_id == 0u) {
        SetLastError("engine_set_active_layer: invalid composition id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    auto* engine = EngineFromHandle(handle);
    {
        const EngineStatus export_status =
            RejectIfMediaExportActive(engine, "engine_set_active_layer");
        if (export_status != ENGINE_STATUS_OK) {
            return export_status;
        }
    }
    if (!engine->setActiveLayer(composition_id, layer_id)) {
        SetLastError("engine_set_active_layer: renderer failed to set active layer");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_set_active_frame(
    void* handle,
    uint32_t composition_id,
    int64_t frame_index) {
    if (!handle) {
        SetLastError("engine_set_active_frame: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (composition_id == 0u || frame_index < 0) {
        SetLastError("engine_set_active_frame: invalid composition id or frame index");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    auto* engine = EngineFromHandle(handle);
    {
        const EngineStatus export_status =
            RejectIfMediaExportActive(engine, "engine_set_active_frame");
        if (export_status != ENGINE_STATUS_OK) {
            return export_status;
        }
    }
    const bool ok = engine->setActiveFrame(
        composition_id,
        AnimationAPP::FrameTime{frame_index});
    if (AnimationAPP::playback_trace_enabled()) {
        ENGINE_LOG(
            "[playback.trace] engine_set_active_frame ok=%d "
            "composition_id=%u frame_index=%lld",
            ok ? 1 : 0,
            static_cast<unsigned>(composition_id),
            static_cast<long long>(frame_index));
    }
    if (!ok) {
        SetLastError("engine_set_active_frame: renderer failed to set active frame");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_get_composition_layers(
    void* handle,
    uint32_t composition_id,
    EngineCompositionLayerList* out_list,
    EngineLayerSummary* out_layers,
    uint32_t layer_capacity) {
    if (!handle) {
        SetLastError("engine_get_composition_layers: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (composition_id == 0u) {
        SetLastError("engine_get_composition_layers: invalid composition id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!out_list) {
        SetLastError("engine_get_composition_layers: null output list");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (out_list->struct_size < sizeof(EngineCompositionLayerList)) {
        SetLastError("engine_get_composition_layers: unsupported list struct_size");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (out_list->version != ENGINE_COMPOSITION_LAYER_LIST_VERSION_1) {
        SetLastError("engine_get_composition_layers: unsupported list version");
        return ENGINE_STATUS_UNSUPPORTED;
    }
    if (!out_layers && layer_capacity != 0u) {
        SetLastError("engine_get_composition_layers: layer buffer missing");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    auto* engine = EngineFromHandle(handle);
    EngineCompositionLayerList count_list =
        engine_composition_layer_list_defaults_v1();
    if (!engine->getCompositionLayers(
            composition_id,
            &count_list,
            nullptr,
            0u)) {
        SetLastError("engine_get_composition_layers: renderer failed to query layers");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    if (out_layers && layer_capacity < count_list.layer_count) {
        *out_list = count_list;
        SetLastError("engine_get_composition_layers: layer buffer too small");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!engine->getCompositionLayers(
            composition_id,
            out_list,
            out_layers,
            layer_capacity)) {
        SetLastError("engine_get_composition_layers: renderer failed to write layers");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_get_layer_effect_stack(
    void* handle,
    uint32_t composition_id,
    uint32_t layer_id,
    EngineLayerEffectList* out_list,
    EngineLayerEffectSummary* out_effects,
    uint32_t effect_capacity) {
    if (!handle) {
        SetLastError("engine_get_layer_effect_stack: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (composition_id == 0u || layer_id == 0u) {
        SetLastError("engine_get_layer_effect_stack: invalid composition or layer id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!out_list) {
        SetLastError("engine_get_layer_effect_stack: null output list");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (out_list->struct_size < sizeof(EngineLayerEffectList)) {
        SetLastError("engine_get_layer_effect_stack: unsupported list struct_size");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (out_list->version != ENGINE_LAYER_EFFECT_LIST_VERSION_1) {
        SetLastError("engine_get_layer_effect_stack: unsupported list version");
        return ENGINE_STATUS_UNSUPPORTED;
    }
    if (!out_effects && effect_capacity != 0u) {
        SetLastError("engine_get_layer_effect_stack: effect buffer missing");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    auto* engine = EngineFromHandle(handle);
    EngineLayerEffectList count_list =
        engine_layer_effect_list_defaults_v1();
    if (!engine->getLayerEffectStack(
            composition_id,
            layer_id,
            &count_list,
            nullptr,
            0u)) {
        SetLastError("engine_get_layer_effect_stack: renderer failed to query effect stack");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    if (out_effects && effect_capacity < count_list.effect_count) {
        *out_list = count_list;
        SetLastError("engine_get_layer_effect_stack: effect buffer too small");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!engine->getLayerEffectStack(
            composition_id,
            layer_id,
            out_list,
            out_effects,
            effect_capacity)) {
        SetLastError("engine_get_layer_effect_stack: renderer failed to write effect stack");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_get_composition_timeline(
    void* handle,
    uint32_t composition_id,
    EngineCompositionTimeline* out_timeline,
    EngineRasterLayerTimeline* out_layers,
    uint32_t layer_capacity,
    EngineExposureSpanSummary* out_exposures,
    uint32_t exposure_capacity,
    EngineAnimatedPropertyGroup* out_property_groups,
    uint32_t property_group_capacity,
    EngineAnimatedPropertyChannel* out_property_channels,
    uint32_t property_channel_capacity,
    EngineAnimationKeyframeSummary* out_keyframes,
    uint32_t keyframe_capacity) {
    if (!handle) {
        SetLastError("engine_get_composition_timeline: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (composition_id == 0u) {
        SetLastError("engine_get_composition_timeline: invalid composition id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!out_timeline) {
        SetLastError("engine_get_composition_timeline: null output timeline");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (out_timeline->struct_size < sizeof(EngineCompositionTimeline)) {
        SetLastError("engine_get_composition_timeline: unsupported timeline struct_size");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (out_timeline->version != ENGINE_COMPOSITION_TIMELINE_VERSION_1) {
        SetLastError("engine_get_composition_timeline: unsupported timeline version");
        return ENGINE_STATUS_UNSUPPORTED;
    }
    if (!out_layers && layer_capacity != 0u) {
        SetLastError("engine_get_composition_timeline: layer buffer missing");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!out_exposures && exposure_capacity != 0u) {
        SetLastError("engine_get_composition_timeline: exposure buffer missing");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!out_property_groups && property_group_capacity != 0u) {
        SetLastError("engine_get_composition_timeline: property group buffer missing");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!out_property_channels && property_channel_capacity != 0u) {
        SetLastError("engine_get_composition_timeline: property channel buffer missing");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!out_keyframes && keyframe_capacity != 0u) {
        SetLastError("engine_get_composition_timeline: keyframe buffer missing");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    auto* engine = EngineFromHandle(handle);
    EngineCompositionTimeline count_timeline =
        engine_composition_timeline_defaults_v1();
    if (!engine->getCompositionTimeline(
            composition_id,
            &count_timeline,
            nullptr,
            0u,
            nullptr,
            0u,
            nullptr,
            0u,
            nullptr,
            0u,
            nullptr,
            0u)) {
        SetLastError("engine_get_composition_timeline: renderer failed to query timeline");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    if (out_layers && layer_capacity < count_timeline.raster_layer_count) {
        *out_timeline = count_timeline;
        SetLastError("engine_get_composition_timeline: layer buffer too small");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (out_exposures && exposure_capacity < count_timeline.exposure_count) {
        *out_timeline = count_timeline;
        SetLastError("engine_get_composition_timeline: exposure buffer too small");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (out_property_groups &&
        property_group_capacity < count_timeline.animated_property_group_count) {
        *out_timeline = count_timeline;
        SetLastError("engine_get_composition_timeline: property group buffer too small");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (out_property_channels &&
        property_channel_capacity < count_timeline.animated_property_channel_count) {
        *out_timeline = count_timeline;
        SetLastError("engine_get_composition_timeline: property channel buffer too small");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (out_keyframes && keyframe_capacity < count_timeline.keyframe_count) {
        *out_timeline = count_timeline;
        SetLastError("engine_get_composition_timeline: keyframe buffer too small");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!engine->getCompositionTimeline(
            composition_id,
            out_timeline,
            out_layers,
            layer_capacity,
            out_exposures,
            exposure_capacity,
            out_property_groups,
            property_group_capacity,
            out_property_channels,
            property_channel_capacity,
            out_keyframes,
            keyframe_capacity)) {
        SetLastError("engine_get_composition_timeline: renderer failed to write timeline");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

void engine_set_log_callback(void (*callback)(int level, const char* msg)) {
    AnimationAPP::setLogCallback(callback);
}

void engine_log_message(int level, const char* message) {
    if (!message) {
        return;
    }
    AnimationAPP::engineLog(level, "%s", message);
}

EngineResponse engine_post_command(void* handle, const EngineCommandType type, const std::uint8_t* payload, size_t payload_size) {

    EngineResponse response{};
    response.statusCode = 1;
    
    if (!handle) {
        SetLastError("engine_post_command: null engine handle");
        return response;
    }
    if (payload_size > 0 && !payload) {
        SetLastError("engine_post_command: non-empty payload has null pointer");
        return response;
    }

    auto* engine = EngineFromHandle(handle);
    if (!engine) {
        SetLastError("engine_post_command: invalid renderer handle");
        return response;
    }

    response = HandleEngineCommand(engine, type, payload, payload_size);
    if (response.statusCode == 0) {
        ClearLastError();
    }
    return response;
}

void engine_release_command_response_payload(void) {
    AnimationAPP::EngineCommandHandler::release_response_payload();
}

const char* engine_last_error(void) {
    std::lock_guard<std::mutex> lock(g_last_error_mutex);
    return g_last_error.empty() ? nullptr : g_last_error.c_str();
}

size_t engine_last_error_copy(char* out_buffer, size_t out_buffer_size) {
    std::lock_guard<std::mutex> lock(g_last_error_mutex);
    const size_t needed = g_last_error.size();
    if (!out_buffer || out_buffer_size == 0) {
        return needed;
    }

    const size_t copy_len = (needed < out_buffer_size - 1) ? needed : (out_buffer_size - 1);
    std::memcpy(out_buffer, g_last_error.data(), copy_len);
    out_buffer[copy_len] = '\0';
    return needed;
}

} // extern "C"
