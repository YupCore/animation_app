#include "engine_plugin.h"

#include <GL/gl.h>  // WGL declarations (wglCreateContext, wglMakeCurrent, etc.)

#include <flutter/method_result_functions.h>
#include <flutter/standard_method_codec.h>

#include <cassert>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <future>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

#include "platform/log.h"

// ---------------------------------------------------------------------------
// WGL extension declarations (not in standard headers)
// ---------------------------------------------------------------------------
#ifndef WGL_ARB_create_context
#define WGL_ARB_create_context 1
#define WGL_CONTEXT_MAJOR_VERSION_ARB    0x2091
#define WGL_CONTEXT_MINOR_VERSION_ARB    0x2092
#define WGL_CONTEXT_PROFILE_MASK_ARB     0x9126
#define WGL_CONTEXT_CORE_PROFILE_BIT_ARB 0x00000001
typedef HGLRC(WINAPI* PFNWGLCREATECONTEXTATTRIBSARBPROC)(
    HDC hDC, HGLRC hShareContext, const int* attribList);
#endif

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------
namespace {

constexpr uint64_t kMaxPresentationPixels = 67ull * 1024ull * 1024ull;

struct PresentationSize {
  int width = 1;
  int height = 1;
};

bool InputDebugEnabled() {
#ifdef _WIN32
  char* env_value = nullptr;
  size_t env_len = 0;
  const errno_t status =
      _dupenv_s(&env_value, &env_len, "ANIMATIONAPP_INPUT_DEBUG");
  if (status != 0 || env_value == nullptr) {
    return false;
  }
  const bool enabled = AnimationAPP::envTruthy(env_value);
  std::free(env_value);
  return enabled;
#else
  return AnimationAPP::envTruthy(std::getenv("ANIMATIONAPP_INPUT_DEBUG"));
#endif
}

PresentationSize ClampPresentationSize(int width, int height) {
  width = (std::max)(1, width);
  height = (std::max)(1, height);
  const auto pixels = static_cast<uint64_t>(width) * static_cast<uint64_t>(height);
  if (pixels <= kMaxPresentationPixels) {
    return {width, height};
  }

  const double scale = std::sqrt(
      static_cast<double>(kMaxPresentationPixels) /
      static_cast<double>(pixels));
  const int clamped_width = (std::max)(1, static_cast<int>(std::floor(width * scale)));
  const int clamped_height = (std::max)(1, static_cast<int>(std::floor(height * scale)));
  std::fprintf(
      stderr,
      "[engine.resize] clamped oversized presentation %dx%d to %dx%d\n",
      width,
      height,
      clamped_width,
      clamped_height);
  return {clamped_width, clamped_height};
}

template <typename T>
static T GetArg(const flutter::EncodableMap& map, const char* key,
                T default_val) {
  auto it = map.find(flutter::EncodableValue(key));
  if (it == map.end()) return default_val;
  const T* val = std::get_if<T>(&it->second);
  return val ? *val : default_val;
}

// Specialization for std::vector<uint8_t> (used for binary payloads)
template <>
std::vector<uint8_t> GetArg<std::vector<uint8_t>>(const flutter::EncodableMap& map, const char* key,
                std::vector<uint8_t> default_val) {
  auto it = map.find(flutter::EncodableValue(key));
  if (it == map.end()) return default_val;
  const std::vector<uint8_t>* val = std::get_if<std::vector<uint8_t>>(&it->second);
  return val ? *val : default_val;
}

static std::string ReadEngineLastError() {
  size_t needed = engine_last_error_copy(nullptr, 0);
  if (needed == 0) {
    const char* raw = engine_last_error();
    return raw ? std::string(raw) : std::string();
  }
  std::vector<char> buffer(needed + 1, '\0');
  engine_last_error_copy(buffer.data(), buffer.size());
  return std::string(buffer.data());
}

static std::string EngineStatusMessage(EngineStatus status) {
  switch (status) {
    case ENGINE_STATUS_OK:
      return "ok";
    case ENGINE_STATUS_INVALID_ARGUMENT:
      return "invalid argument";
    case ENGINE_STATUS_INVALID_HANDLE:
      return "invalid engine handle";
    case ENGINE_STATUS_ENGINE_FAILURE:
      return "engine operation failed";
    case ENGINE_STATUS_UNSUPPORTED:
      return "unsupported";
    default:
      return "unknown engine status";
  }
}

static void FinishEngineStatusError(
    flutter::MethodResult<flutter::EncodableValue>* result,
    const char* result_code,
    const char* engine_call,
    EngineStatus status) {
  const auto detail = ReadEngineLastError();
  const auto fallback =
      std::string(engine_call) + " failed: " + EngineStatusMessage(status);
  result->Error(result_code, detail.empty() ? fallback : detail);
}

static flutter::EncodableValue StatusOkValue() {
  return flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK));
}

static bool ReadNumber(const flutter::EncodableValue& value, double* out) {
  if (const auto* number = std::get_if<int32_t>(&value)) {
    *out = static_cast<double>(*number);
    return true;
  }
  if (const auto* number = std::get_if<int64_t>(&value)) {
    *out = static_cast<double>(*number);
    return true;
  }
  if (const auto* number = std::get_if<double>(&value)) {
    *out = *number;
    return true;
  }
  return false;
}

static bool ReadRequiredUint32(const flutter::EncodableMap& map,
                               const char* key,
                               const char* context,
                               uint32_t* out,
                               std::string* error) {
  const auto it = map.find(flutter::EncodableValue(key));
  if (it == map.end()) {
    *error = std::string(context) + " missing field: " + key;
    return false;
  }

  double number = 0.0;
  if (!ReadNumber(it->second, &number) ||
      number < 1.0 ||
      number > static_cast<double>((std::numeric_limits<uint32_t>::max)()) ||
      number != static_cast<double>(static_cast<uint32_t>(number))) {
    *error = std::string(context) + " field must be positive integer: " + key;
    return false;
  }

  *out = static_cast<uint32_t>(number);
  return true;
}

static bool ReadRequiredUint32AllowZero(const flutter::EncodableMap& map,
                                        const char* key,
                                        const char* context,
                                        uint32_t* out,
                                        std::string* error) {
  const auto it = map.find(flutter::EncodableValue(key));
  if (it == map.end()) {
    *error = std::string(context) + " missing field: " + key;
    return false;
  }

  double number = 0.0;
  if (!ReadNumber(it->second, &number) ||
      number < 0.0 ||
      number > static_cast<double>((std::numeric_limits<uint32_t>::max)()) ||
      number != static_cast<double>(static_cast<uint32_t>(number))) {
    *error = std::string(context) + " field must be unsigned integer: " + key;
    return false;
  }

  *out = static_cast<uint32_t>(number);
  return true;
}

static bool ReadRequiredUint32List(const flutter::EncodableMap& map,
                                   const char* key,
                                   const char* context,
                                   std::vector<uint32_t>* out,
                                   std::string* error) {
  const auto it = map.find(flutter::EncodableValue(key));
  if (it == map.end()) {
    *error = std::string(context) + " missing field: " + key;
    return false;
  }
  const auto* values = std::get_if<flutter::EncodableList>(&it->second);
  if (!values || values->empty()) {
    *error = std::string(context) + " field must be a non-empty integer list: " + key;
    return false;
  }

  out->clear();
  out->reserve(values->size());
  for (const flutter::EncodableValue& value : *values) {
    double number = 0.0;
    if (!ReadNumber(value, &number) ||
        number < 1.0 ||
        number > static_cast<double>((std::numeric_limits<uint32_t>::max)()) ||
        number != static_cast<double>(static_cast<uint32_t>(number))) {
      *error = std::string(context) + " list entries must be positive integers: " + key;
      return false;
    }
    out->push_back(static_cast<uint32_t>(number));
  }
  return true;
}

static bool ReadRequiredInt64AllowZero(const flutter::EncodableMap& map,
                                       const char* key,
                                       const char* context,
                                       int64_t* out,
                                       std::string* error) {
  const auto it = map.find(flutter::EncodableValue(key));
  if (it == map.end()) {
    *error = std::string(context) + " missing field: " + key;
    return false;
  }

  if (const auto* number = std::get_if<int32_t>(&it->second)) {
    if (*number >= 0) {
      *out = static_cast<int64_t>(*number);
      return true;
    }
  }
  if (const auto* number = std::get_if<int64_t>(&it->second)) {
    if (*number >= 0) {
      *out = *number;
      return true;
    }
  }
  if (const auto* number = std::get_if<double>(&it->second)) {
    if (std::isfinite(*number) &&
        *number >= 0.0 &&
        *number <= static_cast<double>((std::numeric_limits<int64_t>::max)()) &&
        std::floor(*number) == *number) {
      *out = static_cast<int64_t>(*number);
      return true;
    }
  }

  {
    *error = std::string(context) + " field must be non-negative integer: " + key;
    return false;
  }
}

static bool ReadRequiredNonEmptyString(const flutter::EncodableMap& map,
                                       const char* key,
                                       const char* context,
                                       std::string* out,
                                       std::string* error) {
  const auto it = map.find(flutter::EncodableValue(key));
  if (it == map.end()) {
    *error = std::string(context) + " missing field: " + key;
    return false;
  }
  const auto* text = std::get_if<std::string>(&it->second);
  if (!text) {
    *error = std::string(context) + " field must be string: " + key;
    return false;
  }
  if (text->find_first_not_of(" \t\r\n") == std::string::npos) {
    *error = std::string(context) + " field must be non-empty: " + key;
    return false;
  }
  *out = *text;
  return true;
}

static bool ReadRequiredBool(const flutter::EncodableMap& map,
                             const char* key,
                             const char* context,
                             bool* out,
                             std::string* error) {
  const auto it = map.find(flutter::EncodableValue(key));
  if (it == map.end()) {
    *error = std::string(context) + " missing field: " + key;
    return false;
  }
  const auto* value = std::get_if<bool>(&it->second);
  if (!value) {
    *error = std::string(context) + " field must be bool: " + key;
    return false;
  }
  *out = *value;
  return true;
}

static bool ReadRequiredFloat(const flutter::EncodableMap& map,
                              const char* key,
                              const char* context,
                              float* out,
                              std::string* error) {
  const auto it = map.find(flutter::EncodableValue(key));
  if (it == map.end()) {
    *error = std::string(context) + " missing field: " + key;
    return false;
  }
  double number = 0.0;
  if (!ReadNumber(it->second, &number) || !std::isfinite(number)) {
    *error = std::string(context) + " field must be finite number: " + key;
    return false;
  }
  *out = static_cast<float>(number);
  return true;
}

static bool ReadRequiredRgba(const flutter::EncodableMap& map,
                             const char* key,
                             const char* context,
                             float out[4],
                             std::string* error) {
  const auto it = map.find(flutter::EncodableValue(key));
  if (it == map.end()) {
    *error = std::string(context) + " missing field: " + key;
    return false;
  }
  const auto* rgba = std::get_if<flutter::EncodableList>(&it->second);
  if (!rgba || rgba->size() != 4u) {
    *error = std::string(context) + " field must have 4 numbers: " + key;
    return false;
  }
  for (size_t i = 0; i < 4u; ++i) {
    double component = 0.0;
    if (!ReadNumber((*rgba)[i], &component) || !std::isfinite(component)) {
      *error = std::string(context) + " entries must be finite numbers: " + key;
      return false;
    }
    out[i] = static_cast<float>(component);
  }
  return true;
}

static bool ParseCompositionSettingsParams(
    const flutter::EncodableMap& map,
    const char* context,
    EngineCompositionSettingsParams* out_params,
    std::string* error,
    bool require_composition_id = true) {
  EngineCompositionSettingsParams params =
      engine_composition_settings_params_defaults_v1();
  if (require_composition_id &&
      !ReadRequiredUint32(map, "compositionId", context, &params.composition_id, error)) {
    return false;
  }
  if (!require_composition_id) {
    params.composition_id = 0u;
  }
  if (!ReadRequiredUint32(map, "width", context, &params.width, error) ||
      !ReadRequiredUint32(map, "height", context, &params.height, error) ||
      !ReadRequiredUint32(map, "fpsNumerator", context, &params.fps_numerator, error) ||
      !ReadRequiredUint32(map, "fpsDenominator", context, &params.fps_denominator, error) ||
      !ReadRequiredUint32(map, "durationFrames", context, &params.duration_frames, error)) {
    return false;
  }

  const auto background_it = map.find(flutter::EncodableValue("backgroundRgba"));
  if (background_it == map.end()) {
    *error = std::string(context) + " missing field: backgroundRgba";
    return false;
  }
  const auto* background =
      std::get_if<flutter::EncodableList>(&background_it->second);
  if (!background || background->size() != 4u) {
    *error = std::string(context) + " backgroundRgba must have 4 numbers";
    return false;
  }
  for (size_t i = 0; i < 4u; ++i) {
    double component = 0.0;
    if (!ReadNumber((*background)[i], &component)) {
      *error = std::string(context) + " backgroundRgba entries must be numbers";
      return false;
    }
    params.background_rgba[i] = static_cast<float>(component);
  }

  *out_params = params;
  return true;
}

static bool ParseLayerCreateParams(
    const flutter::EncodableMap& map,
    const char* context,
    EngineLayerCreateParams* out_params,
    std::string* error) {
  EngineLayerCreateParams params = engine_layer_create_params_defaults_v1();
  if (!ReadRequiredUint32(map, "compositionId", context, &params.composition_id, error)) {
    return false;
  }
  if (!ReadRequiredUint32AllowZero(
          map,
          "sourceCompositionId",
          context,
          &params.source_composition_id,
          error) ||
      !ReadRequiredUint32AllowZero(
          map,
          "creationMode",
          context,
          &params.creation_mode,
          error) ||
      !ReadRequiredUint32AllowZero(
          map,
          "labelSlot",
          context,
          &params.label_slot,
          error)) {
    return false;
  }

  *out_params = params;
  return true;
}

static bool ParseOnionSkinSettingsParams(
    const flutter::EncodableMap& map,
    const char* context,
    EngineOnionSkinSettingsParams* out_params,
    std::string* error) {
  EngineOnionSkinSettingsParams params =
      engine_onion_skin_settings_defaults_v1();
  bool enabled = false;
  bool opacity_levels_enabled = false;
  if (!ReadRequiredUint32(map, "compositionId", context, &params.composition_id, error) ||
      !ReadRequiredBool(map, "enabled", context, &enabled, error) ||
      !ReadRequiredUint32AllowZero(map, "previousCount", context, &params.previous_count, error) ||
      !ReadRequiredUint32AllowZero(map, "nextCount", context, &params.next_count, error) ||
      !ReadRequiredUint32AllowZero(map, "colorMode", context, &params.color_mode, error) ||
      !ReadRequiredBool(map, "opacityLevelsEnabled", context, &opacity_levels_enabled, error) ||
      !ReadRequiredFloat(map, "opacityStart", context, &params.opacity_start, error) ||
      !ReadRequiredFloat(map, "opacityStep", context, &params.opacity_step, error) ||
      !ReadRequiredRgba(map, "previousTintRgba", context, params.previous_tint_rgba, error) ||
      !ReadRequiredRgba(map, "nextTintRgba", context, params.next_tint_rgba, error) ||
      !ReadRequiredUint32AllowZero(map, "sampling", context, &params.sampling, error)) {
    return false;
  }
  params.enabled = enabled ? 1u : 0u;
  params.opacity_levels_enabled = opacity_levels_enabled ? 1u : 0u;
  *out_params = params;
  return true;
}

static bool ParsePaintLayerExposureOptionsParams(
    const flutter::EncodableMap& map,
    const char* context,
    EnginePaintLayerExposureOptionsParams* out_params,
    std::string* error) {
  EnginePaintLayerExposureOptionsParams params =
      engine_paint_layer_exposure_options_defaults_v1();
  if (!ReadRequiredUint32(map, "compositionId", context, &params.composition_id, error) ||
      !ReadRequiredUint32(map, "layerId", context, &params.layer_id, error) ||
      !ReadRequiredUint32AllowZero(map, "creationMode", context, &params.creation_mode, error) ||
      !ReadRequiredUint32(map, "fixedExposureLength", context, &params.fixed_exposure_length, error) ||
      !ReadRequiredUint32AllowZero(map, "preBehavior", context, &params.pre_behavior, error) ||
      !ReadRequiredUint32AllowZero(map, "postBehavior", context, &params.post_behavior, error)) {
    return false;
  }
  *out_params = params;
  return true;
}

static bool ParseLayerFrameRangeParams(
    const flutter::EncodableMap& map,
    const char* context,
    EngineLayerFrameRangeParams* out_params,
    std::string* error) {
  EngineLayerFrameRangeParams params =
      engine_layer_frame_range_params_defaults_v1();
  if (!ReadRequiredUint32(map, "compositionId", context, &params.composition_id, error) ||
      !ReadRequiredUint32(map, "layerId", context, &params.layer_id, error) ||
      !ReadRequiredInt64AllowZero(map, "startFrame", context, &params.start_frame, error) ||
      !ReadRequiredInt64AllowZero(map, "endFrameExclusive", context, &params.end_frame_exclusive, error)) {
    return false;
  }
  *out_params = params;
  return true;
}

static bool ParseExposureFrameRangeParams(
    const flutter::EncodableMap& map,
    const char* context,
    EngineExposureFrameRangeParams* out_params,
    std::string* error) {
  EngineExposureFrameRangeParams params =
      engine_exposure_frame_range_params_defaults_v1();
  if (!ReadRequiredUint32(map, "compositionId", context, &params.composition_id, error) ||
      !ReadRequiredUint32(map, "layerId", context, &params.layer_id, error) ||
      !ReadRequiredInt64AllowZero(map, "originalStartFrame", context, &params.original_start_frame, error) ||
      !ReadRequiredInt64AllowZero(map, "startFrame", context, &params.start_frame, error) ||
      !ReadRequiredInt64AllowZero(map, "endFrameExclusive", context, &params.end_frame_exclusive, error)) {
    return false;
  }
  *out_params = params;
  return true;
}

static std::string BoundedCString(const char* text, std::size_t capacity) {
  if (!text || capacity == 0u) {
    return std::string();
  }
  std::size_t length = 0u;
  while (length < capacity && text[length] != '\0') {
    ++length;
  }
  return std::string(text, length);
}

static flutter::EncodableList RgbaList(const float rgba[4]) {
  return flutter::EncodableList{
      flutter::EncodableValue(static_cast<double>(rgba[0])),
      flutter::EncodableValue(static_cast<double>(rgba[1])),
      flutter::EncodableValue(static_cast<double>(rgba[2])),
      flutter::EncodableValue(static_cast<double>(rgba[3])),
  };
}

static flutter::EncodableMap CompositionSummaryMap(
    const EngineCompositionSummary& summary) {
  return flutter::EncodableMap{
      {flutter::EncodableValue("id"),
       flutter::EncodableValue(static_cast<int64_t>(summary.composition_id))},
      {flutter::EncodableValue("name"),
       flutter::EncodableValue(BoundedCString(
           summary.name,
           ENGINE_COMPOSITION_SUMMARY_NAME_CAPACITY))},
      {flutter::EncodableValue("width"),
       flutter::EncodableValue(static_cast<int64_t>(summary.width))},
      {flutter::EncodableValue("height"),
       flutter::EncodableValue(static_cast<int64_t>(summary.height))},
      {flutter::EncodableValue("fpsNumerator"),
       flutter::EncodableValue(static_cast<int64_t>(summary.fps_numerator))},
      {flutter::EncodableValue("fpsDenominator"),
       flutter::EncodableValue(static_cast<int64_t>(summary.fps_denominator))},
      {flutter::EncodableValue("durationFrames"),
       flutter::EncodableValue(static_cast<int64_t>(summary.duration_frames))},
      {flutter::EncodableValue("backgroundRgba"),
       flutter::EncodableValue(RgbaList(summary.background_rgba))},
  };
}

static flutter::EncodableMap ProjectSnapshotMap(
    const EngineProjectSnapshot& snapshot,
    const std::vector<EngineCompositionSummary>& compositions) {
  flutter::EncodableList composition_list;
  composition_list.reserve(compositions.size());
  for (const EngineCompositionSummary& composition : compositions) {
    composition_list.push_back(
        flutter::EncodableValue(CompositionSummaryMap(composition)));
  }
  return flutter::EncodableMap{
      {flutter::EncodableValue("defaultCompositionId"),
       flutter::EncodableValue(static_cast<int64_t>(snapshot.default_composition_id))},
      {flutter::EncodableValue("activeCompositionId"),
       flutter::EncodableValue(static_cast<int64_t>(snapshot.active_composition_id))},
      {flutter::EncodableValue("compositionCount"),
       flutter::EncodableValue(static_cast<int64_t>(snapshot.composition_count))},
      {flutter::EncodableValue("compositions"),
       flutter::EncodableValue(composition_list)},
  };
}

static flutter::EncodableMap LayerSummaryMap(
    const EngineLayerSummary& summary) {
  return flutter::EncodableMap{
      {flutter::EncodableValue("compositionId"),
       flutter::EncodableValue(static_cast<int64_t>(summary.composition_id))},
      {flutter::EncodableValue("id"),
       flutter::EncodableValue(static_cast<int64_t>(summary.layer_id))},
      {flutter::EncodableValue("order"),
       flutter::EncodableValue(static_cast<int64_t>(summary.order))},
      {flutter::EncodableValue("kind"),
       flutter::EncodableValue(static_cast<int64_t>(summary.kind))},
      {flutter::EncodableValue("name"),
       flutter::EncodableValue(BoundedCString(
           summary.name,
           ENGINE_LAYER_SUMMARY_NAME_CAPACITY))},
      {flutter::EncodableValue("labelSlot"),
       flutter::EncodableValue(static_cast<int64_t>(summary.label_slot))},
      {flutter::EncodableValue("visible"),
       flutter::EncodableValue(summary.visible != 0u)},
      {flutter::EncodableValue("locked"),
       flutter::EncodableValue(summary.locked != 0u)},
      {flutter::EncodableValue("fxCount"),
       flutter::EncodableValue(static_cast<int64_t>(summary.fx_count))},
      {flutter::EncodableValue("sourceCompositionId"),
       flutter::EncodableValue(static_cast<int64_t>(summary.source_composition_id))},
      {flutter::EncodableValue("startFrame"),
       flutter::EncodableValue(static_cast<int64_t>(summary.start_frame))},
      {flutter::EncodableValue("endFrameExclusive"),
       flutter::EncodableValue(static_cast<int64_t>(summary.end_frame_exclusive))},
  };
}

static flutter::EncodableMap CompositionLayerListMap(
    const EngineCompositionLayerList& list,
    const std::vector<EngineLayerSummary>& layers) {
  flutter::EncodableList layer_list;
  layer_list.reserve(layers.size());
  for (const EngineLayerSummary& layer : layers) {
    layer_list.push_back(flutter::EncodableValue(LayerSummaryMap(layer)));
  }
  return flutter::EncodableMap{
      {flutter::EncodableValue("compositionId"),
       flutter::EncodableValue(static_cast<int64_t>(list.composition_id))},
      {flutter::EncodableValue("activeLayerId"),
       flutter::EncodableValue(static_cast<int64_t>(list.active_layer_id))},
      {flutter::EncodableValue("layerCount"),
       flutter::EncodableValue(static_cast<int64_t>(list.layer_count))},
      {flutter::EncodableValue("layers"),
       flutter::EncodableValue(layer_list)},
  };
}

static flutter::EncodableMap ExposureSpanSummaryMap(
    const EngineExposureSpanSummary& summary) {
  const bool is_blank = summary.is_blank != 0u;
  return flutter::EncodableMap{
      {flutter::EncodableValue("compositionId"),
       flutter::EncodableValue(static_cast<int64_t>(summary.composition_id))},
      {flutter::EncodableValue("layerId"),
       flutter::EncodableValue(static_cast<int64_t>(summary.layer_id))},
      {flutter::EncodableValue("start"),
       flutter::EncodableValue(static_cast<int64_t>(summary.start))},
      {flutter::EncodableValue("length"),
       flutter::EncodableValue(static_cast<int64_t>(summary.length))},
      {flutter::EncodableValue("drawingId"),
       flutter::EncodableValue(
           is_blank ? int64_t{0} : static_cast<int64_t>(summary.drawing_id))},
      {flutter::EncodableValue("isBlank"),
       flutter::EncodableValue(is_blank)},
  };
}

static flutter::EncodableMap RasterLayerTimelineMap(
    const EngineRasterLayerTimeline& layer,
    const std::vector<EngineExposureSpanSummary>& exposures) {
  flutter::EncodableList exposure_list;
  exposure_list.reserve(layer.exposure_count);
  const uint32_t end_index = layer.exposure_start_index + layer.exposure_count;
  for (uint32_t index = layer.exposure_start_index;
       index < end_index && index < exposures.size();
       ++index) {
    exposure_list.push_back(
        flutter::EncodableValue(ExposureSpanSummaryMap(exposures[index])));
  }
  return flutter::EncodableMap{
      {flutter::EncodableValue("compositionId"),
       flutter::EncodableValue(static_cast<int64_t>(layer.composition_id))},
      {flutter::EncodableValue("layerId"),
       flutter::EncodableValue(static_cast<int64_t>(layer.layer_id))},
      {flutter::EncodableValue("creationMode"),
       flutter::EncodableValue(static_cast<int64_t>(layer.creation_mode))},
      {flutter::EncodableValue("fixedExposureLength"),
       flutter::EncodableValue(static_cast<int64_t>(layer.fixed_exposure_length))},
      {flutter::EncodableValue("preBehavior"),
       flutter::EncodableValue(static_cast<int64_t>(layer.pre_behavior))},
      {flutter::EncodableValue("postBehavior"),
       flutter::EncodableValue(static_cast<int64_t>(layer.post_behavior))},
      {flutter::EncodableValue("exposureCount"),
       flutter::EncodableValue(static_cast<int64_t>(layer.exposure_count))},
      {flutter::EncodableValue("exposures"),
       flutter::EncodableValue(exposure_list)},
  };
}

static flutter::EncodableMap CompositionTimelineMap(
    const EngineCompositionTimeline& timeline,
    const std::vector<EngineRasterLayerTimeline>& layers,
    const std::vector<EngineExposureSpanSummary>& exposures) {
  flutter::EncodableList layer_list;
  layer_list.reserve(layers.size());
  for (const EngineRasterLayerTimeline& layer : layers) {
    layer_list.push_back(
        flutter::EncodableValue(RasterLayerTimelineMap(layer, exposures)));
  }
  flutter::EncodableList previous_tint;
  flutter::EncodableList next_tint;
  previous_tint.reserve(4);
  next_tint.reserve(4);
  for (int index = 0; index < 4; ++index) {
    previous_tint.push_back(
        flutter::EncodableValue(static_cast<double>(
            timeline.onion_previous_tint_rgba[index])));
    next_tint.push_back(
        flutter::EncodableValue(static_cast<double>(
            timeline.onion_next_tint_rgba[index])));
  }
  return flutter::EncodableMap{
      {flutter::EncodableValue("compositionId"),
       flutter::EncodableValue(static_cast<int64_t>(timeline.composition_id))},
      {flutter::EncodableValue("activeLayerId"),
       flutter::EncodableValue(static_cast<int64_t>(timeline.active_layer_id))},
      {flutter::EncodableValue("activeFrame"),
       flutter::EncodableValue(static_cast<int64_t>(timeline.active_frame))},
      {flutter::EncodableValue("durationFrames"),
       flutter::EncodableValue(static_cast<int64_t>(timeline.duration_frames))},
      {flutter::EncodableValue("fpsNumerator"),
       flutter::EncodableValue(static_cast<int64_t>(timeline.fps_numerator))},
      {flutter::EncodableValue("fpsDenominator"),
       flutter::EncodableValue(static_cast<int64_t>(timeline.fps_denominator))},
      {flutter::EncodableValue("rasterLayerCount"),
       flutter::EncodableValue(static_cast<int64_t>(timeline.raster_layer_count))},
      {flutter::EncodableValue("exposureCount"),
       flutter::EncodableValue(static_cast<int64_t>(timeline.exposure_count))},
      {flutter::EncodableValue("onionEnabled"),
       flutter::EncodableValue(timeline.onion_enabled != 0u)},
      {flutter::EncodableValue("onionPreviousCount"),
       flutter::EncodableValue(static_cast<int64_t>(timeline.onion_previous_count))},
      {flutter::EncodableValue("onionNextCount"),
       flutter::EncodableValue(static_cast<int64_t>(timeline.onion_next_count))},
      {flutter::EncodableValue("onionColorMode"),
       flutter::EncodableValue(static_cast<int64_t>(timeline.onion_color_mode))},
      {flutter::EncodableValue("onionOpacityLevelsEnabled"),
       flutter::EncodableValue(timeline.onion_opacity_levels_enabled != 0u)},
      {flutter::EncodableValue("onionOpacityStart"),
       flutter::EncodableValue(static_cast<double>(timeline.onion_opacity_start))},
      {flutter::EncodableValue("onionOpacityStep"),
       flutter::EncodableValue(static_cast<double>(timeline.onion_opacity_step))},
      {flutter::EncodableValue("onionPreviousTintRgba"),
       flutter::EncodableValue(previous_tint)},
      {flutter::EncodableValue("onionNextTintRgba"),
       flutter::EncodableValue(next_tint)},
      {flutter::EncodableValue("onionSampling"),
       flutter::EncodableValue(static_cast<int64_t>(timeline.onion_sampling))},
      {flutter::EncodableValue("rasterLayers"),
       flutter::EncodableValue(layer_list)},
  };
}

static EngineStatus ReadProjectSnapshotFromEngine(
    void* engine,
    EngineProjectSnapshot* out_snapshot,
    std::vector<EngineCompositionSummary>* out_compositions) {
  if (!engine || !out_snapshot || !out_compositions) {
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  EngineProjectSnapshot snapshot = engine_project_snapshot_defaults_v1();
  EngineStatus status =
      engine_get_project_snapshot(engine, &snapshot, nullptr, 0u);
  if (status != ENGINE_STATUS_OK) {
    return status;
  }

  std::vector<EngineCompositionSummary> compositions(
      snapshot.composition_count);
  for (EngineCompositionSummary& composition : compositions) {
    composition = engine_composition_summary_defaults_v1();
  }
  status = engine_get_project_snapshot(
      engine,
      &snapshot,
      compositions.empty() ? nullptr : compositions.data(),
      static_cast<uint32_t>(compositions.size()));
  if (status != ENGINE_STATUS_OK) {
    return status;
  }

  *out_snapshot = snapshot;
  *out_compositions = std::move(compositions);
  return ENGINE_STATUS_OK;
}

static EngineStatus ReadCompositionLayersFromEngine(
    void* engine,
    uint32_t composition_id,
    EngineCompositionLayerList* out_list,
    std::vector<EngineLayerSummary>* out_layers) {
  if (!engine || !out_list || !out_layers) {
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  EngineCompositionLayerList list =
      engine_composition_layer_list_defaults_v1();
  EngineStatus status =
      engine_get_composition_layers(engine, composition_id, &list, nullptr, 0u);
  if (status != ENGINE_STATUS_OK) {
    return status;
  }

  std::vector<EngineLayerSummary> layers(list.layer_count);
  for (EngineLayerSummary& layer : layers) {
    layer = engine_layer_summary_defaults_v1();
  }
  status = engine_get_composition_layers(
      engine,
      composition_id,
      &list,
      layers.empty() ? nullptr : layers.data(),
      static_cast<uint32_t>(layers.size()));
  if (status != ENGINE_STATUS_OK) {
    return status;
  }

  *out_list = list;
  *out_layers = std::move(layers);
  return ENGINE_STATUS_OK;
}

static EngineStatus ReadCompositionTimelineFromEngine(
    void* engine,
    uint32_t composition_id,
    EngineCompositionTimeline* out_timeline,
    std::vector<EngineRasterLayerTimeline>* out_layers,
    std::vector<EngineExposureSpanSummary>* out_exposures) {
  if (!engine || !out_timeline || !out_layers || !out_exposures) {
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  EngineCompositionTimeline timeline =
      engine_composition_timeline_defaults_v1();
  EngineStatus status = engine_get_composition_timeline(
      engine,
      composition_id,
      &timeline,
      nullptr,
      0u,
      nullptr,
      0u);
  if (status != ENGINE_STATUS_OK) {
    return status;
  }

  std::vector<EngineRasterLayerTimeline> layers(timeline.raster_layer_count);
  for (EngineRasterLayerTimeline& layer : layers) {
    layer = engine_raster_layer_timeline_defaults_v1();
  }
  std::vector<EngineExposureSpanSummary> exposures(timeline.exposure_count);
  for (EngineExposureSpanSummary& exposure : exposures) {
    exposure = engine_exposure_span_summary_defaults_v1();
  }
  status = engine_get_composition_timeline(
      engine,
      composition_id,
      &timeline,
      layers.empty() ? nullptr : layers.data(),
      static_cast<uint32_t>(layers.size()),
      exposures.empty() ? nullptr : exposures.data(),
      static_cast<uint32_t>(exposures.size()));
  if (status != ENGINE_STATUS_OK) {
    return status;
  }

  *out_timeline = timeline;
  *out_layers = std::move(layers);
  *out_exposures = std::move(exposures);
  return ENGINE_STATUS_OK;
}

static flutter::EncodableMap LifecycleProjectResult(
    const EngineProjectSnapshot& snapshot,
    const std::vector<EngineCompositionSummary>& compositions) {
  return flutter::EncodableMap{
      {flutter::EncodableValue("statusCode"),
       flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
      {flutter::EncodableValue("projectSnapshot"),
       flutter::EncodableValue(ProjectSnapshotMap(snapshot, compositions))},
  };
}

}  // namespace

// ---------------------------------------------------------------------------
// Static registration
// ---------------------------------------------------------------------------

/*static*/
void EnginePlugin::RegisterWithRegistrar(
    flutter::PluginRegistrarWindows* registrar) {
  auto plugin = std::make_unique<EnginePlugin>(registrar);
  registrar->AddPlugin(std::move(plugin));
}

// ---------------------------------------------------------------------------
// Constructor / destructor
// ---------------------------------------------------------------------------

EnginePlugin::EnginePlugin(flutter::PluginRegistrarWindows* registrar)
    : texture_registrar_(registrar->texture_registrar()) {
  using namespace flutter;

  // engine/lifecycle  —  init / resize / dispose / save / load
  lifecycle_channel_ = std::make_unique<MethodChannel<EncodableValue>>(
      registrar->messenger(), "engine/lifecycle",
      &StandardMethodCodec::GetInstance());

  lifecycle_channel_->SetMethodCallHandler(
      [this](const MethodCall<EncodableValue>& call,
             std::unique_ptr<MethodResult<EncodableValue>> result) {
        HandleLifecycleCall(call, std::move(result));
      });

  // engine/input  —  pointer events forwarded from Dart
  input_channel_ = std::make_unique<MethodChannel<EncodableValue>>(
      registrar->messenger(), "engine/input",
      &StandardMethodCodec::GetInstance());

  input_channel_->SetMethodCallHandler(
      [this](const MethodCall<EncodableValue>& call,
             std::unique_ptr<MethodResult<EncodableValue>> result) {
        HandleInputCall(call, std::move(result));
      });
}

EnginePlugin::~EnginePlugin() {
  Shutdown();
}

// ---------------------------------------------------------------------------
// WGL context
// ---------------------------------------------------------------------------

bool EnginePlugin::CreateGLContext() {
  // Hidden 1x1 window — only used to obtain an HDC for the WGL context.
  gl_hwnd_ = CreateWindowExW(
      0, L"STATIC", L"", WS_OVERLAPPED,
      0, 0, 1, 1, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
  if (!gl_hwnd_) return false;

  gl_hdc_ = GetDC(gl_hwnd_);
  if (!gl_hdc_) return false;

  // Set a basic pixel format (we render to an FBO, so this just needs to be
  // valid enough to create a WGL context).
  PIXELFORMATDESCRIPTOR pfd{};
  pfd.nSize      = sizeof(PIXELFORMATDESCRIPTOR);
  pfd.nVersion   = 1;
  pfd.dwFlags    = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
  pfd.iPixelType = PFD_TYPE_RGBA;
  pfd.cColorBits = 32;
  pfd.cDepthBits = 24;
  pfd.cStencilBits = 8;
  pfd.iLayerType = PFD_MAIN_PLANE;

  int pf = ChoosePixelFormat(gl_hdc_, &pfd);
  if (!pf || !SetPixelFormat(gl_hdc_, pf, &pfd)) return false;

  // Bootstrap context — needed to obtain wglCreateContextAttribsARB.
  HGLRC bootstrap = wglCreateContext(gl_hdc_);
  if (!bootstrap) return false;
  wglMakeCurrent(gl_hdc_, bootstrap);

  auto wglCreateContextAttribsARB =
      reinterpret_cast<PFNWGLCREATECONTEXTATTRIBSARBPROC>(
          wglGetProcAddress("wglCreateContextAttribsARB"));

  wglMakeCurrent(nullptr, nullptr);
  wglDeleteContext(bootstrap);

  if (!wglCreateContextAttribsARB) return false;

  // Create OpenGL 3.3 core profile context.
  const int attribs[] = {
      WGL_CONTEXT_MAJOR_VERSION_ARB, 3,
      WGL_CONTEXT_MINOR_VERSION_ARB, 3,
      WGL_CONTEXT_PROFILE_MASK_ARB, WGL_CONTEXT_CORE_PROFILE_BIT_ARB,
      0,
  };
  gl_ctx_ = wglCreateContextAttribsARB(gl_hdc_, nullptr, attribs);
  return gl_ctx_ != nullptr;
}

void EnginePlugin::DestroyGLContext() {
  if (gl_ctx_) {
    wglMakeCurrent(nullptr, nullptr);
    wglDeleteContext(gl_ctx_);
    gl_ctx_ = nullptr;
  }
  if (gl_hdc_ && gl_hwnd_) {
    ReleaseDC(gl_hwnd_, gl_hdc_);
    gl_hdc_ = nullptr;
  }
  if (gl_hwnd_) {
    DestroyWindow(gl_hwnd_);
    gl_hwnd_ = nullptr;
  }
}

// ---------------------------------------------------------------------------
// Buffer management
// ---------------------------------------------------------------------------

void EnginePlugin::AllocateBuffers(
    HostTextureRecord& record,
    int width,
    int height,
    bool reset_presentation) {
  size_t bytes = static_cast<size_t>(width) * height * 4;
  record.width = width;
  record.height = height;
  record.back_buf.assign(bytes, 0);
  if (reset_presentation) {
    record.pres_buf.assign(bytes, 0);
    record.presented_width = 0;
    record.presented_height = 0;
    record.buf_ready = false;
  } else if (record.pres_buf.empty()) {
    record.pres_buf.assign(bytes, 0);
  }
  record.dirty = true;
}

EnginePlugin::HostTextureRecord* EnginePlugin::GetTextureRecordLocked() {
  return texture_record_.get();
}

const EnginePlugin::HostTextureRecord* EnginePlugin::GetTextureRecordLocked() const {
  return texture_record_.get();
}

bool EnginePlugin::AllPresentationReadersReleasedLocked() const {
  const HostTextureRecord* record = GetTextureRecordLocked();
  return !record || record->pres_buf_readers == 0;
}

void EnginePlugin::PostEngineTask(std::function<void()> task) {
  {
    std::lock_guard<std::mutex> lock(task_mutex_);
    pending_tasks_.push(std::move(task));
  }
  task_cv_.notify_one();
}

void EnginePlugin::DrainEngineTasks() {
  std::queue<std::function<void()>> local;
  {
    std::lock_guard<std::mutex> lock(task_mutex_);
    std::swap(local, pending_tasks_);
  }

  while (!local.empty()) {
    local.front()();
    local.pop();
  }

  LogBridgeTransportMetricsIfNeeded();
}

void EnginePlugin::DrainInputEvents() {
  std::deque<EnginePointerEvent> local_events;
  {
    std::lock_guard<std::mutex> lock(input_mutex_);
    local_events.swap(input_events_);
    input_queue_depth_.store(input_events_.size(), std::memory_order_relaxed);
  }
  input_cv_.notify_all();

  for (const auto& event : local_events) {
    if (!engine_) {
      continue;
    }
    const EngineStatus status = engine_post_movement(engine_, &event);
    if (status != ENGINE_STATUS_OK) {
      const auto detail = ReadEngineLastError();
      std::fprintf(
          stderr,
          "[engine.pointer] status=%d detail=%s\n",
          static_cast<int>(status),
          detail.empty() ? "<none>" : detail.c_str());
    }
  }
}

bool EnginePlugin::TryDropOldestMoveEventLocked() {
  for (auto it = input_events_.begin(); it != input_events_.end(); ++it) {
    if (it->phase == static_cast<uint16_t>(ENGINE_POINTER_MOVE)) {
      input_events_.erase(it);
      pointer_move_dropped_window_.fetch_add(1, std::memory_order_relaxed);
      input_queue_depth_.store(input_events_.size(), std::memory_order_relaxed);
      return true;
    }
  }
  return false;
}

void EnginePlugin::EnqueueInputEvent(const EnginePointerEvent& event) {
  pointer_events_window_.fetch_add(1, std::memory_order_relaxed);
  std::unique_lock<std::mutex> lock(input_mutex_);

  if (event.phase == static_cast<uint16_t>(ENGINE_POINTER_MOVE)) {
    for (auto it = input_events_.rbegin(); it != input_events_.rend(); ++it) {
      if (it->pointer_id != event.pointer_id) {
        continue;
      }
      if (it->phase == static_cast<uint16_t>(ENGINE_POINTER_MOVE)) {
        *it = event;
        pointer_move_coalesced_window_.fetch_add(1, std::memory_order_relaxed);
        return;
      }
      break;
    }
  }

  while (input_events_.size() >= kMaxInputQueueDepth) {
    if (event.phase == static_cast<uint16_t>(ENGINE_POINTER_MOVE)) {
      pointer_move_dropped_window_.fetch_add(1, std::memory_order_relaxed);
      return;
    }
    if (TryDropOldestMoveEventLocked()) {
      continue;
    }
    input_cv_.wait(lock, [this] {
      return input_events_.size() < kMaxInputQueueDepth || !running_.load();
    });
    if (!running_.load()) {
      return;
    }
  }

  input_events_.push_back(event);
  const uint64_t depth = static_cast<uint64_t>(input_events_.size());
  input_queue_depth_.store(depth, std::memory_order_relaxed);
  uint64_t peak = input_queue_depth_peak_.load(std::memory_order_relaxed);
  while (depth > peak &&
         !input_queue_depth_peak_.compare_exchange_weak(
             peak, depth, std::memory_order_relaxed)) {
  }
  lock.unlock();
  task_cv_.notify_one();
}

void EnginePlugin::RunEngineTaskSync(const std::function<void()>& task) {
  auto done = std::make_shared<std::promise<void>>();
  auto fut = done->get_future();

  PostEngineTask([task, done]() {
    try {
      task();
      done->set_value();
    } catch (...) {
      done->set_exception(std::current_exception());
    }
  });

  fut.get();
}

void EnginePlugin::LogBridgeTransportMetricsIfNeeded() {
  static const bool input_debug_enabled = InputDebugEnabled();
  std::lock_guard<std::mutex> lock(metrics_mutex_);
  const auto now = std::chrono::steady_clock::now();
  const auto elapsed_ms =
      std::chrono::duration_cast<std::chrono::milliseconds>(
          now - metrics_window_start_)
          .count();
  if (elapsed_ms < 1000) {
    return;
  }

  if (!input_debug_enabled) {
    pointer_events_window_.exchange(0);
    pointer_move_coalesced_window_.exchange(0);
    pointer_move_dropped_window_.exchange(0);
    input_queue_depth_peak_.exchange(0);
    state_command_bytes_window_.exchange(0);
    buffer_copy_bytes_window_.exchange(0);
    buffer_copy_time_us_window_.exchange(0);
    buffer_copy_samples_window_.exchange(0);
    readback_time_us_window_.exchange(0);
    readback_samples_window_.exchange(0);
    metrics_window_start_ = now;
    return;
  }

  const double elapsed_s = static_cast<double>(elapsed_ms) / 1000.0;
  const auto pointer_events = pointer_events_window_.exchange(0);
  const auto pointer_move_coalesced =
      pointer_move_coalesced_window_.exchange(0);
  const auto pointer_move_dropped = pointer_move_dropped_window_.exchange(0);
  const auto queue_peak = input_queue_depth_peak_.exchange(0);
  const auto state_bytes = state_command_bytes_window_.exchange(0);
  const auto copy_bytes = buffer_copy_bytes_window_.exchange(0);
  const auto copy_time_us = buffer_copy_time_us_window_.exchange(0);
  const auto copy_samples = buffer_copy_samples_window_.exchange(0);
  const auto readback_us = readback_time_us_window_.exchange(0);
  const auto readback_samples = readback_samples_window_.exchange(0);

  const double pointer_eps = pointer_events / elapsed_s;
  const double command_bytes_per_second = state_bytes / elapsed_s;
  const double copy_bytes_per_frame = readback_samples > 0
      ? static_cast<double>(copy_bytes) / static_cast<double>(readback_samples)
      : 0.0;
  const double copy_ms = copy_samples > 0
      ? (static_cast<double>(copy_time_us) / static_cast<double>(copy_samples)) /
            1000.0
      : 0.0;
  const double readback_ms = readback_samples > 0
      ? (static_cast<double>(readback_us) / static_cast<double>(readback_samples)) /
            1000.0
      : 0.0;

  std::fprintf(
      stderr,
      "[bridge.transport] pointer_eps=%.2f input_queue_depth=%llu "
      "pointer_move_coalesced=%llu pointer_move_dropped=%llu "
      "state_command_bytes_per_sec=%.2f render_readback_ms=%.3f "
      "buffer_copy_ms=%.3f buffer_copy_bytes_per_frame=%.2f\n",
      pointer_eps, static_cast<unsigned long long>(queue_peak),
      static_cast<unsigned long long>(pointer_move_coalesced),
      static_cast<unsigned long long>(pointer_move_dropped),
      command_bytes_per_second, readback_ms, copy_ms, copy_bytes_per_frame);

  metrics_window_start_ = now;
}

// ---------------------------------------------------------------------------
// Lifecycle
// ---------------------------------------------------------------------------

int64_t EnginePlugin::Init(int width, int height,
                           const std::string& assets,
                           const std::string& docs) {
  if (engine_) {
    // Already initialised — return existing texture id.
    return default_texture_id_;
  }

  const PresentationSize presentation_size =
      ClampPresentationSize(width, height);
  width = presentation_size.width;
  height = presentation_size.height;

  if (!CreateGLContext()) return -1;

  // Make context current on THIS (platform) thread to call engine_create
  // (which calls gladLoadGL and creates GL resources).
  wglMakeCurrent(gl_hdc_, gl_ctx_);

  EngineInitParams params{};
  params.viewport_width  = width;
  params.viewport_height = height;
  params.assets_path     = assets.c_str();
  params.docs_path       = docs.c_str();
  params.log_callback    = nullptr;  // Phase 5 wires up Dart log sink.

  engine_ = engine_create(&params);

  if (!engine_) {
    wglMakeCurrent(nullptr, nullptr);
    DestroyGLContext();
    return -1;
  }

  // Release context — render thread will own it from now on.
  wglMakeCurrent(nullptr, nullptr);

  auto record = std::make_unique<HostTextureRecord>();
  record->owner = this;
  AllocateBuffers(*record, width, height, /*reset_presentation=*/true);

  record->texture_variant = std::make_unique<flutter::TextureVariant>(
      flutter::PixelBufferTexture(
          [this](
              size_t w,
              size_t h) -> const FlutterDesktopPixelBuffer* {
            return CopyPixelBuffer(w, h);
          }));
  record->texture_id =
      texture_registrar_->RegisterTexture(record->texture_variant.get());
  if (record->texture_id == -1) {
    wglMakeCurrent(gl_hdc_, gl_ctx_);
    engine_destroy(engine_);
    engine_ = nullptr;
    wglMakeCurrent(nullptr, nullptr);
    DestroyGLContext();
    return -1;
  }
  default_texture_id_ = record->texture_id;
  texture_record_ = std::move(record);

  // Start render thread.
  running_.store(true);
  render_thread_ = std::thread([this] { RenderLoop(); });

  return default_texture_id_;
}

void EnginePlugin::Resize(int width, int height) {
  if (!engine_) return;
  ResizeOutputTexture(width, height);
}

bool EnginePlugin::ResizeOutputTexture(int width, int height) {
  if (!engine_ || width <= 0 || height <= 0) {
    return false;
  }

  const PresentationSize presentation_size =
      ClampPresentationSize(width, height);
  width = presentation_size.width;
  height = presentation_size.height;

  EngineStatus status = ENGINE_STATUS_OK;
  try {
    RunEngineTaskSync([this, width, height, &status]() {
      status = engine_
          ? engine_resize(engine_, width, height)
          : ENGINE_STATUS_INVALID_HANDLE;
      if (status == ENGINE_STATUS_OK) {
        std::lock_guard<std::mutex> lock(buffer_mutex_);
        HostTextureRecord* record = GetTextureRecordLocked();
        if (record) {
          // Keep the old presentation buffer valid until the next rendered
          // frame copies matching-size pixels into pres_buf.
          AllocateBuffers(
              *record, width, height, /*reset_presentation=*/false);
        }
      }
    });
  } catch (...) {
    return false;
  }

  if (status != ENGINE_STATUS_OK) {
    return false;
  }

  task_cv_.notify_one();
  return true;
}

void EnginePlugin::Shutdown() {
  if (!engine_) return;

  running_.store(false);
  buffer_cv_.notify_all();
  task_cv_.notify_all();
  input_cv_.notify_all();
  if (render_thread_.joinable()) render_thread_.join();

  // engine_destroy must be called with the context current.
  wglMakeCurrent(gl_hdc_, gl_ctx_);
  engine_destroy(engine_);
  engine_ = nullptr;
  wglMakeCurrent(nullptr, nullptr);

  {
    std::unique_lock<std::mutex> lock(buffer_mutex_);
    buffer_cv_.wait(lock, [this] {
      return AllPresentationReadersReleasedLocked();
    });
  }
  if (texture_record_) {
    if (texture_record_->texture_id != -1) {
      texture_registrar_->UnregisterTexture(texture_record_->texture_id);
      texture_record_->texture_id = -1;
    }
    texture_record_->texture_variant.reset();
    texture_record_.reset();
  }
  default_texture_id_ = -1;

  DestroyGLContext();
}

// ---------------------------------------------------------------------------
// Render loop (runs on dedicated thread)
// ---------------------------------------------------------------------------

void EnginePlugin::RenderLoop() {
  wglMakeCurrent(gl_hdc_, gl_ctx_);

  using clock    = std::chrono::steady_clock;
  using ms16     = std::chrono::duration<int, std::ratio<1, 60>>;  // ~16.67 ms
  auto next_tick = clock::now();

  while (running_.load()) {
    DrainEngineTasks();
    DrainInputEvents();

    int64_t texture_to_mark = -1;
    {
      std::unique_lock<std::mutex> lock(buffer_mutex_);
      if (!running_.load()) {
        break;
      }
      texture_record_rendering_ = true;

      HostTextureRecord* record = GetTextureRecordLocked();
      if (record && record->active && !record->back_buf.empty()) {
        EngineFrameInfo frame = engine_render_frame(
            engine_,
            record->dirty ? 0u : frame_id_,
            record->back_buf.data(),
            0);
        if (frame.rendered) {
          readback_time_us_window_.fetch_add(
              frame.readback_time_us,
              std::memory_order_relaxed);
          readback_samples_window_.fetch_add(1, std::memory_order_relaxed);

          buffer_cv_.wait(lock, [record, this] {
            return record->pres_buf_readers == 0 || !running_.load();
          });
          if (!running_.load()) {
            texture_record_rendering_ = false;
            lock.unlock();
            buffer_cv_.notify_all();
            break;
          }

          if (record->pres_buf.size() != record->back_buf.size()) {
            record->pres_buf.resize(record->back_buf.size());
          }

          const auto copy_start = std::chrono::steady_clock::now();
          std::memcpy(
              record->pres_buf.data(),
              record->back_buf.data(),
              record->back_buf.size());
          const auto copy_end = std::chrono::steady_clock::now();
          buffer_copy_bytes_window_.fetch_add(
              record->back_buf.size(),
              std::memory_order_relaxed);
          buffer_copy_time_us_window_.fetch_add(
              static_cast<uint64_t>(
                  std::chrono::duration_cast<std::chrono::microseconds>(
                      copy_end - copy_start)
                      .count()),
              std::memory_order_relaxed);
          buffer_copy_samples_window_.fetch_add(1, std::memory_order_relaxed);
          record->presented_width = record->width;
          record->presented_height = record->height;
          record->buf_ready = true;
          record->dirty = false;
          texture_to_mark = record->texture_id;
        }
      }

      texture_record_rendering_ = false;
      lock.unlock();
      buffer_cv_.notify_all();
    }
    ++frame_id_;

    if (texture_to_mark != -1) {
      texture_registrar_->MarkTextureFrameAvailable(texture_to_mark);
    }

    // Do we really need 60fps throttle?
    next_tick += std::chrono::duration_cast<clock::duration>(ms16{1});
    std::unique_lock<std::mutex> wait_lock(task_mutex_);
    task_cv_.wait_until(wait_lock, next_tick, [this] {
      return !pending_tasks_.empty() || !running_.load();
    });

    LogBridgeTransportMetricsIfNeeded();
  }

  wglMakeCurrent(nullptr, nullptr);
}

// ---------------------------------------------------------------------------
// PixelBufferTexture callback (Flutter raster thread)
// ---------------------------------------------------------------------------

const FlutterDesktopPixelBuffer* EnginePlugin::CopyPixelBuffer(
    size_t /*width*/,
    size_t /*height*/) {
  std::lock_guard<std::mutex> lock(buffer_mutex_);
  HostTextureRecord* record = GetTextureRecordLocked();
  if (!record ||
      !record->active ||
      !record->buf_ready ||
      record->pres_buf.empty() ||
      record->presented_width <= 0 ||
      record->presented_height <= 0) {
    return nullptr;
  }

  ++record->pres_buf_readers;
  record->desktop_pixel_buffer.buffer = record->pres_buf.data();
  record->desktop_pixel_buffer.width =
      static_cast<size_t>(record->presented_width);
  record->desktop_pixel_buffer.height =
      static_cast<size_t>(record->presented_height);
  record->desktop_pixel_buffer.release_callback = [](void* release_context) {
    auto* record = static_cast<HostTextureRecord*>(release_context);
    EnginePlugin* plugin = record->owner;
    {
      std::lock_guard<std::mutex> lock(plugin->buffer_mutex_);
      if (record->pres_buf_readers > 0) {
        --record->pres_buf_readers;
      }
    }
    plugin->buffer_cv_.notify_all();
  };
  record->desktop_pixel_buffer.release_context = record;

  return &record->desktop_pixel_buffer;
}

// ---------------------------------------------------------------------------
// Method channel — lifecycle
// ---------------------------------------------------------------------------

void EnginePlugin::HandleLifecycleCall(
    const flutter::MethodCall<flutter::EncodableValue>& call,
    std::unique_ptr<flutter::MethodResult<flutter::EncodableValue>> result) {
  const auto& name = call.method_name();

  if (name == "init") {
    const auto* args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) { result->Error("BAD_ARGS", "init expects a map"); return; }

    int  w      = GetArg<int>(*args, "width",      800);
    int  h      = GetArg<int>(*args, "height",     600);

    std::string assets = GetArg<std::string>(*args, "assetsPath", "assets/");
    std::string docs   = GetArg<std::string>(*args, "docsPath",   "");

    int64_t tid = Init(w, h, assets, docs);
    if (tid == -1) {
      result->Error("INIT_FAILED", "engine_create failed");
    } else {
      result->Success(flutter::EncodableValue(tid));
    }

  } else if (name == "resize") {
    const auto* args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) { result->Error("BAD_ARGS", "resize expects a map"); return; }
    if (!engine_) { result->Error("RESIZE_FAILED", "missing engine instance"); return; }
    const int width = GetArg<int>(*args, "width", 0);
    const int height = GetArg<int>(*args, "height", 0);
    if (!ResizeOutputTexture(width, height)) {
      const auto detail = ReadEngineLastError();
      result->Error(
          "RESIZE_FAILED",
          detail.empty() ? "resize failed" : detail);
      return;
    }
    result->Success(flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK)));

  } else if (name == "createProject") {
    const auto* args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) { result->Error("BAD_ARGS", "createProject expects a map"); return; }
    if (!engine_) { result->Error("CREATE_PROJECT_FAILED", "missing engine instance"); return; }

    EngineCompositionSettingsParams params{};
    std::string parse_error;
    if (!ParseCompositionSettingsParams(
            *args,
            "createProject",
            &params,
            &parse_error,
            false)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    EngineProjectSnapshot snapshot = engine_project_snapshot_defaults_v1();
    std::vector<EngineCompositionSummary> compositions;
    try {
      RunEngineTaskSync([this, &params, &status, &snapshot, &compositions]() {
        if (!engine_) {
          status = ENGINE_STATUS_INVALID_HANDLE;
          return;
        }
        status = engine_create_project(engine_, &params);
        if (status == ENGINE_STATUS_OK) {
          status = ReadProjectSnapshotFromEngine(
              engine_,
              &snapshot,
              &compositions);
        }
      });
    } catch (const std::exception& e) {
      result->Error("CREATE_PROJECT_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(
          result.get(),
          "CREATE_PROJECT_FAILED",
          "engine_create_project",
          status);
      return;
    }

    result->Success(flutter::EncodableValue(
        LifecycleProjectResult(snapshot, compositions)));

  } else if (name == "createComposition") {
    const auto* args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) { result->Error("BAD_ARGS", "createComposition expects a map"); return; }
    if (!engine_) { result->Error("CREATE_COMPOSITION_FAILED", "missing engine instance"); return; }

    EngineCompositionSettingsParams params{};
    std::string parse_error;
    if (!ParseCompositionSettingsParams(
            *args,
            "createComposition",
            &params,
            &parse_error,
            false)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    uint32_t composition_id = 0u;
    EngineProjectSnapshot snapshot = engine_project_snapshot_defaults_v1();
    std::vector<EngineCompositionSummary> compositions;
    try {
      RunEngineTaskSync([this, &params, &status, &composition_id, &snapshot, &compositions]() {
        if (!engine_) {
          status = ENGINE_STATUS_INVALID_HANDLE;
          return;
        }
        status = engine_create_composition(engine_, &params, &composition_id);
        if (status != ENGINE_STATUS_OK) {
          return;
        }
        status = ReadProjectSnapshotFromEngine(
            engine_,
            &snapshot,
            &compositions);
      });
    } catch (const std::exception& e) {
      result->Error("CREATE_COMPOSITION_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(
          result.get(),
          "CREATE_COMPOSITION_FAILED",
          "engine_create_composition",
          status);
      return;
    }
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("compositionId"),
         flutter::EncodableValue(static_cast<int64_t>(composition_id))},
        {flutter::EncodableValue("projectSnapshot"),
         flutter::EncodableValue(ProjectSnapshotMap(snapshot, compositions))},
    }));

  } else if (name == "updateCompositionSettings") {
    const auto* args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) { result->Error("BAD_ARGS", "updateCompositionSettings expects a map"); return; }
    if (!engine_) { result->Error("UPDATE_COMPOSITION_SETTINGS_FAILED", "missing engine instance"); return; }

    EngineCompositionSettingsParams params{};
    std::string parse_error;
    if (!ParseCompositionSettingsParams(*args, "updateCompositionSettings", &params, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, &params, &status]() {
        status = engine_
            ? engine_update_composition_settings(engine_, &params)
            : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception& e) {
      result->Error("UPDATE_COMPOSITION_SETTINGS_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(
          result.get(),
          "UPDATE_COMPOSITION_SETTINGS_FAILED",
          "engine_update_composition_settings",
          status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "setDefaultComposition") {
    const auto* args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) { result->Error("BAD_ARGS", "setDefaultComposition expects a map"); return; }
    if (!engine_) { result->Error("SET_DEFAULT_COMPOSITION_FAILED", "missing engine instance"); return; }

    uint32_t composition_id = 0u;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "setDefaultComposition", &composition_id, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    EngineProjectSnapshot snapshot = engine_project_snapshot_defaults_v1();
    std::vector<EngineCompositionSummary> compositions;
    try {
      RunEngineTaskSync([this, composition_id, &status, &snapshot, &compositions]() {
        if (!engine_) {
          status = ENGINE_STATUS_INVALID_HANDLE;
          return;
        }
        status = engine_set_default_composition(engine_, composition_id);
        if (status != ENGINE_STATUS_OK) {
          return;
        }
        status = ReadProjectSnapshotFromEngine(
            engine_,
            &snapshot,
            &compositions);
      });
    } catch (const std::exception& e) {
      result->Error("SET_DEFAULT_COMPOSITION_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(
          result.get(),
          "SET_DEFAULT_COMPOSITION_FAILED",
          "engine_set_default_composition",
          status);
      return;
    }
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("projectSnapshot"),
         flutter::EncodableValue(ProjectSnapshotMap(snapshot, compositions))},
    }));

  } else if (name == "renameComposition") {
    const auto* args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) { result->Error("BAD_ARGS", "renameComposition expects a map"); return; }
    if (!engine_) { result->Error("RENAME_COMPOSITION_FAILED", "missing engine instance"); return; }

    uint32_t composition_id = 0u;
    std::string composition_name;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "renameComposition", &composition_id, &parse_error) ||
        !ReadRequiredNonEmptyString(*args, "name", "renameComposition", &composition_name, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    EngineProjectSnapshot snapshot = engine_project_snapshot_defaults_v1();
    std::vector<EngineCompositionSummary> compositions;
    try {
      RunEngineTaskSync([this, composition_id, &composition_name, &status, &snapshot, &compositions]() {
        if (!engine_) {
          status = ENGINE_STATUS_INVALID_HANDLE;
          return;
        }
        status = engine_rename_composition(
            engine_,
            composition_id,
            composition_name.c_str());
        if (status != ENGINE_STATUS_OK) {
          return;
        }
        status = ReadProjectSnapshotFromEngine(
            engine_,
            &snapshot,
            &compositions);
      });
    } catch (const std::exception& e) {
      result->Error("RENAME_COMPOSITION_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(
          result.get(),
          "RENAME_COMPOSITION_FAILED",
          "engine_rename_composition",
          status);
      return;
    }
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("projectSnapshot"),
         flutter::EncodableValue(ProjectSnapshotMap(snapshot, compositions))},
    }));

  } else if (name == "deleteComposition") {
    const auto* args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) { result->Error("BAD_ARGS", "deleteComposition expects a map"); return; }
    if (!engine_) { result->Error("DELETE_COMPOSITION_FAILED", "missing engine instance"); return; }

    uint32_t composition_id = 0u;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "deleteComposition", &composition_id, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    EngineProjectSnapshot snapshot = engine_project_snapshot_defaults_v1();
    std::vector<EngineCompositionSummary> compositions;
    try {
      RunEngineTaskSync([this, composition_id, &status, &snapshot, &compositions]() {
        if (!engine_) {
          status = ENGINE_STATUS_INVALID_HANDLE;
          return;
        }
        status = engine_delete_composition(engine_, composition_id);
        if (status != ENGINE_STATUS_OK) {
          return;
        }
        status = ReadProjectSnapshotFromEngine(
            engine_,
            &snapshot,
            &compositions);
      });
    } catch (const std::exception& e) {
      result->Error("DELETE_COMPOSITION_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(
          result.get(),
          "DELETE_COMPOSITION_FAILED",
          "engine_delete_composition",
          status);
      return;
    }
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("projectSnapshot"),
         flutter::EncodableValue(ProjectSnapshotMap(snapshot, compositions))},
    }));

  } else if (name == "createRasterLayer") {
    const auto* args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) { result->Error("BAD_ARGS", "createRasterLayer expects a map"); return; }
    if (!engine_) { result->Error("CREATE_RASTER_LAYER_FAILED", "missing engine instance"); return; }

    EngineLayerCreateParams params{};
    std::string parse_error;
    if (!ParseLayerCreateParams(*args, "createRasterLayer", &params, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    uint32_t layer_id = 0u;
    try {
      RunEngineTaskSync([this, &params, &status, &layer_id]() {
        status = engine_
            ? engine_create_raster_layer(engine_, &params, &layer_id)
            : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception& e) {
      result->Error("CREATE_RASTER_LAYER_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(
          result.get(),
          "CREATE_RASTER_LAYER_FAILED",
          "engine_create_raster_layer",
          status);
      return;
    }
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("layerId"),
         flutter::EncodableValue(static_cast<int64_t>(layer_id))},
    }));

  } else if (name == "createCompositionLayer") {
    const auto* args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) { result->Error("BAD_ARGS", "createCompositionLayer expects a map"); return; }
    if (!engine_) { result->Error("CREATE_COMPOSITION_LAYER_FAILED", "missing engine instance"); return; }

    EngineLayerCreateParams params{};
    std::string parse_error;
    if (!ParseLayerCreateParams(*args, "createCompositionLayer", &params, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    uint32_t layer_id = 0u;
    try {
      RunEngineTaskSync([this, &params, &status, &layer_id]() {
        status = engine_
            ? engine_create_composition_layer(engine_, &params, &layer_id)
            : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception& e) {
      result->Error("CREATE_COMPOSITION_LAYER_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(
          result.get(),
          "CREATE_COMPOSITION_LAYER_FAILED",
          "engine_create_composition_layer",
          status);
      return;
    }
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("layerId"),
         flutter::EncodableValue(static_cast<int64_t>(layer_id))},
    }));

  } else if (name == "precomposeLayers") {
    const auto* args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) { result->Error("BAD_ARGS", "precomposeLayers expects a map"); return; }
    if (!engine_) { result->Error("PRECOMPOSE_LAYERS_FAILED", "missing engine instance"); return; }

    uint32_t composition_id = 0u;
    std::vector<uint32_t> layer_ids;
    uint32_t label_slot = 0u;
    std::string composition_name;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "precomposeLayers", &composition_id, &parse_error) ||
        !ReadRequiredUint32List(*args, "layerIds", "precomposeLayers", &layer_ids, &parse_error) ||
        !ReadRequiredNonEmptyString(*args, "name", "precomposeLayers", &composition_name, &parse_error) ||
        !ReadRequiredUint32AllowZero(*args, "labelSlot", "precomposeLayers", &label_slot, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    uint32_t new_composition_id = 0u;
    uint32_t new_layer_id = 0u;
    EngineProjectSnapshot snapshot = engine_project_snapshot_defaults_v1();
    std::vector<EngineCompositionSummary> compositions;
    try {
      RunEngineTaskSync([this, composition_id, &layer_ids, &composition_name, label_slot, &status, &new_composition_id, &new_layer_id, &snapshot, &compositions]() {
        if (!engine_) {
          status = ENGINE_STATUS_INVALID_HANDLE;
          return;
        }
        status = engine_precompose_layers(
            engine_,
            composition_id,
            layer_ids.data(),
            static_cast<uint32_t>(layer_ids.size()),
            composition_name.c_str(),
            label_slot,
            &new_composition_id,
            &new_layer_id);
        if (status != ENGINE_STATUS_OK) {
          return;
        }
        status = ReadProjectSnapshotFromEngine(
            engine_,
            &snapshot,
            &compositions);
      });
    } catch (const std::exception& e) {
      result->Error("PRECOMPOSE_LAYERS_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(
          result.get(),
          "PRECOMPOSE_LAYERS_FAILED",
          "engine_precompose_layers",
          status);
      return;
    }
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("compositionId"),
         flutter::EncodableValue(static_cast<int64_t>(new_composition_id))},
        {flutter::EncodableValue("layerId"),
         flutter::EncodableValue(static_cast<int64_t>(new_layer_id))},
        {flutter::EncodableValue("projectSnapshot"),
         flutter::EncodableValue(ProjectSnapshotMap(snapshot, compositions))},
    }));

  } else if (name == "setActiveComposition") {
    const auto* args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) { result->Error("BAD_ARGS", "setActiveComposition expects a map"); return; }
    if (!engine_) { result->Error("SET_ACTIVE_COMPOSITION_FAILED", "missing engine instance"); return; }

    uint32_t composition_id = 0u;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "setActiveComposition", &composition_id, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    EngineProjectSnapshot snapshot = engine_project_snapshot_defaults_v1();
    std::vector<EngineCompositionSummary> compositions;
    try {
      RunEngineTaskSync([this, composition_id, &status, &snapshot, &compositions]() {
        if (!engine_) {
          status = ENGINE_STATUS_INVALID_HANDLE;
          return;
        }
        status = engine_set_active_composition(engine_, composition_id);
        if (status != ENGINE_STATUS_OK) {
          return;
        }
        status = ReadProjectSnapshotFromEngine(
            engine_,
            &snapshot,
            &compositions);
      });
    } catch (const std::exception& e) {
      result->Error("SET_ACTIVE_COMPOSITION_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(
          result.get(),
          "SET_ACTIVE_COMPOSITION_FAILED",
          "engine_set_active_composition",
          status);
      return;
    }
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("projectSnapshot"),
         flutter::EncodableValue(ProjectSnapshotMap(snapshot, compositions))},
    }));

  } else if (name == "setActiveLayer") {
    const auto* args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) { result->Error("BAD_ARGS", "setActiveLayer expects a map"); return; }
    if (!engine_) { result->Error("SET_ACTIVE_LAYER_FAILED", "missing engine instance"); return; }

    uint32_t composition_id = 0u;
    uint32_t layer_id = 0u;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "setActiveLayer", &composition_id, &parse_error) ||
        !ReadRequiredUint32AllowZero(*args, "layerId", "setActiveLayer", &layer_id, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, composition_id, layer_id, &status]() {
        status = engine_
            ? engine_set_active_layer(engine_, composition_id, layer_id)
            : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception& e) {
      result->Error("SET_ACTIVE_LAYER_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(
          result.get(),
          "SET_ACTIVE_LAYER_FAILED",
          "engine_set_active_layer",
          status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "setActiveFrame") {
    const auto* args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) { result->Error("BAD_ARGS", "setActiveFrame expects a map"); return; }
    if (!engine_) { result->Error("SET_ACTIVE_FRAME_FAILED", "missing engine instance"); return; }

    uint32_t composition_id = 0u;
    int64_t frame_index = 0;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "setActiveFrame", &composition_id, &parse_error) ||
        !ReadRequiredInt64AllowZero(*args, "frameIndex", "setActiveFrame", &frame_index, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, composition_id, frame_index, &status]() {
        status = engine_
            ? engine_set_active_frame(engine_, composition_id, frame_index)
            : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception& e) {
      result->Error("SET_ACTIVE_FRAME_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(
          result.get(),
          "SET_ACTIVE_FRAME_FAILED",
          "engine_set_active_frame",
          status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "createBlankFrame" ||
             name == "duplicateDrawing" ||
             name == "duplicateLinkedDrawing" ||
             name == "insertHoldFrame" ||
             name == "clearExposure") {
    const auto* args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) { result->Error("BAD_ARGS", std::string(name) + " expects a map"); return; }
    if (!engine_) { result->Error("FRAME_COMMAND_FAILED", "missing engine instance"); return; }

    uint32_t composition_id = 0u;
    uint32_t layer_id = 0u;
    int64_t frame_index = 0;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", name.c_str(), &composition_id, &parse_error) ||
        !ReadRequiredUint32(*args, "layerId", name.c_str(), &layer_id, &parse_error) ||
        !ReadRequiredInt64AllowZero(*args, "frameIndex", name.c_str(), &frame_index, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, name, composition_id, layer_id, frame_index, &status]() {
        if (!engine_) {
          status = ENGINE_STATUS_INVALID_HANDLE;
          return;
        }
        if (name == "createBlankFrame") {
          status = engine_create_blank_frame(engine_, composition_id, layer_id, frame_index);
        } else if (name == "duplicateDrawing") {
          status = engine_duplicate_drawing(engine_, composition_id, layer_id, frame_index);
        } else if (name == "duplicateLinkedDrawing") {
          status = engine_duplicate_linked_drawing(engine_, composition_id, layer_id, frame_index);
        } else if (name == "insertHoldFrame") {
          status = engine_insert_hold_frame(engine_, composition_id, layer_id, frame_index);
        } else {
          status = engine_clear_exposure(engine_, composition_id, layer_id, frame_index);
        }
      });
    } catch (const std::exception& e) {
      result->Error("FRAME_COMMAND_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(
          result.get(),
          "FRAME_COMMAND_FAILED",
          name.c_str(),
          status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "setOnionSkinSettings") {
    const auto* args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) { result->Error("BAD_ARGS", "setOnionSkinSettings expects a map"); return; }
    if (!engine_) { result->Error("SET_ONION_SKIN_FAILED", "missing engine instance"); return; }

    EngineOnionSkinSettingsParams params =
        engine_onion_skin_settings_defaults_v1();
    std::string parse_error;
    if (!ParseOnionSkinSettingsParams(
            *args,
            "setOnionSkinSettings",
            &params,
            &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, params, &status]() {
        status = engine_
            ? engine_set_onion_skin_settings(engine_, &params)
            : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception& e) {
      result->Error("SET_ONION_SKIN_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(
          result.get(),
          "SET_ONION_SKIN_FAILED",
          "engine_set_onion_skin_settings",
          status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "setPaintLayerExposureOptions") {
    const auto* args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) { result->Error("BAD_ARGS", "setPaintLayerExposureOptions expects a map"); return; }
    if (!engine_) { result->Error("SET_EXPOSURE_OPTIONS_FAILED", "missing engine instance"); return; }

    EnginePaintLayerExposureOptionsParams params =
        engine_paint_layer_exposure_options_defaults_v1();
    std::string parse_error;
    if (!ParsePaintLayerExposureOptionsParams(
            *args,
            "setPaintLayerExposureOptions",
            &params,
            &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, params, &status]() {
        status = engine_set_paint_layer_exposure_options(engine_, &params);
      });
    } catch (const std::exception& e) {
      result->Error("SET_EXPOSURE_OPTIONS_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(
          result.get(),
          "SET_EXPOSURE_OPTIONS_FAILED",
          "engine_set_paint_layer_exposure_options",
          status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "getCompositionLayers") {
    const auto* args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) { result->Error("BAD_ARGS", "getCompositionLayers expects a map"); return; }
    if (!engine_) { result->Error("COMPOSITION_LAYERS_FAILED", "missing engine instance"); return; }

    uint32_t composition_id = 0u;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "getCompositionLayers", &composition_id, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    EngineCompositionLayerList list = engine_composition_layer_list_defaults_v1();
    std::vector<EngineLayerSummary> layers;
    try {
      RunEngineTaskSync([this, composition_id, &status, &list, &layers]() {
        status = ReadCompositionLayersFromEngine(
            engine_,
            composition_id,
            &list,
            &layers);
      });
    } catch (const std::exception& e) {
      result->Error("COMPOSITION_LAYERS_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(
          result.get(),
          "COMPOSITION_LAYERS_FAILED",
          "engine_get_composition_layers",
          status);
      return;
    }
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("compositionLayerList"),
         flutter::EncodableValue(CompositionLayerListMap(list, layers))},
    }));

  } else if (name == "getCompositionTimeline") {
    const auto* args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) { result->Error("BAD_ARGS", "getCompositionTimeline expects a map"); return; }
    if (!engine_) { result->Error("COMPOSITION_TIMELINE_FAILED", "missing engine instance"); return; }

    uint32_t composition_id = 0u;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "getCompositionTimeline", &composition_id, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    EngineCompositionTimeline timeline = engine_composition_timeline_defaults_v1();
    std::vector<EngineRasterLayerTimeline> layers;
    std::vector<EngineExposureSpanSummary> exposures;
    try {
      RunEngineTaskSync([this, composition_id, &status, &timeline, &layers, &exposures]() {
        status = ReadCompositionTimelineFromEngine(
            engine_,
            composition_id,
            &timeline,
            &layers,
            &exposures);
      });
    } catch (const std::exception& e) {
      result->Error("COMPOSITION_TIMELINE_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(
          result.get(),
          "COMPOSITION_TIMELINE_FAILED",
          "engine_get_composition_timeline",
          status);
      return;
    }
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("compositionTimeline"),
         flutter::EncodableValue(CompositionTimelineMap(timeline, layers, exposures))},
    }));

  } else if (name == "renameLayer") {
    const auto* args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) { result->Error("BAD_ARGS", "renameLayer expects a map"); return; }
    if (!engine_) { result->Error("RENAME_LAYER_FAILED", "missing engine instance"); return; }

    uint32_t composition_id = 0u;
    uint32_t layer_id = 0u;
    std::string layer_name;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "renameLayer", &composition_id, &parse_error) ||
        !ReadRequiredUint32(*args, "layerId", "renameLayer", &layer_id, &parse_error) ||
        !ReadRequiredNonEmptyString(*args, "name", "renameLayer", &layer_name, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, composition_id, layer_id, &layer_name, &status]() {
        status = engine_
            ? engine_rename_layer(engine_, composition_id, layer_id, layer_name.c_str())
            : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception& e) {
      result->Error("RENAME_LAYER_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(
          result.get(),
          "RENAME_LAYER_FAILED",
          "engine_rename_layer",
          status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "setLayerLabelSlot") {
    const auto* args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) { result->Error("BAD_ARGS", "setLayerLabelSlot expects a map"); return; }
    if (!engine_) { result->Error("SET_LAYER_LABEL_SLOT_FAILED", "missing engine instance"); return; }

    uint32_t composition_id = 0u;
    uint32_t layer_id = 0u;
    uint32_t label_slot = 0u;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "setLayerLabelSlot", &composition_id, &parse_error) ||
        !ReadRequiredUint32(*args, "layerId", "setLayerLabelSlot", &layer_id, &parse_error) ||
        !ReadRequiredUint32AllowZero(*args, "labelSlot", "setLayerLabelSlot", &label_slot, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, composition_id, layer_id, label_slot, &status]() {
        status = engine_
            ? engine_set_layer_label_slot(engine_, composition_id, layer_id, label_slot)
            : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception& e) {
      result->Error("SET_LAYER_LABEL_SLOT_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(
          result.get(),
          "SET_LAYER_LABEL_SLOT_FAILED",
          "engine_set_layer_label_slot",
          status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "setLayerVisible") {
    const auto* args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) { result->Error("BAD_ARGS", "setLayerVisible expects a map"); return; }
    if (!engine_) { result->Error("SET_LAYER_VISIBLE_FAILED", "missing engine instance"); return; }

    uint32_t composition_id = 0u;
    uint32_t layer_id = 0u;
    bool visible = false;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "setLayerVisible", &composition_id, &parse_error) ||
        !ReadRequiredUint32(*args, "layerId", "setLayerVisible", &layer_id, &parse_error) ||
        !ReadRequiredBool(*args, "visible", "setLayerVisible", &visible, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, composition_id, layer_id, visible, &status]() {
        status = engine_
            ? engine_set_layer_visible(engine_, composition_id, layer_id, visible ? 1u : 0u)
            : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception& e) {
      result->Error("SET_LAYER_VISIBLE_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(
          result.get(),
          "SET_LAYER_VISIBLE_FAILED",
          "engine_set_layer_visible",
          status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "setRasterExposureFrameRange") {
    const auto* args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) { result->Error("BAD_ARGS", "setRasterExposureFrameRange expects a map"); return; }
    if (!engine_) { result->Error("SET_EXPOSURE_RANGE_FAILED", "missing engine instance"); return; }

    EngineExposureFrameRangeParams params =
        engine_exposure_frame_range_params_defaults_v1();
    std::string parse_error;
    if (!ParseExposureFrameRangeParams(
            *args,
            "setRasterExposureFrameRange",
            &params,
            &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, params, &status]() {
        status = engine_
            ? engine_set_raster_exposure_frame_range(engine_, &params)
            : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception& e) {
      result->Error("SET_EXPOSURE_RANGE_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(
          result.get(),
          "SET_EXPOSURE_RANGE_FAILED",
          "engine_set_raster_exposure_frame_range",
          status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "setLayerFrameRange") {
    const auto* args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) { result->Error("BAD_ARGS", "setLayerFrameRange expects a map"); return; }
    if (!engine_) { result->Error("SET_LAYER_FRAME_RANGE_FAILED", "missing engine instance"); return; }

    EngineLayerFrameRangeParams params =
        engine_layer_frame_range_params_defaults_v1();
    std::string parse_error;
    if (!ParseLayerFrameRangeParams(
            *args,
            "setLayerFrameRange",
            &params,
            &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, params, &status]() {
        status = engine_
            ? engine_set_layer_frame_range(engine_, &params)
            : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception& e) {
      result->Error("SET_LAYER_FRAME_RANGE_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(
          result.get(),
          "SET_LAYER_FRAME_RANGE_FAILED",
          "engine_set_layer_frame_range",
          status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "deleteLayer") {
    const auto* args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) { result->Error("BAD_ARGS", "deleteLayer expects a map"); return; }
    if (!engine_) { result->Error("DELETE_LAYER_FAILED", "missing engine instance"); return; }

    uint32_t composition_id = 0u;
    uint32_t layer_id = 0u;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "deleteLayer", &composition_id, &parse_error) ||
        !ReadRequiredUint32(*args, "layerId", "deleteLayer", &layer_id, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, composition_id, layer_id, &status]() {
        status = engine_
            ? engine_delete_layer(engine_, composition_id, layer_id)
            : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception& e) {
      result->Error("DELETE_LAYER_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(
          result.get(),
          "DELETE_LAYER_FAILED",
          "engine_delete_layer",
          status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "moveLayer") {
    const auto* args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) { result->Error("BAD_ARGS", "moveLayer expects a map"); return; }
    if (!engine_) { result->Error("MOVE_LAYER_FAILED", "missing engine instance"); return; }

    uint32_t composition_id = 0u;
    uint32_t layer_id = 0u;
    uint32_t before_layer_id = 0u;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "moveLayer", &composition_id, &parse_error) ||
        !ReadRequiredUint32(*args, "layerId", "moveLayer", &layer_id, &parse_error) ||
        !ReadRequiredUint32AllowZero(*args, "beforeLayerId", "moveLayer", &before_layer_id, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, composition_id, layer_id, before_layer_id, &status]() {
        status = engine_
            ? engine_move_layer(engine_, composition_id, layer_id, before_layer_id)
            : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception& e) {
      result->Error("MOVE_LAYER_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(
          result.get(),
          "MOVE_LAYER_FAILED",
          "engine_move_layer",
          status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "getProjectSnapshot") {
    if (!engine_) { result->Error("PROJECT_SNAPSHOT_FAILED", "missing engine instance"); return; }

    EngineStatus status = ENGINE_STATUS_OK;
    EngineProjectSnapshot snapshot = engine_project_snapshot_defaults_v1();
    std::vector<EngineCompositionSummary> compositions;
    try {
      RunEngineTaskSync([this, &status, &snapshot, &compositions]() {
        status = ReadProjectSnapshotFromEngine(
            engine_,
            &snapshot,
            &compositions);
      });
    } catch (const std::exception& e) {
      result->Error("PROJECT_SNAPSHOT_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(
          result.get(),
          "PROJECT_SNAPSHOT_FAILED",
          "engine_get_project_snapshot",
          status);
      return;
    }

    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("projectSnapshot"),
         flutter::EncodableValue(ProjectSnapshotMap(snapshot, compositions))},
    }));

  } else if (name == "dispose") {
    Shutdown();
    result->Success();
  } else if (name == "save") {
    const auto* args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) { result->Error("BAD_ARGS", "save expects a map"); return; }
    std::string path = GetArg<std::string>(*args, "path", "");
    if (path.empty()) {
      result->Error("BAD_ARGS", "save missing field: path");
      return;
    }
    if (!engine_) {
      result->Error("SAVE_FAILED", "missing engine instance");
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, path, &status]() {
        if (engine_) {
          status = engine_save(engine_, path.c_str());
        } else {
          status = ENGINE_STATUS_INVALID_HANDLE;
        }
      });
    } catch (const std::exception& e) {
      result->Error("SAVE_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(
          result.get(),
          "SAVE_FAILED",
          "engine_save",
          status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "load") {
    const auto* args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) { result->Error("BAD_ARGS", "load expects a map"); return; }
    std::string path = GetArg<std::string>(*args, "path", "");
    if (path.empty()) {
      result->Error("BAD_ARGS", "load missing field: path");
      return;
    }
    if (!engine_) {
      result->Error("LOAD_FAILED", "missing engine instance");
      return;
    }

    EngineProjectSnapshot snapshot = engine_project_snapshot_defaults_v1();
    std::vector<EngineCompositionSummary> compositions;
    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, path, &status, &snapshot, &compositions]() {
        if (engine_) {
          status = engine_load(engine_, path.c_str());
          if (status == ENGINE_STATUS_OK) {
            status = ReadProjectSnapshotFromEngine(
                engine_,
                &snapshot,
                &compositions);
          }
        } else {
          status = ENGINE_STATUS_INVALID_HANDLE;
        }
      });
    } catch (const std::exception& e) {
      result->Error("LOAD_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(
          result.get(),
          "LOAD_FAILED",
          "engine_load",
          status);
      return;
    }
    result->Success(flutter::EncodableValue(
        LifecycleProjectResult(snapshot, compositions)));

  } else if (name == "engineCommand") {
     
    const auto* args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) { result->Error("BAD_ARGS", "engineCommand expects a map"); return; }
    
    int type = GetArg<int>(*args, "type", -1);
    std::vector<uint8_t> payload = GetArg<std::vector<uint8_t>>(*args, "payload", {});
    state_command_bytes_window_.fetch_add(payload.size(), std::memory_order_relaxed);

    if (type != -1 && engine_) {
      EngineResponse resp{};
      try {
        RunEngineTaskSync([this, &resp, type, &payload]() {
          if (!engine_) {
            resp.statusCode = -1;
            return;
          }
          resp = engine_post_command(
              engine_,
              static_cast<EngineCommandType>(type),
              payload.empty() ? nullptr : payload.data(),
              payload.size());
        });
      } catch (const std::exception& e) {
        result->Error("ENGINE_COMMAND_FAILED", e.what());
        return;
      }

      std::vector<uint8_t> payload_bytes;
      if (resp.payload != nullptr && resp.payload_size > 0) {
        payload_bytes.assign(resp.payload, resp.payload + resp.payload_size);
      }

      flutter::EncodableMap resp_map{
          {flutter::EncodableValue("statusCode"), flutter::EncodableValue(resp.statusCode)},
          {flutter::EncodableValue("payload"), flutter::EncodableValue(payload_bytes)},
          {flutter::EncodableValue("payloadSize"), flutter::EncodableValue(static_cast<int64_t>(payload_bytes.size()))},
      };
      result->Success(flutter::EncodableValue(resp_map));

    } else {
      result->Error("BAD_ARGS", "Invalid command type or missing engine instance");
    }
  } else {
    result->NotImplemented();
  }
}

// ---------------------------------------------------------------------------
// Method channel — input
// ---------------------------------------------------------------------------

void EnginePlugin::HandleInputCall(
    const flutter::MethodCall<flutter::EncodableValue>& call,
    std::unique_ptr<flutter::MethodResult<flutter::EncodableValue>> result) {
  if (call.method_name() != "pointerBatch" || !engine_) {
    result->NotImplemented();
    return;
  }

  const auto* payload = std::get_if<std::vector<uint8_t>>(call.arguments());
  if (!payload) {
    result->Error("BAD_ARGS", "pointerBatch expects Uint8List payload");
    return;
  }

  EngineInputBatchViewV2 view{};
  const EngineStatus decode_status = engine_decode_input_batch_v2(
      payload->empty() ? nullptr : payload->data(), payload->size(), &view);
  if (decode_status != ENGINE_STATUS_OK) {
    const auto detail = ReadEngineLastError();
    result->Error(
        "BAD_INPUT_BATCH",
        detail.empty() ? "input batch decode failed" : detail);
    return;
  }

  const std::size_t event_size = static_cast<std::size_t>(view.header.event_size);
  for (std::size_t index = 0; index < view.header.event_count; ++index) {
    EnginePointerEvent event{};
    std::memcpy(
        &event,
        view.events_bytes + index * event_size,
        sizeof(event));
    EnqueueInputEvent(event);
  }
  result->Success();
}
