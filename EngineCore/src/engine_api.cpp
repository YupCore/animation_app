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
#include <string>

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

EngineFrameInfo engine_render_frame(void* handle, uint64_t frame_id, void* dst, int stride) {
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

    auto finish_info = [&]() {
        info.needs_more_frames = engine->needsContinuousRendering() ? 1 : 0;
        return info;
    };

    const bool shouldRender = (frame_id == 0) || engine->needsContinuousRendering();
    if (shouldRender && AnimationAPP::render_debug_enabled()) {
        ENGINE_LOG(
            "[render.debug] engine_render_frame render frame_id=%llu output=%dx%d",
            static_cast<unsigned long long>(frame_id),
            info.width,
            info.height);
    }

    if (!shouldRender) return finish_info();

    const auto render_start = std::chrono::steady_clock::now();
    const AnimationAPP::RenderFrameResult frame_result =
        engine->renderFrame(frame_id == 0);
    const auto render_end = std::chrono::steady_clock::now();
    if (frame_result.unchanged()) {
        return finish_info();
    }
    if (frame_result.failed()) {
        SetLastError("engine_render_frame: renderer failed to render frame");
        return info;
    }
    const auto readback_start = std::chrono::steady_clock::now();
    if (frame_result.presentationPublished()) {
        engine->readPixels(dst, stride);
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
    info.presentation_published =
        frame_result.presentationPublished() ? 1 : 0;
    info.needs_more_frames = engine->needsContinuousRendering() ? 1 : 0;
    if (AnimationAPP::render_debug_enabled()) {
        ENGINE_LOG(
            "[render.debug] engine_render_frame rendered frame_id=%llu readback_us=%llu",
            static_cast<unsigned long long>(frame_id),
            static_cast<unsigned long long>(info.readback_time_us));
        AnimationAPP::render_debug_log_gl_errors("engine_render_frame");
    }

    return info;
}

EngineStatus engine_render_frame_to_current_surface(
    void* handle,
    uint64_t frame_id,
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
        info.needs_more_frames = engine->needsContinuousRendering() ? 1 : 0;
        *out_info = info;
        ClearLastError();
        return ENGINE_STATUS_OK;
    }

    const bool should_render =
        (frame_id == 0) || engine->needsContinuousRendering();
    AnimationAPP::RenderFrameResult frame_result =
        AnimationAPP::RenderFrameResult::kUnchanged;
    const auto render_start = std::chrono::steady_clock::now();
    if (should_render) {
        frame_result = engine->renderFrame(frame_id == 0);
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
    info.needs_more_frames = engine->needsContinuousRendering() ? 1 : 0;
    *out_info = info;
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_render_thumbnail_rgba8(
    void* handle,
    const EngineThumbnailRequest* request,
    void* dst,
    size_t dst_size,
    EngineThumbnailResult* out_result) {
    if (!handle) {
        SetLastError("engine_render_thumbnail_rgba8: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!request || !dst || !out_result) {
        SetLastError("engine_render_thumbnail_rgba8: null argument");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (request->struct_size != sizeof(EngineThumbnailRequest) ||
        request->version != ENGINE_THUMBNAIL_REQUEST_VERSION_1) {
        SetLastError("engine_render_thumbnail_rgba8: unsupported request version");
        return ENGINE_STATUS_UNSUPPORTED;
    }
    if (request->source_kind > ENGINE_THUMBNAIL_SOURCE_COMPOSITION ||
        request->crop_mode > ENGINE_THUMBNAIL_CROP_FULL_FRAME ||
        request->output_size == 0u ||
        request->output_size > 1024u) {
        SetLastError("engine_render_thumbnail_rgba8: invalid request");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    const size_t required_size =
        static_cast<size_t>(request->output_size) *
        static_cast<size_t>(request->output_size) * 4u;
    if (dst_size < required_size) {
        SetLastError("engine_render_thumbnail_rgba8: output buffer too small");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    auto* engine = EngineFromHandle(handle);
    if (!engine) {
        SetLastError("engine_render_thumbnail_rgba8: invalid renderer handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!engine->renderThumbnailRgba8(
            *request,
            static_cast<std::uint8_t*>(dst),
            dst_size,
            out_result)) {
        SetLastError("engine_render_thumbnail_rgba8: renderer failed to build thumbnail");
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
    engine->requestFrame();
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
    if (!engine->loadProjectFromFile(path)) {
        SetLastError(std::string("engine_load_project: failed to load project from '") + path + "'");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    engine->requestFrame();
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_import_image(void* handle, const char* path, uint32_t flags) {
    if (!handle) {
        SetLastError("engine_import_image: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!path || !*path) {
        SetLastError("engine_import_image: empty path");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    constexpr uint32_t kSupportedFlags = ENGINE_IMPORT_IMAGE_FLAG_FIT_TO_LAYER_BOUNDS;
    if ((flags & ~kSupportedFlags) != 0u) {
        SetLastError("engine_import_image: unsupported flags");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    auto* engine = EngineFromHandle(handle);
    if (!engine) {
        SetLastError("engine_import_image: invalid renderer handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }

    const bool fit_to_layer_bounds =
        (flags & ENGINE_IMPORT_IMAGE_FLAG_FIT_TO_LAYER_BOUNDS) != 0u;
    if (!engine->importImageToActiveRasterLayer(path, fit_to_layer_bounds)) {
        SetLastError(
            std::string("engine_import_image: failed to import image '") + path + "'");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    engine->requestFrame();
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
    if (!engine->updateCompositionSettings(
            params->composition_id,
            native_params)) {
        SetLastError("engine_update_composition_settings: renderer failed to update composition settings");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    engine->requestFrame();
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
    if (!engine->deleteComposition(composition_id)) {
        SetLastError("engine_delete_composition: renderer failed to delete composition");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    engine->requestFrame();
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
    if (!engine->setDefaultComposition(composition_id)) {
        SetLastError("engine_set_default_composition: renderer failed to set default composition");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    engine->requestFrame();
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
    if (!engine->createRasterLayer(
            params->composition_id,
            AnimationAPP::to_exposure_creation_mode(params->creation_mode),
            params->label_slot,
            out_layer_id)) {
        SetLastError("engine_create_raster_layer: renderer failed to create raster layer");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    engine->requestFrame();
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
    if (!engine->createCompositionLayer(
            params->composition_id,
            params->source_composition_id,
            params->label_slot,
            out_layer_id)) {
        SetLastError("engine_create_composition_layer: renderer failed to create composition layer");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    engine->requestFrame();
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
    engine->requestFrame();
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
    if (!engine->setActiveComposition(composition_id)) {
        SetLastError("engine_set_active_composition: renderer failed to set active composition");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    engine->requestFrame();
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
    if (!engine->setActiveLayer(composition_id, layer_id)) {
        SetLastError("engine_set_active_layer: renderer failed to set active layer");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    engine->requestFrame();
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
    if (!engine->setActiveFrame(
            composition_id,
            AnimationAPP::FrameTime{frame_index})) {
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
