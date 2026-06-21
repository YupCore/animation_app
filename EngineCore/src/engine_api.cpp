#include "engine_api.h"
#include "common/log.h"
#include "engine/engine_api_validation.h"
#include "engine/engine_command_handler.h"
#include "engine/engine_instance.h"
#include "engine/media_batch_abi.h"
#include "io/media/codec_capability_probe.h"
#include "rendering/render_debug.h"

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace {

std::mutex g_last_error_mutex;
std::string g_last_error;

void SetLastError(const std::string &message);
void ClearLastError();

AnimationAPP::EngineApiErrorSink LastErrorSink() {
  return AnimationAPP::EngineApiErrorSink{SetLastError, ClearLastError};
}

AnimationAPP::EngineInstance *EngineFromHandle(void *handle) {
  return static_cast<AnimationAPP::EngineInstance *>(handle);
}

EngineStatus RejectIfMediaExportActive(AnimationAPP::EngineInstance *engine,
                                       const char *context) {
  if (!engine || engine->isDocumentMutationAllowed()) {
    return ENGINE_STATUS_OK;
  }
  SetLastError(std::string(context) + ": media export is active");
  return ENGINE_STATUS_ENGINE_FAILURE;
}

bool DecodeLayerMaskMode(std::uint32_t raw,
                         AnimationAPP::LayerMaskMode *out_mode) {
  if (!out_mode) {
    return false;
  }
  switch (raw) {
  case ENGINE_LAYER_MASK_MODE_NONE:
    *out_mode = AnimationAPP::LayerMaskMode::None;
    return true;
  case ENGINE_LAYER_MASK_MODE_ADD:
    *out_mode = AnimationAPP::LayerMaskMode::Add;
    return true;
  case ENGINE_LAYER_MASK_MODE_SUBTRACT:
    *out_mode = AnimationAPP::LayerMaskMode::Subtract;
    return true;
  case ENGINE_LAYER_MASK_MODE_INTERSECT:
    *out_mode = AnimationAPP::LayerMaskMode::Intersect;
    return true;
  case ENGINE_LAYER_MASK_MODE_LIGHTEN:
    *out_mode = AnimationAPP::LayerMaskMode::Lighten;
    return true;
  case ENGINE_LAYER_MASK_MODE_DARKEN:
    *out_mode = AnimationAPP::LayerMaskMode::Darken;
    return true;
  case ENGINE_LAYER_MASK_MODE_DIFFERENCE:
    *out_mode = AnimationAPP::LayerMaskMode::Difference;
    return true;
  default:
    return false;
  }
}

void SetLastError(const std::string &message) {
  std::lock_guard<std::mutex> lock(g_last_error_mutex);
  g_last_error = message;
}

void ClearLastError() {
  std::lock_guard<std::mutex> lock(g_last_error_mutex);
  g_last_error.clear();
}

void CopyBoundedText(char *out_buffer, size_t out_buffer_size,
                     const std::string &text) {
  if (!out_buffer || out_buffer_size == 0) {
    return;
  }
  const size_t copy_len =
      text.size() < out_buffer_size - 1 ? text.size() : out_buffer_size - 1;
  std::memcpy(out_buffer, text.data(), copy_len);
  out_buffer[copy_len] = '\0';
}

size_t CopyOptionalJsonResult(const std::optional<std::string> &payload,
                              char *out_buffer, size_t out_buffer_size) {
  if (!payload) {
    if (out_buffer && out_buffer_size > 0u) {
      out_buffer[0] = '\0';
    }
    return 0u;
  }
  if (out_buffer && out_buffer_size > 0u) {
    CopyBoundedText(out_buffer, out_buffer_size, *payload);
  }
  return payload->size();
}

std::uint32_t
ToEngineAudioPlaybackState(AnimationAPP::AudioPlaybackState state) {
  switch (state) {
  case AnimationAPP::AudioPlaybackState::Playing:
    return static_cast<std::uint32_t>(ENGINE_AUDIO_PLAYBACK_STATE_PLAYING);
  case AnimationAPP::AudioPlaybackState::Paused:
    return static_cast<std::uint32_t>(ENGINE_AUDIO_PLAYBACK_STATE_PAUSED);
  case AnimationAPP::AudioPlaybackState::Stopped:
  default:
    return static_cast<std::uint32_t>(ENGINE_AUDIO_PLAYBACK_STATE_STOPPED);
  }
}

} // namespace
extern "C" {

void *engine_create(const EngineInitParams *params) {
  if (!params) {
    SetLastError("engine_create: null init params");
    return nullptr;
  }
  if (!AnimationAPP::is_presentation_size_allowed(params->viewport_width,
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

  ENGINE_LOG("engine_create: OK (%dx%d)", params->viewport_width,
             params->viewport_height);
  return instance.release();
}

void engine_destroy(void *handle) {
  if (!handle)
    return;
  auto *instance = EngineFromHandle(handle);
  instance->shutdown();
  delete instance;
}

EngineStatus engine_resize(void *handle, int width, int height) {
  if (!handle) {
    SetLastError("engine_resize: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (width <= 0 || height <= 0) {
    SetLastError("engine_resize: dimensions must be > 0");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  if (!AnimationAPP::is_presentation_size_allowed(width, height)) {
    SetLastError("engine_resize: presentation size exceeds 67M pixel budget");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }

  auto *engine = EngineFromHandle(handle);
  if (!engine) {
    SetLastError("engine_resize: invalid renderer handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }

  engine->setViewport(0, 0, width, height);
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus
engine_set_viewport_camera_context(void *handle,
                                   const EngineViewportCameraContext *context) {
  if (!handle) {
    SetLastError("engine_set_viewport_camera_context: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  const EngineStatus validation_status =
      AnimationAPP::validate_viewport_camera_context(
          context, "engine_set_viewport_camera_context", LastErrorSink());
  if (validation_status != ENGINE_STATUS_OK) {
    return validation_status;
  }

  auto *engine = EngineFromHandle(handle);
  if (!engine) {
    SetLastError("engine_set_viewport_camera_context: invalid renderer handle");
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

EngineStatus engine_pan_viewport_by(void *handle, float output_dx,
                                    float output_dy) {
  if (!handle) {
    SetLastError("engine_pan_viewport_by: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (!std::isfinite(output_dx) || !std::isfinite(output_dy)) {
    SetLastError("engine_pan_viewport_by: delta must be finite");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }

  auto *engine = EngineFromHandle(handle);
  if (!engine) {
    SetLastError("engine_pan_viewport_by: invalid renderer handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (!engine->panViewportByOutput(static_cast<double>(output_dx),
                                   static_cast<double>(output_dy))) {
    SetLastError("engine_pan_viewport_by: renderer rejected pan command");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_zoom_viewport_at(void *handle, float anchor_output_x,
                                     float anchor_output_y, float zoom_factor) {
  if (!handle) {
    SetLastError("engine_zoom_viewport_at: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (!std::isfinite(anchor_output_x) || !std::isfinite(anchor_output_y) ||
      !std::isfinite(zoom_factor) || zoom_factor <= 0.0f) {
    SetLastError("engine_zoom_viewport_at: anchor and zoom_factor must be "
                 "finite and zoom_factor > 0");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }

  auto *engine = EngineFromHandle(handle);
  if (!engine) {
    SetLastError("engine_zoom_viewport_at: invalid renderer handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (!engine->zoomViewportAtOutput(static_cast<double>(anchor_output_x),
                                    static_cast<double>(anchor_output_y),
                                    static_cast<double>(zoom_factor))) {
    SetLastError("engine_zoom_viewport_at: renderer rejected zoom command");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_reset_viewport_camera(void *handle) {
  if (!handle) {
    SetLastError("engine_reset_viewport_camera: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  auto *engine = EngineFromHandle(handle);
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

EngineStatus engine_set_viewport_actual_size(void *handle) {
  if (!handle) {
    SetLastError("engine_set_viewport_actual_size: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  auto *engine = EngineFromHandle(handle);
  if (!engine) {
    SetLastError("engine_set_viewport_actual_size: invalid renderer handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (!engine->setViewportActualSize()) {
    SetLastError("engine_set_viewport_actual_size: renderer rejected "
                 "actual-size command");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus
engine_set_viewport_sampling_mode(void *handle,
                                  EngineViewportSamplingMode mode) {
  if (!handle) {
    SetLastError("engine_set_viewport_sampling_mode: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (mode != ENGINE_VIEWPORT_SAMPLING_PIXELATED &&
      mode != ENGINE_VIEWPORT_SAMPLING_FILTERED) {
    SetLastError(
        "engine_set_viewport_sampling_mode: unsupported sampling mode");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }

  auto *engine = EngineFromHandle(handle);
  if (!engine) {
    SetLastError("engine_set_viewport_sampling_mode: invalid renderer handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  const AnimationAPP::ViewportSamplingMode renderer_mode =
      mode == ENGINE_VIEWPORT_SAMPLING_FILTERED
          ? AnimationAPP::ViewportSamplingMode::Filtered
          : AnimationAPP::ViewportSamplingMode::Pixelated;
  if (!engine->setViewportSamplingMode(renderer_mode)) {
    SetLastError("engine_set_viewport_sampling_mode: renderer rejected "
                 "sampling command");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_set_viewport_proxy_level(void *handle,
                                             EngineViewportProxyLevel level) {
  if (!handle) {
    SetLastError("engine_set_viewport_proxy_level: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (level != ENGINE_VIEWPORT_PROXY_FULL &&
      level != ENGINE_VIEWPORT_PROXY_HALF &&
      level != ENGINE_VIEWPORT_PROXY_THIRD &&
      level != ENGINE_VIEWPORT_PROXY_QUARTER) {
    SetLastError("engine_set_viewport_proxy_level: unsupported proxy level");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }

  auto *engine = EngineFromHandle(handle);
  if (!engine) {
    SetLastError("engine_set_viewport_proxy_level: invalid renderer handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  AnimationAPP::RasterProxyLevel renderer_level = AnimationAPP::RasterProxyLevel::Full;
  switch (level) {
  case ENGINE_VIEWPORT_PROXY_HALF:
    renderer_level = AnimationAPP::RasterProxyLevel::Half;
    break;
  case ENGINE_VIEWPORT_PROXY_THIRD:
    renderer_level = AnimationAPP::RasterProxyLevel::Third;
    break;
  case ENGINE_VIEWPORT_PROXY_QUARTER:
    renderer_level = AnimationAPP::RasterProxyLevel::Quarter;
    break;
  case ENGINE_VIEWPORT_PROXY_FULL:
  default:
    renderer_level = AnimationAPP::RasterProxyLevel::Full;
    break;
  }
  if (!engine->setViewportProxyLevel(renderer_level)) {
    SetLastError("engine_set_viewport_proxy_level: renderer rejected proxy level");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_set_present_transparency_background(void *handle, int mode,
                                                        float r, float g,
                                                        float b) {
  if (!handle) {
    SetLastError(
        "engine_set_present_transparency_background: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if ((mode != 0 && mode != 1) || !std::isfinite(r) || !std::isfinite(g) ||
      !std::isfinite(b)) {
    SetLastError(
        "engine_set_present_transparency_background: invalid arguments");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }

  auto *engine = EngineFromHandle(handle);
  if (!engine) {
    SetLastError(
        "engine_set_present_transparency_background: invalid renderer handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  engine->setTransparencyBackground(
      mode == 1 ? AnimationAPP::TransparencyBackgroundMode::Solid
                : AnimationAPP::TransparencyBackgroundMode::Checker,
      r, g, b);
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_set_transform_overlay_settings(
    void *handle, const EngineTransformOverlaySettings *settings) {
  if (!handle) {
    SetLastError("engine_set_transform_overlay_settings: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  const EngineStatus validation_status =
      AnimationAPP::validate_transform_overlay_settings(
          settings, "engine_set_transform_overlay_settings", LastErrorSink());
  if (validation_status != ENGINE_STATUS_OK) {
    return validation_status;
  }

  auto *engine = EngineFromHandle(handle);
  if (!engine) {
    SetLastError(
        "engine_set_transform_overlay_settings: invalid renderer handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (!engine->setTransformOverlaySettings(*settings)) {
    SetLastError("engine_set_transform_overlay_settings: renderer rejected "
                 "overlay settings");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_get_viewport_camera_snapshot(
    void *handle, EngineViewportCameraSnapshot *out_snapshot) {
  if (!handle) {
    SetLastError("engine_get_viewport_camera_snapshot: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (!out_snapshot) {
    SetLastError("engine_get_viewport_camera_snapshot: null output snapshot");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  if (out_snapshot->struct_size < sizeof(EngineViewportCameraSnapshot)) {
    SetLastError("engine_get_viewport_camera_snapshot: unsupported snapshot "
                 "struct_size");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  if (out_snapshot->version != ENGINE_VIEWPORT_CAMERA_SNAPSHOT_VERSION_1) {
    SetLastError(
        "engine_get_viewport_camera_snapshot: unsupported snapshot version");
    return ENGINE_STATUS_UNSUPPORTED;
  }

  auto *engine = EngineFromHandle(handle);
  if (!engine) {
    SetLastError(
        "engine_get_viewport_camera_snapshot: invalid renderer handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (!engine->getViewportCameraSnapshot(out_snapshot)) {
    SetLastError("engine_get_viewport_camera_snapshot: renderer failed to "
                 "produce snapshot");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineFrameInfo engine_render_frame(void *handle, int force_present, void *dst,
                                    int stride) {
  EngineFrameInfo info{};
  if (!handle || !dst)
    return info;

  auto *engine = EngineFromHandle(handle);
  if (!engine)
    return info;

  info.width = engine->viewportWidth();
  info.height = engine->viewportHeight();
  info.composition_id = engine->activeCompositionId();
  info.frame_index = engine->activeFrameIndex();

  if (!engine->hasActiveProject()) {
    return info;
  }

  auto finish_info = [&]() { return info; };

  const bool shouldRender =
      force_present != 0 || engine->needsContinuousRendering();
  if (shouldRender && AnimationAPP::render_debug_enabled()) {
    ENGINE_LOG(
        "[render.debug] engine_render_frame render force=%d output=%dx%d",
        force_present != 0 ? 1 : 0, info.width, info.height);
  }

  if (!shouldRender)
    return finish_info();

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
      std::chrono::duration_cast<std::chrono::microseconds>(render_end -
                                                            render_start)
          .count());
  info.readback_time_us = static_cast<uint64_t>(
      std::chrono::duration_cast<std::chrono::microseconds>(readback_end -
                                                            readback_start)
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

EngineStatus
engine_pump_presentation(void *handle,
                         const EnginePresentationPumpParams *params, void *dst,
                         int stride, EnginePresentationPumpResult *out_result) {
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
  result.struct_size =
      static_cast<std::uint32_t>(sizeof(EnginePresentationPumpResult));
  auto *engine = EngineFromHandle(handle);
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

  const bool allow_frame_drop = params->allow_frame_drop != 0;
  bool audio_clock_frame_changed = false;
  const bool audio_clock_active =
      params->playback_active != 0 &&
      // Exact preview renders requested composition frames in order. Letting
      // the audio cursor skip ahead here violates the no-drop contract and
      // forces video decoders into expensive catch-up seeks.
      allow_frame_drop &&
      engine->syncPreviewFrameToAudioClock(&audio_clock_frame_changed);
  if (audio_clock_active) {
    result.audio_clock_active = 1;
    result.audio_clock_seeked = audio_clock_frame_changed ? 1 : 0;
    result.playback_frame_advanced = audio_clock_frame_changed ? 1 : 0;
  } else if (params->playback_active != 0 &&
             params->playback_advance_frames > 0u) {
    result.playback_frame_advanced =
        engine->advancePlaybackFrames(params->playback_advance_frames) ? 1 : 0;
  }

  const bool force_present = params->force_present != 0;
  engine->setPreviewFrameDropPolicy(allow_frame_drop);
  engine->setPreviewPlaybackActive(params->playback_active != 0);
  const bool playback_frame_advanced = result.playback_frame_advanced != 0;
  const bool should_render = force_present || playback_frame_advanced ||
                             engine->needsContinuousRendering();
  AnimationAPP::RenderFrameResult frame_result =
      AnimationAPP::RenderFrameResult::kUnchanged;

  const auto render_start = std::chrono::steady_clock::now();
  if (should_render) {
    frame_result = engine->renderFrame(force_present);
  }
  const auto render_end = std::chrono::steady_clock::now();
  if (frame_result.failed()) {
    SetLastError("engine_pump_presentation: renderer failed to render frame");
    *out_result = result;
    return ENGINE_STATUS_ENGINE_FAILURE;
  }

  const std::uint64_t current_render_time_us = static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::microseconds>(render_end -
                                                            render_start)
          .count());
  result.render_time_us = current_render_time_us;
  result.rendered = frame_result.rendered() ? 1 : 0;
  result.content_rendered = frame_result.contentRendered() ? 1 : 0;
  result.overlay_rendered = frame_result.overlayRendered() ? 1 : 0;
  result.queued_composition_id = engine->activeCompositionId();
  result.queued_frame_index = engine->activeFrameIndex();

  const bool should_readback =
      dst != nullptr && (frame_result.presentationPublished() ||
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
        dst, stride, queued_metadata, &published_metadata, allow_frame_drop);
    const auto readback_end = std::chrono::steady_clock::now();
    result.readback_time_us = static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::microseconds>(readback_end -
                                                              readback_start)
            .count());
    if (readback_published && published_metadata.valid) {
      result.readback_published = 1;
      result.published_composition_id = published_metadata.composition_id;
      result.published_frame_index = published_metadata.frame_index;
      result.render_time_us = published_metadata.render_time_us;
      result.content_rendered = published_metadata.content_rendered ? 1 : 0;
    } else if (allow_frame_drop) {
      result.readback_skipped = 1;
    }
  }

  *out_result = result;
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_render_frame_to_current_surface(void *handle,
                                                    int force_present) {
  if (!handle) {
    SetLastError("engine_render_frame_to_current_surface: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  auto *engine = EngineFromHandle(handle);
  if (!engine) {
    SetLastError(
        "engine_render_frame_to_current_surface: invalid renderer handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (!engine->renderFrameToCurrentSurface(force_present)) {
    SetLastError("engine_render_frame_to_current_surface: renderer failed to "
                 "render to current surface");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_get_active_composition_frame_interval_us(
    void *handle, std::uint64_t *out_frame_interval_us) {
  if (!handle || !out_frame_interval_us) {
    SetLastError(
        "engine_get_active_composition_frame_interval_us: invalid arguments");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  *out_frame_interval_us = 0u;
  auto *engine = EngineFromHandle(handle);
  if (!engine) {
    SetLastError("engine_get_active_composition_frame_interval_us: invalid "
                 "renderer handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (!engine->activeCompositionFrameIntervalUs(out_frame_interval_us)) {
    SetLastError("engine_get_active_composition_frame_interval_us: no active "
                 "composition timing");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_initialize_audio_playback(void *handle) {
  if (!handle) {
    SetLastError("engine_initialize_audio_playback: invalid engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  auto *engine = EngineFromHandle(handle);
  if (!engine) {
    SetLastError("engine_initialize_audio_playback: invalid engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (!engine->initializeAudioPlayback()) {
    SetLastError("engine_initialize_audio_playback: failed to initialize "
                 "playback device");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_shutdown_audio_playback(void *handle) {
  if (!handle) {
    SetLastError("engine_shutdown_audio_playback: invalid engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  auto *engine = EngineFromHandle(handle);
  if (!engine) {
    SetLastError("engine_shutdown_audio_playback: invalid engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  engine->shutdownAudioPlayback();
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_start_preview_audio_if_audible(void *handle,
                                                   int *out_started) {
  if (out_started) {
    *out_started = 0;
  }
  if (!handle) {
    SetLastError(
        "engine_start_preview_audio_if_audible: invalid engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  auto *engine = EngineFromHandle(handle);
  if (!engine) {
    SetLastError(
        "engine_start_preview_audio_if_audible: invalid engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  bool started = false;
  if (!engine->startPreviewAudioIfAudible(&started)) {
    SetLastError("engine_start_preview_audio_if_audible: failed to initialize "
                 "playback device");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  if (out_started) {
    *out_started = started ? 1 : 0;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_play_audio_from(void *handle, double timeline_seconds) {
  if (!handle || !std::isfinite(timeline_seconds) || timeline_seconds < 0.0) {
    SetLastError("engine_play_audio_from: invalid arguments");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  auto *engine = EngineFromHandle(handle);
  if (!engine) {
    SetLastError("engine_play_audio_from: invalid engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  engine->playAudioFrom(timeline_seconds);
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_pause_audio(void *handle) {
  if (!handle) {
    SetLastError("engine_pause_audio: invalid engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  auto *engine = EngineFromHandle(handle);
  if (!engine) {
    SetLastError("engine_pause_audio: invalid engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  engine->pauseAudio();
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_stop_audio(void *handle) {
  if (!handle) {
    SetLastError("engine_stop_audio: invalid engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  auto *engine = EngineFromHandle(handle);
  if (!engine) {
    SetLastError("engine_stop_audio: invalid engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  engine->stopAudio();
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_seek_audio(void *handle, double timeline_seconds) {
  if (!handle || !std::isfinite(timeline_seconds) || timeline_seconds < 0.0) {
    SetLastError("engine_seek_audio: invalid arguments");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  auto *engine = EngineFromHandle(handle);
  if (!engine) {
    SetLastError("engine_seek_audio: invalid engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  engine->seekAudio(timeline_seconds);
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus
engine_query_audio_playback_status(void *handle,
                                   EngineAudioPlaybackStatus *out_status) {
  if (!handle || !out_status) {
    SetLastError("engine_query_audio_playback_status: invalid arguments");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  if (out_status->struct_size < sizeof(EngineAudioPlaybackStatus) ||
      out_status->version != ENGINE_AUDIO_PLAYBACK_STATUS_VERSION_1) {
    SetLastError(
        "engine_query_audio_playback_status: unsupported status version");
    return ENGINE_STATUS_UNSUPPORTED;
  }
  auto *engine = EngineFromHandle(handle);
  if (!engine) {
    SetLastError("engine_query_audio_playback_status: invalid engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  const AnimationAPP::AudioPlaybackStatus status =
      engine->queryAudioPlaybackStatus();
  *out_status = engine_audio_playback_status_defaults_v1();
  out_status->device_ready = status.device_ready ? 1u : 0u;
  out_status->state = ToEngineAudioPlaybackState(status.state);
  out_status->timeline_sample_cursor = status.timeline_sample_cursor;
  out_status->timeline_seconds = status.timeline_seconds;
  out_status->underrun_count = status.underrun_count;
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_render_raster_payload_thumbnail_rgba8(
    void *handle, const EngineRasterPayloadThumbnailRequest *request, void *dst,
    size_t dst_size, EngineRasterPayloadThumbnailResult *out_result) {
  if (!handle) {
    SetLastError(
        "engine_render_raster_payload_thumbnail_rgba8: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (!request || !dst || !out_result) {
    SetLastError("engine_render_raster_payload_thumbnail_rgba8: null argument");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  if (request->struct_size != sizeof(EngineRasterPayloadThumbnailRequest) ||
      request->version != ENGINE_RASTER_PAYLOAD_THUMBNAIL_REQUEST_VERSION_1) {
    SetLastError("engine_render_raster_payload_thumbnail_rgba8: unsupported "
                 "request version");
    return ENGINE_STATUS_UNSUPPORTED;
  }
  if (request->payload_id == 0u || request->output_size == 0u ||
      request->output_size > 1024u) {
    SetLastError(
        "engine_render_raster_payload_thumbnail_rgba8: invalid request");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  const size_t required_size = static_cast<size_t>(request->output_size) *
                               static_cast<size_t>(request->output_size) * 4u;
  if (dst_size < required_size) {
    SetLastError("engine_render_raster_payload_thumbnail_rgba8: output buffer "
                 "too small");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }

  auto *engine = EngineFromHandle(handle);
  if (!engine) {
    SetLastError("engine_render_raster_payload_thumbnail_rgba8: invalid "
                 "renderer handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (!engine->renderRasterPayloadThumbnailRgba8(
          *request, static_cast<std::uint8_t *>(dst), dst_size, out_result)) {
    SetLastError("engine_render_raster_payload_thumbnail_rgba8: renderer "
                 "failed to build thumbnail");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_get_media_export_capabilities(
    void *handle, EngineMediaExportCapabilities *out_capabilities,
    EngineMediaExportCapability *out_entries, uint32_t entry_capacity) {
  if (!handle) {
    SetLastError("engine_get_media_export_capabilities: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  const EngineStatus validation_status =
      AnimationAPP::validate_media_export_capabilities_output(
          out_capabilities, out_entries, entry_capacity,
          "engine_get_media_export_capabilities", LastErrorSink());
  if (validation_status != ENGINE_STATUS_OK) {
    return validation_status;
  }

  auto *engine = EngineFromHandle(handle);
  if (!engine) {
    SetLastError(
        "engine_get_media_export_capabilities: invalid renderer handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }

  EngineMediaExportCapabilities count_only =
      engine_media_export_capabilities_defaults_v1();
  if (!engine->getMediaExportCapabilities(&count_only, nullptr, 0u)) {
    SetLastError("engine_get_media_export_capabilities: renderer failed to "
                 "query capabilities");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  if (out_entries && entry_capacity < count_only.capability_count) {
    *out_capabilities = count_only;
    SetLastError(
        "engine_get_media_export_capabilities: capability buffer too small");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  if (!engine->getMediaExportCapabilities(out_capabilities, out_entries,
                                          entry_capacity)) {
    SetLastError("engine_get_media_export_capabilities: renderer failed to "
                 "write capabilities");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus
engine_hardware_caps_reprobe(void *handle,
                             EngineHardwareCapsReprobeResult *out_result) {
  if (!handle) {
    SetLastError("engine_hardware_caps_reprobe: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (!out_result ||
      out_result->struct_size != sizeof(EngineHardwareCapsReprobeResult) ||
      out_result->version != ENGINE_HARDWARE_CAPS_REPROBE_VERSION_1) {
    SetLastError("engine_hardware_caps_reprobe: invalid output result");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }

  auto *engine = EngineFromHandle(handle);
  if (!engine) {
    SetLastError("engine_hardware_caps_reprobe: invalid renderer handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }

  AnimationAPP::media::HardwareCapsStartupResult startup =
      engine->reprobeHardwareCapabilities();
  out_result->cache_used = startup.cache_used ? 1u : 0u;
  out_result->reprobed = startup.reprobed ? 1u : 0u;
  CopyBoundedText(out_result->reason, sizeof(out_result->reason),
                  startup.reason);

  if (!startup.success) {
    SetLastError(startup.reason.empty()
                     ? "engine_hardware_caps_reprobe: probe failed"
                     : "engine_hardware_caps_reprobe: " + startup.reason);
    return ENGINE_STATUS_ENGINE_FAILURE;
  }

  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus
engine_poll_hardware_caps_progress(void *handle,
                                   EngineHardwareCapsProgress *out_progress) {
  if (!handle) {
    SetLastError("engine_poll_hardware_caps_progress: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (!out_progress ||
      out_progress->struct_size != sizeof(EngineHardwareCapsProgress) ||
      out_progress->version != ENGINE_HARDWARE_CAPS_PROGRESS_VERSION_1) {
    SetLastError("engine_poll_hardware_caps_progress: invalid output progress");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }

  auto *engine = EngineFromHandle(handle);
  if (!engine) {
    SetLastError("engine_poll_hardware_caps_progress: invalid renderer handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (!engine->pollHardwareCapsProgress(out_progress)) {
    SetLastError(
        "engine_poll_hardware_caps_progress: renderer failed to read progress");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }

  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus
engine_hardware_caps_initialize(void *handle,
                                EngineHardwareCapsReprobeResult *out_result) {
  if (!handle) {
    SetLastError("engine_hardware_caps_initialize: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (!out_result ||
      out_result->struct_size != sizeof(EngineHardwareCapsReprobeResult) ||
      out_result->version != ENGINE_HARDWARE_CAPS_REPROBE_VERSION_1) {
    SetLastError("engine_hardware_caps_initialize: invalid output result");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }

  auto *engine = EngineFromHandle(handle);
  if (!engine) {
    SetLastError("engine_hardware_caps_initialize: invalid renderer handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }

  AnimationAPP::media::HardwareCapsStartupResult startup =
      engine->initializeHardwareCapabilities(false);
  out_result->cache_used = startup.cache_used ? 1u : 0u;
  out_result->reprobed = startup.reprobed ? 1u : 0u;
  CopyBoundedText(out_result->reason, sizeof(out_result->reason),
                  startup.reason);

  if (!startup.success) {
    SetLastError(startup.reason.empty()
                     ? "engine_hardware_caps_initialize: probe failed"
                     : "engine_hardware_caps_initialize: " + startup.reason);
    return ENGINE_STATUS_ENGINE_FAILURE;
  }

  ClearLastError();
  return ENGINE_STATUS_OK;
}

size_t engine_hardware_caps_json(void *handle, char *out_buffer,
                                 size_t out_buffer_size) {
  if (!handle) {
    SetLastError("engine_hardware_caps_json: null engine handle");
    return 0u;
  }

  auto *engine = EngineFromHandle(handle);
  if (!engine) {
    SetLastError("engine_hardware_caps_json: invalid renderer handle");
    return 0u;
  }

  const std::optional<AnimationAPP::media::HardwareCapabilities> caps =
      engine->hardwareCapabilitiesSnapshot();
  if (!caps) {
    ClearLastError();
    if (out_buffer && out_buffer_size > 0u) {
      out_buffer[0] = '\0';
    }
    return 0u;
  }

  const std::string text = AnimationAPP::media::to_json(*caps);
  if (out_buffer && out_buffer_size > 0u) {
    CopyBoundedText(out_buffer, out_buffer_size, text);
  }
  ClearLastError();
  return text.size();
}

EngineStatus
engine_start_media_export(void *handle,
                          const EngineMediaExportRequest *request) {
  if (!handle) {
    SetLastError("engine_start_media_export: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  const EngineStatus validation_status =
      AnimationAPP::validate_media_export_request(
          request, "engine_start_media_export", LastErrorSink());
  if (validation_status != ENGINE_STATUS_OK) {
    return validation_status;
  }

  auto *engine = EngineFromHandle(handle);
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

EngineStatus engine_poll_media_export(void *handle,
                                      EngineMediaExportProgress *out_progress) {
  if (!handle) {
    SetLastError("engine_poll_media_export: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  const EngineStatus validation_status =
      AnimationAPP::validate_media_export_progress_output(
          out_progress, "engine_poll_media_export", LastErrorSink());
  if (validation_status != ENGINE_STATUS_OK) {
    return validation_status;
  }

  auto *engine = EngineFromHandle(handle);
  if (!engine) {
    SetLastError("engine_poll_media_export: invalid renderer handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (!engine->pollMediaExport(out_progress)) {
    SetLastError(
        "engine_poll_media_export: renderer failed to read export progress");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_post_movement(void *handle,
                                  const EnginePointerEvent *event) {
  if (!handle) {
    SetLastError("engine_post_movement: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  const EngineStatus pointer_status = AnimationAPP::validate_pointer_event(
      event, "engine_post_movement", LastErrorSink());
  if (pointer_status != ENGINE_STATUS_OK) {
    return pointer_status;
  }

  auto *engine = EngineFromHandle(handle);
  if (!engine) {
    SetLastError("engine_post_movement: invalid renderer handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }

  if (!engine->handlePointer(*event)) {
    SetLastError("engine_post_movement: failed to route pointer event to "
                 "active raster layer");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_decode_input_batch_v2(const uint8_t *payload,
                                          size_t payload_size,
                                          EngineInputBatchViewV2 *out_view) {
  const EngineStatus status = AnimationAPP::decode_input_batch_v2(
      payload, payload_size, out_view, "engine_decode_input_batch_v2",
      LastErrorSink());
  if (status == ENGINE_STATUS_OK) {
    ClearLastError();
  }
  return status;
}

EngineStatus
engine_create_project(void *handle,
                      const EngineCompositionSettingsParams *params) {
  if (!handle) {
    SetLastError("engine_create_project: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }

  auto *engine = EngineFromHandle(handle);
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
          params, &settings, "engine_create_project", LastErrorSink(), false);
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

EngineStatus
engine_get_project_snapshot(void *handle, EngineProjectSnapshot *out_snapshot,
                            EngineCompositionSummary *out_compositions,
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
    SetLastError(
        "engine_get_project_snapshot: unsupported snapshot struct_size");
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

  auto *engine = EngineFromHandle(handle);
  EngineProjectSnapshot count_snapshot = engine_project_snapshot_defaults_v1();
  if (!engine->getProjectSnapshot(&count_snapshot, nullptr, 0u)) {
    SetLastError("engine_get_project_snapshot: renderer failed to query "
                 "project snapshot");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  if (out_compositions &&
      composition_capacity < count_snapshot.composition_count) {
    *out_snapshot = count_snapshot;
    SetLastError("engine_get_project_snapshot: composition buffer too small");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  if (!engine->getProjectSnapshot(out_snapshot, out_compositions,
                                  composition_capacity)) {
    SetLastError("engine_get_project_snapshot: renderer failed to write "
                 "project snapshot");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_save_project(void *handle, const char *path) {
  if (!handle) {
    SetLastError("engine_save_project: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (!path || !*path) {
    SetLastError("engine_save_project: empty path");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }

  auto *engine = EngineFromHandle(handle);
  if (!engine) {
    SetLastError("engine_save_project: invalid renderer handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (!engine->saveProjectToFile(path)) {
    SetLastError(
        std::string("engine_save_project: failed to save project to '") + path +
        "'");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_load_project(void *handle, const char *path) {
  if (!handle) {
    SetLastError("engine_load_project: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (!path || !*path) {
    SetLastError("engine_load_project: empty path");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }

  auto *engine = EngineFromHandle(handle);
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
    SetLastError(
        std::string("engine_load_project: failed to load project from '") +
        path + "'");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus
engine_create_composition(void *handle,
                          const EngineCompositionSettingsParams *params,
                          uint32_t *out_composition_id) {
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
          params, &native_params, "engine_create_composition", LastErrorSink(),
          false);
  if (validation_status != ENGINE_STATUS_OK) {
    return validation_status;
  }

  auto *engine = EngineFromHandle(handle);
  {
    const EngineStatus export_status =
        RejectIfMediaExportActive(engine, "engine_create_composition");
    if (export_status != ENGINE_STATUS_OK) {
      return export_status;
    }
  }
  if (!engine->createComposition(native_params, out_composition_id)) {
    SetLastError(
        "engine_create_composition: renderer failed to create composition");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_update_composition_settings(
    void *handle, const EngineCompositionSettingsParams *params) {
  if (!handle) {
    SetLastError("engine_update_composition_settings: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }

  AnimationAPP::CompositionCreateParams native_params;
  const EngineStatus validation_status =
      AnimationAPP::validate_composition_settings_params(
          params, &native_params, "engine_update_composition_settings",
          LastErrorSink());
  if (validation_status != ENGINE_STATUS_OK) {
    return validation_status;
  }

  auto *engine = EngineFromHandle(handle);
  {
    const EngineStatus export_status =
        RejectIfMediaExportActive(engine, "engine_update_composition_settings");
    if (export_status != ENGINE_STATUS_OK) {
      return export_status;
    }
  }
  if (!engine->updateCompositionSettings(params->composition_id,
                                         native_params)) {
    SetLastError("engine_update_composition_settings: renderer failed to "
                 "update composition settings");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_rename_composition(void *handle, uint32_t composition_id,
                                       const char *name) {
  if (!handle) {
    SetLastError("engine_rename_composition: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (composition_id == 0u) {
    SetLastError("engine_rename_composition: invalid composition id");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  if (!AnimationAPP::has_non_whitespace_text(name)) {
    SetLastError(
        "engine_rename_composition: name must contain non-whitespace text");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  auto *engine = EngineFromHandle(handle);
  {
    const EngineStatus export_status =
        RejectIfMediaExportActive(engine, "engine_rename_composition");
    if (export_status != ENGINE_STATUS_OK) {
      return export_status;
    }
  }
  if (!engine->renameComposition(composition_id, name)) {
    SetLastError(
        "engine_rename_composition: renderer failed to rename composition");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_delete_composition(void *handle, uint32_t composition_id) {
  if (!handle) {
    SetLastError("engine_delete_composition: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (composition_id == 0u) {
    SetLastError("engine_delete_composition: invalid composition id");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  auto *engine = EngineFromHandle(handle);
  {
    const EngineStatus export_status =
        RejectIfMediaExportActive(engine, "engine_delete_composition");
    if (export_status != ENGINE_STATUS_OK) {
      return export_status;
    }
  }
  if (!engine->deleteComposition(composition_id)) {
    SetLastError(
        "engine_delete_composition: renderer failed to delete composition");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_set_default_composition(void *handle,
                                            uint32_t composition_id) {
  if (!handle) {
    SetLastError("engine_set_default_composition: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (composition_id == 0u) {
    SetLastError("engine_set_default_composition: invalid composition id");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  auto *engine = EngineFromHandle(handle);
  {
    const EngineStatus export_status =
        RejectIfMediaExportActive(engine, "engine_set_default_composition");
    if (export_status != ENGINE_STATUS_OK) {
      return export_status;
    }
  }
  if (!engine->setDefaultComposition(composition_id)) {
    SetLastError("engine_set_default_composition: renderer failed to set "
                 "default composition");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_create_raster_layer(void *handle,
                                        const EngineLayerCreateParams *params,
                                        uint32_t *out_layer_id) {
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
          params, "engine_create_raster_layer", LastErrorSink());
  if (validation_status != ENGINE_STATUS_OK) {
    return validation_status;
  }
  if (params->source_composition_id != 0u) {
    SetLastError(
        "engine_create_raster_layer: source_composition_id must be zero");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }

  auto *engine = EngineFromHandle(handle);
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
          params->label_slot, out_layer_id)) {
    SetLastError(
        "engine_create_raster_layer: renderer failed to create raster layer");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus
engine_create_composition_layer(void *handle,
                                const EngineLayerCreateParams *params,
                                uint32_t *out_layer_id) {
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
          params, "engine_create_composition_layer", LastErrorSink());
  if (validation_status != ENGINE_STATUS_OK) {
    return validation_status;
  }
  if (params->source_composition_id == 0u) {
    SetLastError(
        "engine_create_composition_layer: source_composition_id must be > 0");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }

  auto *engine = EngineFromHandle(handle);
  {
    const EngineStatus export_status =
        RejectIfMediaExportActive(engine, "engine_create_composition_layer");
    if (export_status != ENGINE_STATUS_OK) {
      return export_status;
    }
  }
  if (!engine->createCompositionLayer(params->composition_id,
                                      params->source_composition_id,
                                      params->label_slot, out_layer_id)) {
    SetLastError("engine_create_composition_layer: renderer failed to create "
                 "composition layer");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_create_adjustment_layer(void *handle,
                                            const EngineLayerCreateParams *params,
                                            uint32_t *out_layer_id) {
  if (!handle) {
    SetLastError("engine_create_adjustment_layer: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (!out_layer_id) {
    SetLastError("engine_create_adjustment_layer: null output layer id");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  *out_layer_id = 0u;

  const EngineStatus validation_status =
      AnimationAPP::validate_layer_create_params(
          params, "engine_create_adjustment_layer", LastErrorSink());
  if (validation_status != ENGINE_STATUS_OK) {
    return validation_status;
  }
  if (params->source_composition_id != 0u) {
    SetLastError(
        "engine_create_adjustment_layer: source_composition_id must be zero");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }

  auto *engine = EngineFromHandle(handle);
  {
    const EngineStatus export_status =
        RejectIfMediaExportActive(engine, "engine_create_adjustment_layer");
    if (export_status != ENGINE_STATUS_OK) {
      return export_status;
    }
  }
  if (!engine->createAdjustmentLayer(params->composition_id,
                                     params->label_slot, out_layer_id)) {
    SetLastError("engine_create_adjustment_layer: renderer failed to create "
                 "adjustment layer");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus
engine_create_solid_layer(void *handle,
                          const EngineSolidLayerCreateParams *params,
                          uint32_t *out_layer_id) {
  if (!handle) {
    SetLastError("engine_create_solid_layer: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (!out_layer_id) {
    SetLastError("engine_create_solid_layer: null output layer id");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  *out_layer_id = 0u;
  if (!params) {
    SetLastError("engine_create_solid_layer: null params");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  if (params->struct_size < sizeof(EngineSolidLayerCreateParams) ||
      params->version != ENGINE_SOLID_LAYER_CREATE_PARAMS_VERSION_1) {
    SetLastError(
        "engine_create_solid_layer: unsupported params size/version");
    return ENGINE_STATUS_UNSUPPORTED;
  }
  for (int i = 0; i < 4; ++i) {
    const float c = params->solid_rgba[i];
    if (!std::isfinite(c) || c < 0.0f || c > 1.0f) {
      SetLastError(
          "engine_create_solid_layer: solid_rgba components must be finite "
          "and in [0, 1]");
      return ENGINE_STATUS_INVALID_ARGUMENT;
    }
  }
  if (params->label_slot > 16u) {
    SetLastError("engine_create_solid_layer: label_slot out of range");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }

  auto *engine = EngineFromHandle(handle);
  {
    const EngineStatus export_status =
        RejectIfMediaExportActive(engine, "engine_create_solid_layer");
    if (export_status != ENGINE_STATUS_OK) {
      return export_status;
    }
  }
  std::array<float, 4> rgba = {params->solid_rgba[0], params->solid_rgba[1],
                               params->solid_rgba[2], params->solid_rgba[3]};
  std::string name = params->name ? std::string(params->name) : std::string();
  if (!engine->createSolidLayer(params->composition_id, rgba,
                                params->label_slot, name, out_layer_id)) {
    SetLastError("engine_create_solid_layer: renderer failed to create solid "
                 "layer");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_import_media_file(void *handle,
                                      const EngineMediaImportFileParams *params,
                                      EngineImportedMediaBatch *out_batch) {
  if (!handle) {
    SetLastError("engine_import_media_file: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (!out_batch) {
    SetLastError("engine_import_media_file: null output batch");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  AnimationAPP::release_imported_media_batch(out_batch);

  const EngineStatus validation_status =
      AnimationAPP::validate_media_import_file_params(
          params, "engine_import_media_file", LastErrorSink());
  if (validation_status != ENGINE_STATUS_OK) {
    return validation_status;
  }

  auto *engine = EngineFromHandle(handle);
  {
    const EngineStatus export_status =
        RejectIfMediaExportActive(engine, "engine_import_media_file");
    if (export_status != ENGINE_STATUS_OK) {
      return export_status;
    }
  }
  std::vector<AnimationAPP::ImportedMediaSource> sources;
  if (!engine->importMediaFile(params->composition_id, params->path,
                               &sources)) {
    SetLastError("engine_import_media_file: media probe failed");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  if (!AnimationAPP::copy_imported_media_sources(sources, out_batch)) {
    SetLastError("engine_import_media_file: failed to allocate output batch");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_import_media_files(
    void *handle, const EngineMediaImportFilesParams *params,
    EngineImportedMediaBatch *out_batch) {
  if (!handle) {
    SetLastError("engine_import_media_files: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (!out_batch) {
    SetLastError("engine_import_media_files: null output batch");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  AnimationAPP::release_imported_media_batch(out_batch);

  const EngineStatus validation_status =
      AnimationAPP::validate_media_import_files_params(
          params, "engine_import_media_files", LastErrorSink());
  if (validation_status != ENGINE_STATUS_OK) {
    return validation_status;
  }

  auto *engine = EngineFromHandle(handle);
  {
    const EngineStatus export_status =
        RejectIfMediaExportActive(engine, "engine_import_media_files");
    if (export_status != ENGINE_STATUS_OK) {
      return export_status;
    }
  }
  std::vector<std::string> paths;
  paths.reserve(params->path_count);
  for (uint32_t i = 0u; i < params->path_count; ++i) {
    paths.emplace_back(params->paths[i]);
  }
  std::vector<AnimationAPP::ImportedMediaSource> sources;
  if (!engine->importMediaFiles(params->composition_id, paths, &sources)) {
    SetLastError(
        "engine_import_media_files: no importable media found in selection");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  if (!AnimationAPP::copy_imported_media_sources(sources, out_batch)) {
    SetLastError(
        "engine_import_media_files: failed to allocate output batch");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus
engine_import_media_folder(void *handle,
                           const EngineMediaImportFolderParams *params,
                           EngineImportedMediaBatch *out_batch) {
  if (!handle) {
    SetLastError("engine_import_media_folder: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (!out_batch) {
    SetLastError("engine_import_media_folder: null output batch");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  AnimationAPP::release_imported_media_batch(out_batch);

  const EngineStatus validation_status =
      AnimationAPP::validate_media_import_folder_params(
          params, "engine_import_media_folder", LastErrorSink());
  if (validation_status != ENGINE_STATUS_OK) {
    return validation_status;
  }

  auto *engine = EngineFromHandle(handle);
  {
    const EngineStatus export_status =
        RejectIfMediaExportActive(engine, "engine_import_media_folder");
    if (export_status != ENGINE_STATUS_OK) {
      return export_status;
    }
  }
  std::vector<AnimationAPP::ImportedMediaSource> sources;
  if (!engine->importMediaFolder(params->composition_id, params->folder_path,
                                 &sources)) {
    SetLastError("engine_import_media_folder: no importable sequences found");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  if (!AnimationAPP::copy_imported_media_sources(sources, out_batch)) {
    SetLastError("engine_import_media_folder: failed to allocate output batch");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus
engine_remove_imported_media(void *handle,
                             const EngineImportedMediaRemoveParams *params) {
  if (!handle) {
    SetLastError("engine_remove_imported_media: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (!params) {
    SetLastError("engine_remove_imported_media: null params");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  if (params->struct_size < sizeof(EngineImportedMediaRemoveParams)) {
    SetLastError("engine_remove_imported_media: invalid params size");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  if (params->version != ENGINE_MEDIA_IMPORT_FILE_PARAMS_VERSION_1) {
    SetLastError("engine_remove_imported_media: unsupported params version");
    return ENGINE_STATUS_UNSUPPORTED;
  }
  if (!AnimationAPP::has_non_whitespace_text(params->primary_uri)) {
    SetLastError("engine_remove_imported_media: primary_uri must contain text");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  if (params->source_type >
      static_cast<std::uint32_t>(ENGINE_MEDIA_SOURCE_TYPE_AUDIO)) {
    SetLastError("engine_remove_imported_media: invalid source_type");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }

  AnimationAPP::MediaLayerContent content;
  content.source_type =
      static_cast<AnimationAPP::MediaSourceType>(params->source_type);
  content.primary_uri = params->primary_uri ? params->primary_uri : "";
  content.sequence_pattern =
      params->sequence_pattern ? params->sequence_pattern : "";

  auto *engine = EngineFromHandle(handle);
  {
    const EngineStatus export_status =
        RejectIfMediaExportActive(engine, "engine_remove_imported_media");
    if (export_status != ENGINE_STATUS_OK) {
      return export_status;
    }
  }
  if (!engine->removeImportedMedia(content, params->match_source_type != 0u)) {
    SetLastError("engine_remove_imported_media: renderer failed to remove "
                 "imported media");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_import_still_as_paint_layer(
    void *handle, const EnginePaintLayerImportFileParams *params,
    uint32_t *out_layer_id) {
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
          params, "engine_import_still_as_paint_layer", LastErrorSink());
  if (validation_status != ENGINE_STATUS_OK) {
    return validation_status;
  }

  auto *engine = EngineFromHandle(handle);
  {
    const EngineStatus export_status =
        RejectIfMediaExportActive(engine, "engine_import_still_as_paint_layer");
    if (export_status != ENGINE_STATUS_OK) {
      return export_status;
    }
  }
  if (!engine->importStillAsPaintLayer(params->composition_id, params->path,
                                       params->start_frame, params->label_slot,
                                       out_layer_id)) {
    SetLastError(
        "engine_import_still_as_paint_layer: renderer failed to import still");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_import_sequence_folder_as_paint_layer(
    void *handle, const EnginePaintLayerImportFolderParams *params,
    uint32_t *out_layer_id) {
  if (!handle) {
    SetLastError(
        "engine_import_sequence_folder_as_paint_layer: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (!out_layer_id) {
    SetLastError(
        "engine_import_sequence_folder_as_paint_layer: null output layer id");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  *out_layer_id = 0u;

  const EngineStatus validation_status =
      AnimationAPP::validate_paint_layer_import_folder_params(
          params, "engine_import_sequence_folder_as_paint_layer",
          LastErrorSink());
  if (validation_status != ENGINE_STATUS_OK) {
    return validation_status;
  }

  auto *engine = EngineFromHandle(handle);
  {
    const EngineStatus export_status = RejectIfMediaExportActive(
        engine, "engine_import_sequence_folder_as_paint_layer");
    if (export_status != ENGINE_STATUS_OK) {
      return export_status;
    }
  }
  if (!engine->importSequenceFolderAsPaintLayer(
          params->composition_id, params->folder_path, params->start_frame,
          params->label_slot, out_layer_id)) {
    SetLastError("engine_import_sequence_folder_as_paint_layer: renderer "
                 "failed to import sequence");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus
engine_get_project_imported_media(void *handle,
                                  EngineImportedMediaBatch *out_batch) {
  if (!handle) {
    SetLastError("engine_get_project_imported_media: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (!out_batch) {
    SetLastError("engine_get_project_imported_media: null output batch");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  AnimationAPP::release_imported_media_batch(out_batch);

  auto *engine = EngineFromHandle(handle);
  std::vector<AnimationAPP::ImportedMediaSource> sources;
  if (!engine->getImportedMediaSources(&sources)) {
    SetLastError(
        "engine_get_project_imported_media: failed to read project media");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  if (!AnimationAPP::copy_imported_media_sources(sources, out_batch)) {
    SetLastError(
        "engine_get_project_imported_media: failed to allocate output batch");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

void engine_release_imported_media_batch(EngineImportedMediaBatch *batch) {
  AnimationAPP::release_imported_media_batch(batch);
}

EngineStatus
engine_get_project_missing_media(void *handle,
                                 EngineMissingMediaBatch *out_batch) {
  if (!handle) {
    SetLastError("engine_get_project_missing_media: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (!out_batch) {
    SetLastError("engine_get_project_missing_media: null output batch");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  AnimationAPP::release_missing_media_batch(out_batch);

  auto *engine = EngineFromHandle(handle);
  std::vector<AnimationAPP::MissingMediaLayerSummary> layers;
  if (!engine->getMissingMediaLayers(&layers)) {
    SetLastError(
        "engine_get_project_missing_media: failed to read missing media");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  if (!AnimationAPP::copy_missing_media_layers(layers, out_batch)) {
    SetLastError(
        "engine_get_project_missing_media: failed to allocate output batch");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

void engine_release_missing_media_batch(EngineMissingMediaBatch *batch) {
  AnimationAPP::release_missing_media_batch(batch);
}

EngineStatus
engine_create_media_layer(void *handle,
                          const EngineMediaLayerCreateParams *params,
                          uint32_t *out_layer_id) {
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
          params, "engine_create_media_layer", LastErrorSink());
  if (validation_status != ENGINE_STATUS_OK) {
    return validation_status;
  }
  if (params->source_type ==
      static_cast<std::uint32_t>(ENGINE_MEDIA_SOURCE_TYPE_AUDIO)) {
    SetLastError("engine_create_media_layer: audio sources require "
                 "engine_create_audio_layer");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }

  AnimationAPP::ImportedMediaSource source;
  source.display_name = AnimationAPP::has_non_whitespace_text(params->name)
                            ? std::string(params->name)
                            : std::string();
  source.default_layer_duration_frames = params->layer_duration_frames;
  AnimationAPP::MediaLayerContent &content = source.content;
  content.source_type =
      static_cast<AnimationAPP::MediaSourceType>(params->source_type);
  content.primary_uri = params->primary_uri ? params->primary_uri : "";
  content.sequence_pattern =
      params->sequence_pattern ? params->sequence_pattern : "";
  if (params->sequence_entry_count > 0u) {
    if (!params->sequence_entries) {
      SetLastError("engine_create_media_layer: sequence_entries missing");
      return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    content.sequence_entries.reserve(params->sequence_entry_count);
    for (std::uint32_t index = 0u; index < params->sequence_entry_count;
         ++index) {
      const char *entry = params->sequence_entries[index];
      if (!AnimationAPP::has_non_whitespace_text(entry)) {
        SetLastError(
            "engine_create_media_layer: sequence entry must contain text");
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

  auto *engine = EngineFromHandle(handle);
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
          params->composition_id, source, params->start_frame,
          params->layer_duration_frames, params->label_slot, explicit_name,
          out_layer_id)) {
    SetLastError(
        "engine_create_media_layer: renderer failed to create media layer");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus
engine_create_audio_layer(void *handle,
                          const EngineAudioLayerCreateParams *params,
                          uint32_t *out_layer_id) {
  if (!handle) {
    SetLastError("engine_create_audio_layer: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (!out_layer_id) {
    SetLastError("engine_create_audio_layer: null output layer id");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  *out_layer_id = 0u;

  const EngineStatus validation_status =
      AnimationAPP::validate_audio_layer_create_params(
          params, "engine_create_audio_layer", LastErrorSink());
  if (validation_status != ENGINE_STATUS_OK) {
    return validation_status;
  }

  AnimationAPP::AudioLayerContent content;
  content.imported_source_id = params->source_id;
  content.stream_index = params->stream_index;
  content.source_start_sample = params->source_start_sample;
  content.source_length_samples = params->source_length_samples;
  content.gain = params->gain;
  content.pan = params->pan;
  content.solo = params->solo != 0u;

  auto *engine = EngineFromHandle(handle);
  const std::string explicit_name =
      AnimationAPP::has_non_whitespace_text(params->name)
          ? std::string(params->name)
          : std::string();
  {
    const EngineStatus export_status =
        RejectIfMediaExportActive(engine, "engine_create_audio_layer");
    if (export_status != ENGINE_STATUS_OK) {
      return export_status;
    }
  }
  if (!engine->createAudioLayer(
          params->composition_id, content, params->muted == 0u,
          params->start_frame, params->layer_duration_frames,
          params->label_slot, explicit_name, out_layer_id)) {
    SetLastError(
        "engine_create_audio_layer: renderer failed to create audio layer");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus
engine_get_audio_layer_properties(void *handle, uint32_t composition_id,
                                  uint32_t layer_id,
                                  EngineAudioLayerProperties *out_properties) {
  if (!handle) {
    SetLastError("engine_get_audio_layer_properties: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (!out_properties) {
    SetLastError("engine_get_audio_layer_properties: null output properties");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  const std::uint32_t requested_struct_size = out_properties->struct_size;
  *out_properties = engine_audio_layer_properties_defaults_v1();
  if (requested_struct_size != sizeof(EngineAudioLayerProperties) &&
      requested_struct_size != 0u) {
    SetLastError("engine_get_audio_layer_properties: unsupported struct size");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  if (composition_id == 0u || layer_id == 0u) {
    SetLastError("engine_get_audio_layer_properties: ids must be set");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }

  auto *engine = EngineFromHandle(handle);
  AnimationAPP::AudioLayerContent content;
  bool audio_enabled = true;
  if (!engine->getAudioLayerProperties(composition_id, layer_id, &content,
                                       &audio_enabled)) {
    SetLastError("engine_get_audio_layer_properties: renderer rejected audio "
                 "layer query");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }

  EngineAudioLayerProperties properties =
      engine_audio_layer_properties_defaults_v1();
  properties.composition_id = composition_id;
  properties.layer_id = layer_id;
  properties.source_id = content.imported_source_id;
  properties.stream_index = content.stream_index;
  properties.muted = audio_enabled ? 0u : 1u;
  properties.solo = content.solo ? 1u : 0u;
  properties.source_start_sample = content.source_start_sample;
  properties.source_length_samples = content.source_length_samples;
  properties.gain = content.gain;
  properties.pan = content.pan;
  *out_properties = properties;
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_set_audio_layer_properties(
    void *handle, const EngineAudioLayerProperties *properties) {
  if (!handle) {
    SetLastError("engine_set_audio_layer_properties: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (!properties) {
    SetLastError("engine_set_audio_layer_properties: null properties");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  if (properties->struct_size != sizeof(EngineAudioLayerProperties)) {
    SetLastError("engine_set_audio_layer_properties: unsupported struct size");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  if (properties->composition_id == 0u || properties->layer_id == 0u) {
    SetLastError("engine_set_audio_layer_properties: ids must be set");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  if (!std::isfinite(properties->gain) || !std::isfinite(properties->pan)) {
    SetLastError(
        "engine_set_audio_layer_properties: gain and pan must be finite");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }

  auto *engine = EngineFromHandle(handle);
  {
    const EngineStatus export_status =
        RejectIfMediaExportActive(engine, "engine_set_audio_layer_properties");
    if (export_status != ENGINE_STATUS_OK) {
      return export_status;
    }
  }
  if (!engine->setAudioLayerProperties(
          properties->composition_id, properties->layer_id, properties->gain,
          properties->pan, properties->muted == 0u, properties->solo != 0u)) {
    SetLastError("engine_set_audio_layer_properties: renderer rejected audio "
                 "layer properties");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus
engine_get_transform_override(void *handle, uint32_t composition_id,
                              uint32_t layer_id, uint32_t target_kind,
                              uint64_t source_instance_id,
                              EngineTransformOverride *out_transform) {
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
      target_kind >
          static_cast<uint32_t>(ENGINE_TRANSFORM_TARGET_SOURCE_INSTANCE) ||
      (target_kind ==
           static_cast<uint32_t>(ENGINE_TRANSFORM_TARGET_SOURCE_INSTANCE) &&
       source_instance_id == 0u)) {
    SetLastError("engine_get_transform_override: ids must be set");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }

  auto *engine = EngineFromHandle(handle);
  AnimationAPP::LayerTransform native_transform;
  if (!engine->getTransform(
          composition_id, layer_id,
          static_cast<AnimationAPP::TransformTargetKind>(target_kind),
          source_instance_id, &native_transform)) {
    SetLastError(
        "engine_get_transform_override: renderer failed to read transform");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  AnimationAPP::write_engine_transform_override(
      composition_id, layer_id, target_kind, source_instance_id,
      native_transform, out_transform);
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus
engine_set_transform_override(void *handle,
                              const EngineTransformOverride *transform) {
  if (!handle) {
    SetLastError("engine_set_transform_override: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  const EngineStatus validation_status =
      AnimationAPP::validate_transform_override(
          transform, "engine_set_transform_override", LastErrorSink());
  if (validation_status != ENGINE_STATUS_OK) {
    return validation_status;
  }

  auto *engine = EngineFromHandle(handle);
  {
    const EngineStatus export_status =
        RejectIfMediaExportActive(engine, "engine_set_transform_override");
    if (export_status != ENGINE_STATUS_OK) {
      return export_status;
    }
  }
  const AnimationAPP::LayerTransform native_transform =
      AnimationAPP::layer_transform_from_engine_override(*transform);
  if (!engine->setTransform(transform->composition_id, transform->layer_id,
                            static_cast<AnimationAPP::TransformTargetKind>(
                                transform->target_kind),
                            transform->source_instance_id, native_transform)) {
    SetLastError(
        "engine_set_transform_override: renderer failed to update transform");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_reset_transform_override(void *handle,
                                             uint32_t composition_id,
                                             uint32_t layer_id,
                                             uint32_t target_kind,
                                             uint64_t source_instance_id) {
  if (!handle) {
    SetLastError("engine_reset_transform_override: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (composition_id == 0u || layer_id == 0u ||
      target_kind >
          static_cast<uint32_t>(ENGINE_TRANSFORM_TARGET_SOURCE_INSTANCE) ||
      (target_kind ==
           static_cast<uint32_t>(ENGINE_TRANSFORM_TARGET_SOURCE_INSTANCE) &&
       source_instance_id == 0u)) {
    SetLastError("engine_reset_transform_override: ids must be set");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }

  auto *engine = EngineFromHandle(handle);
  {
    const EngineStatus export_status =
        RejectIfMediaExportActive(engine, "engine_reset_transform_override");
    if (export_status != ENGINE_STATUS_OK) {
      return export_status;
    }
  }
  if (!engine->resetTransform(
          composition_id, layer_id,
          static_cast<AnimationAPP::TransformTargetKind>(target_kind),
          source_instance_id)) {
    SetLastError(
        "engine_reset_transform_override: renderer failed to reset transform");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_pick_viewport_transform_target(
    void *handle, float x, float y,
    EngineViewportTransformPickResult *out_result) {
  if (!handle) {
    SetLastError("engine_pick_viewport_transform_target: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (!out_result) {
    SetLastError("engine_pick_viewport_transform_target: null output result");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  *out_result = engine_viewport_transform_pick_result_defaults_v1();
  if (!std::isfinite(x) || !std::isfinite(y)) {
    SetLastError(
        "engine_pick_viewport_transform_target: coordinates must be finite");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }

  auto *engine = EngineFromHandle(handle);
  if (!engine->pickViewportTransformTarget(x, y, out_result)) {
    SetLastError("engine_pick_viewport_transform_target: renderer failed to "
                 "pick target");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_precompose_layers(void *handle, uint32_t composition_id,
                                      const uint32_t *layer_ids,
                                      uint32_t layer_count, const char *name,
                                      uint32_t label_slot,
                                      uint32_t *out_composition_id,
                                      uint32_t *out_layer_id) {
  if (!handle) {
    SetLastError("engine_precompose_layers: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (composition_id == 0u || !layer_ids || layer_count < 2u) {
    SetLastError("engine_precompose_layers: invalid composition or layer ids");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  if (!AnimationAPP::has_non_whitespace_text(name)) {
    SetLastError(
        "engine_precompose_layers: name must contain non-whitespace text");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  if (label_slot > 16u) {
    SetLastError(
        "engine_precompose_layers: label_slot must be between 0 and 16");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  const std::string composition_name(name);
  if (!out_composition_id || !out_layer_id) {
    SetLastError("engine_precompose_layers: null output id");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  *out_composition_id = 0u;
  *out_layer_id = 0u;

  auto *engine = EngineFromHandle(handle);
  {
    const EngineStatus export_status =
        RejectIfMediaExportActive(engine, "engine_precompose_layers");
    if (export_status != ENGINE_STATUS_OK) {
      return export_status;
    }
  }
  if (!engine->precomposeLayers(composition_id, layer_ids, layer_count,
                                composition_name, label_slot,
                                out_composition_id, out_layer_id)) {
    SetLastError(
        "engine_precompose_layers: renderer failed to precompose layers");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_set_active_composition(void *handle,
                                           uint32_t composition_id) {
  if (!handle) {
    SetLastError("engine_set_active_composition: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (composition_id == 0u) {
    SetLastError("engine_set_active_composition: invalid composition id");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  auto *engine = EngineFromHandle(handle);
  {
    const EngineStatus export_status =
        RejectIfMediaExportActive(engine, "engine_set_active_composition");
    if (export_status != ENGINE_STATUS_OK) {
      return export_status;
    }
  }
  if (!engine->setActiveComposition(composition_id)) {
    SetLastError("engine_set_active_composition: renderer failed to set active "
                 "composition");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_set_active_layer(void *handle, uint32_t composition_id,
                                     uint32_t layer_id) {
  if (!handle) {
    SetLastError("engine_set_active_layer: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (composition_id == 0u) {
    SetLastError("engine_set_active_layer: invalid composition id");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  auto *engine = EngineFromHandle(handle);
  {
    const EngineStatus export_status =
        RejectIfMediaExportActive(engine, "engine_set_active_layer");
    if (export_status != ENGINE_STATUS_OK) {
      return export_status;
    }
  }
  if (!engine->setActiveLayer(composition_id, layer_id)) {
    SetLastError(
        "engine_set_active_layer: renderer failed to set active layer");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_set_active_frame(void *handle, uint32_t composition_id,
                                     int64_t frame_index) {
  if (!handle) {
    SetLastError("engine_set_active_frame: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (composition_id == 0u || frame_index < 0) {
    SetLastError(
        "engine_set_active_frame: invalid composition id or frame index");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  auto *engine = EngineFromHandle(handle);
  {
    const EngineStatus export_status =
        RejectIfMediaExportActive(engine, "engine_set_active_frame");
    if (export_status != ENGINE_STATUS_OK) {
      return export_status;
    }
  }
  const bool ok = engine->setActiveFrame(composition_id,
                                         AnimationAPP::FrameTime{frame_index});
  if (AnimationAPP::playback_trace_enabled()) {
    ENGINE_LOG("[playback.trace] engine_set_active_frame ok=%d "
               "composition_id=%u frame_index=%lld",
               ok ? 1 : 0, static_cast<unsigned>(composition_id),
               static_cast<long long>(frame_index));
  }
  if (!ok) {
    SetLastError(
        "engine_set_active_frame: renderer failed to set active frame");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_get_composition_layers(void *handle,
                                           uint32_t composition_id,
                                           EngineCompositionLayerList *out_list,
                                           EngineLayerSummary *out_layers,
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

  auto *engine = EngineFromHandle(handle);
  EngineCompositionLayerList count_list =
      engine_composition_layer_list_defaults_v1();
  if (!engine->getCompositionLayers(composition_id, &count_list, nullptr, 0u)) {
    SetLastError(
        "engine_get_composition_layers: renderer failed to query layers");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  if (out_layers && layer_capacity < count_list.layer_count) {
    *out_list = count_list;
    SetLastError("engine_get_composition_layers: layer buffer too small");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  if (!engine->getCompositionLayers(composition_id, out_list, out_layers,
                                    layer_capacity)) {
    SetLastError(
        "engine_get_composition_layers: renderer failed to write layers");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_get_layer_mask_slots(void *handle, uint32_t composition_id,
                                         uint32_t layer_id,
                                         EngineLayerMaskList *out_list,
                                         EngineLayerMaskSlotSummary *out_slots,
                                         uint32_t slot_capacity) {
  if (!handle) {
    SetLastError("engine_get_layer_mask_slots: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (composition_id == 0u || layer_id == 0u) {
    SetLastError(
        "engine_get_layer_mask_slots: invalid composition or layer id");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  if (!out_list) {
    SetLastError("engine_get_layer_mask_slots: null output list");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  if (out_list->struct_size < sizeof(EngineLayerMaskList)) {
    SetLastError("engine_get_layer_mask_slots: unsupported list struct_size");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  if (out_list->version != ENGINE_LAYER_MASK_LIST_VERSION_1) {
    SetLastError("engine_get_layer_mask_slots: unsupported list version");
    return ENGINE_STATUS_UNSUPPORTED;
  }
  if (!out_slots && slot_capacity != 0u) {
    SetLastError("engine_get_layer_mask_slots: null output slots");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  if (out_slots &&
      out_slots->struct_size < sizeof(EngineLayerMaskSlotSummary)) {
    SetLastError("engine_get_layer_mask_slots: unsupported slot struct_size");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  if (out_slots && out_slots->version != ENGINE_LAYER_MASK_SLOT_VERSION_2) {
    SetLastError("engine_get_layer_mask_slots: unsupported slot version");
    return ENGINE_STATUS_UNSUPPORTED;
  }

  auto *engine = EngineFromHandle(handle);
  if (!engine->getLayerMaskSlots(composition_id, layer_id, out_list, out_slots,
                                 slot_capacity)) {
    SetLastError("engine_get_layer_mask_slots: renderer failed to read slots");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_assign_layer_mask(void *handle, uint32_t composition_id,
                                      uint32_t target_layer_id,
                                      uint32_t source_layer_id,
                                      uint64_t preferred_slot_id) {
  if (!handle) {
    SetLastError("engine_assign_layer_mask: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (composition_id == 0u || target_layer_id == 0u || source_layer_id == 0u) {
    SetLastError("engine_assign_layer_mask: invalid composition or layer id");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  auto *engine = EngineFromHandle(handle);
  {
    const EngineStatus export_status =
        RejectIfMediaExportActive(engine, "engine_assign_layer_mask");
    if (export_status != ENGINE_STATUS_OK) {
      return export_status;
    }
  }
  if (!engine->assignLayerMask(composition_id, target_layer_id, source_layer_id,
                               preferred_slot_id)) {
    SetLastError("engine_assign_layer_mask: renderer failed to assign mask");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_remove_layer_mask(void *handle, uint32_t composition_id,
                                      uint32_t target_layer_id,
                                      uint64_t slot_id) {
  if (!handle) {
    SetLastError("engine_remove_layer_mask: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (composition_id == 0u || target_layer_id == 0u || slot_id == 0u) {
    SetLastError("engine_remove_layer_mask: invalid composition or layer id");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  auto *engine = EngineFromHandle(handle);
  {
    const EngineStatus export_status =
        RejectIfMediaExportActive(engine, "engine_remove_layer_mask");
    if (export_status != ENGINE_STATUS_OK) {
      return export_status;
    }
  }
  if (!engine->removeLayerMask(composition_id, target_layer_id, slot_id)) {
    SetLastError("engine_remove_layer_mask: renderer failed to remove mask");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_set_layer_mask_enabled(void *handle,
                                           uint32_t composition_id,
                                           uint32_t target_layer_id,
                                           uint64_t slot_id, uint32_t enabled) {
  if (!handle) {
    SetLastError("engine_set_layer_mask_enabled: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (composition_id == 0u || target_layer_id == 0u || slot_id == 0u ||
      enabled > 1u) {
    SetLastError("engine_set_layer_mask_enabled: invalid arguments");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  auto *engine = EngineFromHandle(handle);
  {
    const EngineStatus export_status =
        RejectIfMediaExportActive(engine, "engine_set_layer_mask_enabled");
    if (export_status != ENGINE_STATUS_OK) {
      return export_status;
    }
  }
  if (!engine->setLayerMaskEnabled(composition_id, target_layer_id, slot_id,
                                   enabled != 0u)) {
    SetLastError(
        "engine_set_layer_mask_enabled: renderer failed to update mask");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_set_layer_mask_inverted(void *handle,
                                            uint32_t composition_id,
                                            uint32_t target_layer_id,
                                            uint64_t slot_id,
                                            uint32_t inverted) {
  if (!handle) {
    SetLastError("engine_set_layer_mask_inverted: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (composition_id == 0u || target_layer_id == 0u || slot_id == 0u ||
      inverted > 1u) {
    SetLastError("engine_set_layer_mask_inverted: invalid arguments");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  auto *engine = EngineFromHandle(handle);
  {
    const EngineStatus export_status =
        RejectIfMediaExportActive(engine, "engine_set_layer_mask_inverted");
    if (export_status != ENGINE_STATUS_OK) {
      return export_status;
    }
  }
  if (!engine->setLayerMaskInverted(composition_id, target_layer_id, slot_id,
                                    inverted != 0u)) {
    SetLastError(
        "engine_set_layer_mask_inverted: renderer failed to update mask");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_set_layer_mask_mode(void *handle, uint32_t composition_id,
                                        uint32_t target_layer_id,
                                        uint64_t slot_id, uint32_t mode) {
  if (!handle) {
    SetLastError("engine_set_layer_mask_mode: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  AnimationAPP::LayerMaskMode decoded_mode = AnimationAPP::LayerMaskMode::Add;
  if (composition_id == 0u || target_layer_id == 0u || slot_id == 0u ||
      !DecodeLayerMaskMode(mode, &decoded_mode)) {
    SetLastError("engine_set_layer_mask_mode: invalid arguments");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  auto *engine = EngineFromHandle(handle);
  {
    const EngineStatus export_status =
        RejectIfMediaExportActive(engine, "engine_set_layer_mask_mode");
    if (export_status != ENGINE_STATUS_OK) {
      return export_status;
    }
  }
  if (!engine->setLayerMaskMode(composition_id, target_layer_id, slot_id,
                                decoded_mode)) {
    SetLastError("engine_set_layer_mask_mode: renderer failed to update mask");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_set_layer_mask_opacity(void *handle,
                                           uint32_t composition_id,
                                           uint32_t target_layer_id,
                                           uint64_t slot_id, float opacity) {
  if (!handle) {
    SetLastError("engine_set_layer_mask_opacity: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (composition_id == 0u || target_layer_id == 0u || slot_id == 0u ||
      !std::isfinite(opacity)) {
    SetLastError("engine_set_layer_mask_opacity: invalid arguments");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  auto *engine = EngineFromHandle(handle);
  {
    const EngineStatus export_status =
        RejectIfMediaExportActive(engine, "engine_set_layer_mask_opacity");
    if (export_status != ENGINE_STATUS_OK) {
      return export_status;
    }
  }
  if (!engine->setLayerMaskOpacity(composition_id, target_layer_id, slot_id,
                                   opacity)) {
    SetLastError(
        "engine_set_layer_mask_opacity: renderer failed to update mask");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_set_layer_mask_feather(void *handle,
                                           uint32_t composition_id,
                                           uint32_t target_layer_id,
                                           uint64_t slot_id,
                                           float feather_radius) {
  if (!handle) {
    SetLastError("engine_set_layer_mask_feather: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (composition_id == 0u || target_layer_id == 0u || slot_id == 0u ||
      !std::isfinite(feather_radius)) {
    SetLastError("engine_set_layer_mask_feather: invalid arguments");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  auto *engine = EngineFromHandle(handle);
  {
    const EngineStatus export_status =
        RejectIfMediaExportActive(engine, "engine_set_layer_mask_feather");
    if (export_status != ENGINE_STATUS_OK) {
      return export_status;
    }
  }
  if (!engine->setLayerMaskFeather(composition_id, target_layer_id, slot_id,
                                   feather_radius)) {
    SetLastError(
        "engine_set_layer_mask_feather: renderer failed to update mask");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_reorder_layer_mask(void *handle, uint32_t composition_id,
                                       uint32_t target_layer_id,
                                       uint64_t slot_id,
                                       uint64_t before_slot_id) {
  if (!handle) {
    SetLastError("engine_reorder_layer_mask: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (composition_id == 0u || target_layer_id == 0u || slot_id == 0u) {
    SetLastError("engine_reorder_layer_mask: invalid arguments");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  auto *engine = EngineFromHandle(handle);
  {
    const EngineStatus export_status =
        RejectIfMediaExportActive(engine, "engine_reorder_layer_mask");
    if (export_status != ENGINE_STATUS_OK) {
      return export_status;
    }
  }
  if (!engine->reorderLayerMask(composition_id, target_layer_id, slot_id,
                                before_slot_id)) {
    SetLastError("engine_reorder_layer_mask: renderer failed to reorder mask");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_add_layer_effect(void *handle,
                                     const EngineAddLayerEffectParams *params,
                                     uint64_t *out_effect_instance_id) {
  if (!handle) {
    SetLastError("engine_add_layer_effect: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (!params || params->struct_size < sizeof(EngineAddLayerEffectParams) ||
      params->version != ENGINE_ADD_LAYER_EFFECT_PARAMS_VERSION_1 ||
      params->composition_id == 0u || params->layer_id == 0u ||
      !params->package_id || params->package_id[0] == '\0' ||
      !out_effect_instance_id) {
    SetLastError("engine_add_layer_effect: invalid arguments");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  *out_effect_instance_id = 0u;
  auto *engine = EngineFromHandle(handle);
  {
    const EngineStatus export_status =
        RejectIfMediaExportActive(engine, "engine_add_layer_effect");
    if (export_status != ENGINE_STATUS_OK) {
      return export_status;
    }
  }
  std::string error_text;
  if (!engine->addLayerEffect(
          params->composition_id, params->layer_id, params->package_id,
          params->version_override ? params->version_override : "",
          params->parameters_json ? params->parameters_json : "",
          params->enabled != 0u, out_effect_instance_id, &error_text)) {
    SetLastError(error_text.empty()
                     ? "engine_add_layer_effect: renderer failed to add effect"
                     : "engine_add_layer_effect: " + error_text);
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_update_layer_effect(
    void *handle, const EngineUpdateLayerEffectParams *params) {
  if (!handle) {
    SetLastError("engine_update_layer_effect: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (!params ||
      params->struct_size < sizeof(EngineUpdateLayerEffectParams) ||
      params->version != ENGINE_UPDATE_LAYER_EFFECT_PARAMS_VERSION_1 ||
      params->composition_id == 0u || params->layer_id == 0u ||
      params->effect_instance_id == 0u) {
    SetLastError("engine_update_layer_effect: invalid arguments");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  auto *engine = EngineFromHandle(handle);
  {
    const EngineStatus export_status =
        RejectIfMediaExportActive(engine, "engine_update_layer_effect");
    if (export_status != ENGINE_STATUS_OK) {
      return export_status;
    }
  }
  std::string error_text;
  if (!engine->updateLayerEffect(
          params->composition_id,
          params->layer_id,
          params->effect_instance_id,
          params->parameters_json ? params->parameters_json : "",
          &error_text)) {
    SetLastError(
        error_text.empty()
            ? "engine_update_layer_effect: renderer failed to update effect"
            : "engine_update_layer_effect: " + error_text);
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_remove_layer_effect(void *handle, uint32_t composition_id,
                                        uint32_t layer_id,
                                        uint64_t effect_instance_id) {
  if (!handle) {
    SetLastError("engine_remove_layer_effect: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (composition_id == 0u || layer_id == 0u || effect_instance_id == 0u) {
    SetLastError("engine_remove_layer_effect: invalid arguments");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  auto *engine = EngineFromHandle(handle);
  {
    const EngineStatus export_status =
        RejectIfMediaExportActive(engine, "engine_remove_layer_effect");
    if (export_status != ENGINE_STATUS_OK) {
      return export_status;
    }
  }
  if (!engine->removeLayerEffect(
          composition_id, layer_id, effect_instance_id)) {
    SetLastError(
        "engine_remove_layer_effect: renderer failed to remove effect");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_reorder_layer_effect(void *handle, uint32_t composition_id,
                                         uint32_t layer_id,
                                         uint64_t effect_instance_id,
                                         uint32_t to_effect_index) {
  if (!handle) {
    SetLastError("engine_reorder_layer_effect: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (composition_id == 0u || layer_id == 0u || effect_instance_id == 0u) {
    SetLastError("engine_reorder_layer_effect: invalid arguments");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  auto *engine = EngineFromHandle(handle);
  {
    const EngineStatus export_status =
        RejectIfMediaExportActive(engine, "engine_reorder_layer_effect");
    if (export_status != ENGINE_STATUS_OK) {
      return export_status;
    }
  }
  if (!engine->reorderLayerEffect(composition_id, layer_id, effect_instance_id,
                                  to_effect_index)) {
    SetLastError(
        "engine_reorder_layer_effect: renderer failed to reorder effect");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

EngineStatus engine_set_layer_effect_enabled(void *handle,
                                             uint32_t composition_id,
                                             uint32_t layer_id,
                                             uint64_t effect_instance_id,
                                             uint32_t enabled) {
  if (!handle) {
    SetLastError("engine_set_layer_effect_enabled: null engine handle");
    return ENGINE_STATUS_INVALID_HANDLE;
  }
  if (composition_id == 0u || layer_id == 0u || effect_instance_id == 0u) {
    SetLastError("engine_set_layer_effect_enabled: invalid arguments");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  auto *engine = EngineFromHandle(handle);
  {
    const EngineStatus export_status =
        RejectIfMediaExportActive(engine, "engine_set_layer_effect_enabled");
    if (export_status != ENGINE_STATUS_OK) {
      return export_status;
    }
  }
  if (!engine->setLayerEffectEnabled(
          composition_id, layer_id, effect_instance_id,
                                      enabled != 0u)) {
    SetLastError("engine_set_layer_effect_enabled: renderer failed to set "
                 "effect enabled state");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

size_t engine_get_layer_effect_stack(void *handle, uint32_t composition_id,
                                     uint32_t layer_id, char *out_json,
                                     size_t json_capacity) {
  if (!handle) {
    SetLastError("engine_get_layer_effect_stack: null engine handle");
    return 0u;
  }
  if (composition_id == 0u || layer_id == 0u) {
    SetLastError("engine_get_layer_effect_stack: invalid arguments");
    return 0u;
  }
  auto *engine = EngineFromHandle(handle);
  const size_t size = CopyOptionalJsonResult(
      engine->getLayerEffectStackJson(composition_id, layer_id), out_json,
      json_capacity);
  if (size == 0u) {
    SetLastError("engine_get_layer_effect_stack: renderer failed to read stack");
    return 0u;
  }
  ClearLastError();
  return size;
}

size_t engine_get_effect_package_list(void *handle, char *out_json,
                                      size_t json_capacity) {
  if (!handle) {
    SetLastError("engine_get_effect_package_list: null engine handle");
    return 0u;
  }
  auto *engine = EngineFromHandle(handle);
  const size_t size = CopyOptionalJsonResult(engine->effectPackageListJson(),
                                            out_json, json_capacity);
  if (size == 0u) {
    ClearLastError();
    return 0u;
  }
  ClearLastError();
  return size;
}

size_t engine_get_effect_diagnostics(void *handle, char *out_json,
                                     size_t json_capacity) {
  if (!handle) {
    SetLastError("engine_get_effect_diagnostics: null engine handle");
    return 0u;
  }
  auto *engine = EngineFromHandle(handle);
  const size_t size = CopyOptionalJsonResult(engine->effectDiagnosticsJson(),
                                            out_json, json_capacity);
  if (size == 0u) {
    ClearLastError();
    return 0u;
  }
  ClearLastError();
  return size;
}

EngineStatus engine_get_composition_timeline(
    void *handle, uint32_t composition_id,
    EngineCompositionTimeline *out_timeline,
    EngineRasterLayerTimeline *out_layers, uint32_t layer_capacity,
    EngineExposureSpanSummary *out_exposures, uint32_t exposure_capacity,
    EngineAnimatedPropertyGroup *out_property_groups,
    uint32_t property_group_capacity,
    EngineAnimatedPropertyChannel *out_property_channels,
    uint32_t property_channel_capacity,
    EngineAnimationKeyframeSummary *out_keyframes, uint32_t keyframe_capacity) {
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
    SetLastError(
        "engine_get_composition_timeline: unsupported timeline struct_size");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  if (out_timeline->version != ENGINE_COMPOSITION_TIMELINE_VERSION_1) {
    SetLastError(
        "engine_get_composition_timeline: unsupported timeline version");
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
    SetLastError(
        "engine_get_composition_timeline: property group buffer missing");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  if (!out_property_channels && property_channel_capacity != 0u) {
    SetLastError(
        "engine_get_composition_timeline: property channel buffer missing");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  if (!out_keyframes && keyframe_capacity != 0u) {
    SetLastError("engine_get_composition_timeline: keyframe buffer missing");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }

  auto *engine = EngineFromHandle(handle);
  EngineCompositionTimeline count_timeline =
      engine_composition_timeline_defaults_v1();
  if (!engine->getCompositionTimeline(composition_id, &count_timeline, nullptr,
                                      0u, nullptr, 0u, nullptr, 0u, nullptr, 0u,
                                      nullptr, 0u)) {
    SetLastError(
        "engine_get_composition_timeline: renderer failed to query timeline");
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
    SetLastError(
        "engine_get_composition_timeline: property group buffer too small");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  if (out_property_channels &&
      property_channel_capacity <
          count_timeline.animated_property_channel_count) {
    *out_timeline = count_timeline;
    SetLastError(
        "engine_get_composition_timeline: property channel buffer too small");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  if (out_keyframes && keyframe_capacity < count_timeline.keyframe_count) {
    *out_timeline = count_timeline;
    SetLastError("engine_get_composition_timeline: keyframe buffer too small");
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  if (!engine->getCompositionTimeline(
          composition_id, out_timeline, out_layers, layer_capacity,
          out_exposures, exposure_capacity, out_property_groups,
          property_group_capacity, out_property_channels,
          property_channel_capacity, out_keyframes, keyframe_capacity)) {
    SetLastError(
        "engine_get_composition_timeline: renderer failed to write timeline");
    return ENGINE_STATUS_ENGINE_FAILURE;
  }
  ClearLastError();
  return ENGINE_STATUS_OK;
}

void engine_set_log_callback(void (*callback)(int level, const char *msg)) {
  AnimationAPP::setLogCallback(callback);
}

void engine_log_message(int level, const char *message) {
  if (!message) {
    return;
  }
  AnimationAPP::engineLog(level, "%s", message);
}

EngineResponse engine_post_command(void *handle, const EngineCommandType type,
                                   const std::uint8_t *payload,
                                   size_t payload_size) {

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

  auto *engine = EngineFromHandle(handle);
  if (!engine) {
    SetLastError("engine_post_command: invalid renderer handle");
    return response;
  }

  AnimationAPP::EngineCommandHandler handler(LastErrorSink());
  response = handler.handle(*engine, type, payload, payload_size);
  if (response.statusCode == 0) {
    ClearLastError();
  }
  return response;
}

void engine_release_command_response_payload(void) {
  AnimationAPP::EngineCommandHandler::release_response_payload();
}

const char *engine_last_error(void) {
  std::lock_guard<std::mutex> lock(g_last_error_mutex);
  return g_last_error.empty() ? nullptr : g_last_error.c_str();
}

size_t engine_last_error_copy(char *out_buffer, size_t out_buffer_size) {
  std::lock_guard<std::mutex> lock(g_last_error_mutex);
  const size_t needed = g_last_error.size();
  if (!out_buffer || out_buffer_size == 0) {
    return needed;
  }

  const size_t copy_len =
      (needed < out_buffer_size - 1) ? needed : (out_buffer_size - 1);
  std::memcpy(out_buffer, g_last_error.data(), copy_len);
  out_buffer[copy_len] = '\0';
  return needed;
}

} // extern "C"
