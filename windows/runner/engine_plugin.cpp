#include "engine_plugin.h"

#include <GL/gl.h> // WGL declarations (wglCreateContext, wglMakeCurrent, etc.)

#include <flutter/method_result_functions.h>
#include <flutter/standard_method_codec.h>

#include <algorithm>
#include <cassert>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <future>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "common/log.h"

#include "io/media/image_sequence_source.h"
#include "io/media/media_probe.h"
#include "project/frame_time.h"

// ---------------------------------------------------------------------------
// WGL extension declarations (not in standard headers)
// ---------------------------------------------------------------------------
#ifndef WGL_ARB_create_context
#define WGL_ARB_create_context 1
#define WGL_CONTEXT_MAJOR_VERSION_ARB 0x2091
#define WGL_CONTEXT_MINOR_VERSION_ARB 0x2092
#define WGL_CONTEXT_PROFILE_MASK_ARB 0x9126
#define WGL_CONTEXT_CORE_PROFILE_BIT_ARB 0x00000001
typedef HGLRC(WINAPI *PFNWGLCREATECONTEXTATTRIBSARBPROC)(HDC hDC,
                                                         HGLRC hShareContext,
                                                         const int *attribList);
#endif

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------
namespace {

constexpr uint64_t kMaxPresentationPixels = 67ull * 1024ull * 1024ull;
constexpr UINT kPresentationEventMessage = WM_APP + 0x3A7;
constexpr size_t kMaxPresentationEventQueueDepth = 8u;
constexpr size_t kMaxExportEventQueueDepth = 16u;

struct PresentationSize {
  int width = 1;
  int height = 1;
};

struct ParsedMediaExportRequest {
  uint32_t composition_id = 0u;
  std::string output_path;
  std::string container_id;
  std::string codec_id;
  std::string encoder_mode_id;
  std::string rate_control_id;
  double bitrate_mbps = 0.0;
  bool include_audio = true;
};

bool EnvEnabled(const char *name) {
#ifdef _WIN32
  char *env_value = nullptr;
  size_t env_len = 0;
  const errno_t status = _dupenv_s(&env_value, &env_len, name);
  if (status != 0 || env_value == nullptr) {
    return false;
  }
  std::string value(env_value);
  std::free(env_value);
  value.erase(
      std::remove_if(value.begin(), value.end(),
                     [](unsigned char c) { return std::isspace(c) != 0; }),
      value.end());
  if (value.size() >= 2 && ((value.front() == '"' && value.back() == '"') ||
                            (value.front() == '\'' && value.back() == '\''))) {
    value = value.substr(1, value.size() - 2);
  }
  std::transform(
      value.begin(), value.end(), value.begin(),
      [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return value == "1" || value == "true" || value == "yes" || value == "on";
#else
  return AnimationAPP::envTruthy(std::getenv(name));
#endif
}

bool InputDebugEnabled() {
  return EnvEnabled("ANIMATIONAPP_INPUT_DEBUG") ||
         EnvEnabled("ANIMATIONAPP_UNDO_DEBUG");
}

bool ViewportDebugEnabled() {
  return EnvEnabled("ANIMATIONAPP_VIEWPORT_DEBUG");
}

bool BridgeDebugEnabled() { return EnvEnabled("ANIMATIONAPP_BRIDGE_DEBUG"); }

bool BridgeTransportDebugEnabled() {
  return BridgeDebugEnabled() || InputDebugEnabled();
}

bool RenderDebugEnabled() { return EnvEnabled("ANIMATIONAPP_RENDER_DEBUG"); }

void HostEngineLog(int level, const char *fmt, ...) {
  char message[2300];
  va_list args;
  va_start(args, fmt);
  vsnprintf(message, sizeof(message), fmt, args);
  va_end(args);
  engine_log_message(level, message);
}

bool PlaybackTraceEnabled() {
  return EnvEnabled("ANIMATIONAPP_PLAYBACK_TRACE");
}

void LogPlaybackTrace(const char *fmt, ...) {
  char message[2048];
  va_list args;
  va_start(args, fmt);
  vsnprintf(message, sizeof(message), fmt, args);
  va_end(args);
  HostEngineLog(0, "%s", message);
}

void HostBridgeTransportLog(const char *fmt, ...) {
  if (!BridgeTransportDebugEnabled()) {
    return;
  }

  char message[2048];
  va_list args;
  va_start(args, fmt);
  vsnprintf(message, sizeof(message), fmt, args);
  va_end(args);

  char prefixed[2300];
  snprintf(prefixed, sizeof(prefixed), "[bridge.transport] %s", message);
  HostEngineLog(0, "%s", prefixed);
}

void HostRenderDebugLog(const char *fmt, ...) {
  if (!RenderDebugEnabled()) {
    return;
  }

  char message[2048];
  va_list args;
  va_start(args, fmt);
  vsnprintf(message, sizeof(message), fmt, args);
  va_end(args);

  char prefixed[2300];
  snprintf(prefixed, sizeof(prefixed), "[render.debug] %s", message);
  HostEngineLog(0, "%s", prefixed);
}

bool IsUndoCommandType(int type) {
  switch (static_cast<EngineCommandType>(type)) {
  case ENGINE_COMMAND_DELETE_LAYER_FOR_UNDO:
  case ENGINE_COMMAND_DELETE_COMPOSITION_FOR_UNDO:
  case ENGINE_COMMAND_RESTORE_UNDO_SNAPSHOT:
  case ENGINE_COMMAND_CREATE_BLANK_FRAME_FOR_UNDO:
  case ENGINE_COMMAND_DUPLICATE_DRAWING_FOR_UNDO:
  case ENGINE_COMMAND_INSERT_HOLD_FRAME_FOR_UNDO:
  case ENGINE_COMMAND_CLEAR_EXPOSURE_FOR_UNDO:
  case ENGINE_COMMAND_SET_RASTER_EXPOSURE_FRAME_RANGE_FOR_UNDO:
  case ENGINE_COMMAND_BATCH_EDIT_RASTER_EXPOSURES_FOR_UNDO:
  case ENGINE_COMMAND_UNDO_FRAME_CREATION:
  case ENGINE_COMMAND_REDO_FRAME_CREATION:
  case ENGINE_COMMAND_RELEASE_NATIVE_UNDO_TOKEN:
    return true;
  default:
    return false;
  }
}

int64_t SteadyNowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

PresentationSize ClampPresentationSize(int width, int height) {
  width = (std::max)(1, width);
  height = (std::max)(1, height);
  const auto pixels =
      static_cast<uint64_t>(width) * static_cast<uint64_t>(height);
  if (pixels <= kMaxPresentationPixels) {
    return {width, height};
  }

  const double scale = std::sqrt(static_cast<double>(kMaxPresentationPixels) /
                                 static_cast<double>(pixels));
  const int clamped_width =
      (std::max)(1, static_cast<int>(std::floor(width * scale)));
  const int clamped_height =
      (std::max)(1, static_cast<int>(std::floor(height * scale)));
  HostEngineLog(
      1, "[engine.resize] clamped oversized presentation %dx%d to %dx%d\n",
      width, height, clamped_width, clamped_height);
  return {clamped_width, clamped_height};
}

template <typename T>
static T GetArg(const flutter::EncodableMap &map, const char *key,
                T default_val) {
  auto it = map.find(flutter::EncodableValue(key));
  if (it == map.end())
    return default_val;
  const T *val = std::get_if<T>(&it->second);
  return val ? *val : default_val;
}

// Specialization for std::vector<uint8_t> (used for binary payloads)
template <>
std::vector<uint8_t>
GetArg<std::vector<uint8_t>>(const flutter::EncodableMap &map, const char *key,
                             std::vector<uint8_t> default_val) {
  auto it = map.find(flutter::EncodableValue(key));
  if (it == map.end())
    return default_val;
  const std::vector<uint8_t> *val =
      std::get_if<std::vector<uint8_t>>(&it->second);
  return val ? *val : default_val;
}

static std::string ReadEngineLastError() {
  size_t needed = engine_last_error_copy(nullptr, 0);
  if (needed == 0) {
    const char *raw = engine_last_error();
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

static void
FinishEngineStatusError(flutter::MethodResult<flutter::EncodableValue> *result,
                        const char *result_code, const char *engine_call,
                        EngineStatus status) {
  const auto detail = ReadEngineLastError();
  const auto fallback =
      std::string(engine_call) + " failed: " + EngineStatusMessage(status);
  result->Error(result_code, detail.empty() ? fallback : detail);
}

static flutter::EncodableValue StatusOkValue() {
  return flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK));
}

static std::string ReadHardwareCapsJson(void *engine) {
  if (!engine) {
    return std::string();
  }
  const size_t needed = engine_hardware_caps_json(engine, nullptr, 0u);
  if (needed == 0u) {
    return std::string();
  }
  std::vector<char> buffer(needed + 1u, '\0');
  engine_hardware_caps_json(engine, buffer.data(), buffer.size());
  return std::string(buffer.data());
}

static std::string ReadEffectPackageListJson(void *engine) {
  if (!engine) {
    return std::string();
  }
  const size_t needed = engine_get_effect_package_list(engine, nullptr, 0u);
  if (needed == 0u) {
    return std::string();
  }
  std::vector<char> buffer(needed + 1u, '\0');
  engine_get_effect_package_list(engine, buffer.data(), buffer.size());
  return std::string(buffer.data());
}

static std::string ReadEffectDiagnosticsJson(void *engine) {
  if (!engine) {
    return std::string();
  }
  const size_t needed = engine_get_effect_diagnostics(engine, nullptr, 0u);
  if (needed == 0u) {
    return std::string();
  }
  std::vector<char> buffer(needed + 1u, '\0');
  engine_get_effect_diagnostics(engine, buffer.data(), buffer.size());
  return std::string(buffer.data());
}

static std::string ReadLayerEffectStackJson(void *engine,
                                            uint32_t composition_id,
                                            uint32_t layer_id) {
  if (!engine) {
    return std::string();
  }
  const size_t needed = engine_get_layer_effect_stack(
      engine, composition_id, layer_id, nullptr, 0u);
  if (needed == 0u) {
    return std::string();
  }
  std::vector<char> buffer(needed + 1u, '\0');
  engine_get_layer_effect_stack(engine, composition_id, layer_id, buffer.data(),
                                buffer.size());
  return std::string(buffer.data());
}

static flutter::EncodableValue HardwareCapsProbeResultValue(
    EngineStatus status, const EngineHardwareCapsReprobeResult &probe_result,
    const std::string &capabilities_json) {
  return flutter::EncodableValue(flutter::EncodableMap{
      {flutter::EncodableValue("statusCode"),
       flutter::EncodableValue(static_cast<int>(status))},
      {flutter::EncodableValue("cacheUsed"),
       flutter::EncodableValue(probe_result.cache_used != 0u)},
      {flutter::EncodableValue("reprobed"),
       flutter::EncodableValue(probe_result.reprobed != 0u)},
      {flutter::EncodableValue("reason"),
       flutter::EncodableValue(std::string(probe_result.reason))},
      {flutter::EncodableValue("capabilitiesJson"),
       flutter::EncodableValue(capabilities_json)},
  });
}

static double
NormalizeExportProgress(const EngineMediaExportProgress &progress) {
  if (progress.total_frames <= 0) {
    return progress.state ==
                   static_cast<uint32_t>(ENGINE_MEDIA_EXPORT_STATE_COMPLETED)
               ? 1.0
               : 0.0;
  }
  const double ratio = static_cast<double>(progress.completed_frames) /
                       static_cast<double>(progress.total_frames);
  return (std::clamp)(ratio, 0.0, 1.0);
}

static flutter::EncodableValue
HardwareCapsProgressValue(const EngineHardwareCapsProgress &progress) {
  return flutter::EncodableValue(progress.value);
}

static bool ReadNumber(const flutter::EncodableValue &value, double *out) {
  if (const auto *number = std::get_if<int32_t>(&value)) {
    *out = static_cast<double>(*number);
    return true;
  }
  if (const auto *number = std::get_if<int64_t>(&value)) {
    *out = static_cast<double>(*number);
    return true;
  }
  if (const auto *number = std::get_if<double>(&value)) {
    *out = *number;
    return true;
  }
  return false;
}

static bool ReadRequiredUint32(const flutter::EncodableMap &map,
                               const char *key, const char *context,
                               uint32_t *out, std::string *error) {
  const auto it = map.find(flutter::EncodableValue(key));
  if (it == map.end()) {
    *error = std::string(context) + " missing field: " + key;
    return false;
  }

  double number = 0.0;
  if (!ReadNumber(it->second, &number) || number < 1.0 ||
      number > static_cast<double>((std::numeric_limits<uint32_t>::max)()) ||
      number != static_cast<double>(static_cast<uint32_t>(number))) {
    *error = std::string(context) + " field must be positive integer: " + key;
    return false;
  }

  *out = static_cast<uint32_t>(number);
  return true;
}

static bool ReadRequiredUint32AllowZero(const flutter::EncodableMap &map,
                                        const char *key, const char *context,
                                        uint32_t *out, std::string *error) {
  const auto it = map.find(flutter::EncodableValue(key));
  if (it == map.end()) {
    *error = std::string(context) + " missing field: " + key;
    return false;
  }

  double number = 0.0;
  if (!ReadNumber(it->second, &number) || number < 0.0 ||
      number > static_cast<double>((std::numeric_limits<uint32_t>::max)()) ||
      number != static_cast<double>(static_cast<uint32_t>(number))) {
    *error = std::string(context) + " field must be unsigned integer: " + key;
    return false;
  }

  *out = static_cast<uint32_t>(number);
  return true;
}

static bool ReadRequiredUint64AllowZero(const flutter::EncodableMap &map,
                                        const char *key, const char *context,
                                        uint64_t *out, std::string *error) {
  const auto it = map.find(flutter::EncodableValue(key));
  if (it == map.end()) {
    *error = std::string(context) + " missing field: " + key;
    return false;
  }

  double number = 0.0;
  if (!ReadNumber(it->second, &number) || number < 0.0 ||
      number > static_cast<double>((std::numeric_limits<uint64_t>::max)()) ||
      number != static_cast<double>(static_cast<uint64_t>(number))) {
    *error = std::string(context) + " field must be unsigned integer: " + key;
    return false;
  }

  *out = static_cast<uint64_t>(number);
  return true;
}

static bool ReadRequiredUint32List(const flutter::EncodableMap &map,
                                   const char *key, const char *context,
                                   std::vector<uint32_t> *out,
                                   std::string *error) {
  const auto it = map.find(flutter::EncodableValue(key));
  if (it == map.end()) {
    *error = std::string(context) + " missing field: " + key;
    return false;
  }
  const auto *values = std::get_if<flutter::EncodableList>(&it->second);
  if (!values || values->empty()) {
    *error = std::string(context) +
             " field must be a non-empty integer list: " + key;
    return false;
  }

  out->clear();
  out->reserve(values->size());
  for (const flutter::EncodableValue &value : *values) {
    double number = 0.0;
    if (!ReadNumber(value, &number) || number < 1.0 ||
        number > static_cast<double>((std::numeric_limits<uint32_t>::max)()) ||
        number != static_cast<double>(static_cast<uint32_t>(number))) {
      *error = std::string(context) +
               " list entries must be positive integers: " + key;
      return false;
    }
    out->push_back(static_cast<uint32_t>(number));
  }
  return true;
}

static bool ReadRequiredBool(const flutter::EncodableMap &map, const char *key,
                             const char *context, bool *out,
                             std::string *error) {
  const auto it = map.find(flutter::EncodableValue(key));
  if (it == map.end()) {
    *error = std::string(context) + " missing field: " + key;
    return false;
  }
  const auto *value = std::get_if<bool>(&it->second);
  if (!value) {
    *error = std::string(context) + " field must be bool: " + key;
    return false;
  }
  *out = *value;
  return true;
}

static bool ReadRequiredFloatNonNegative(const flutter::EncodableMap &map,
                                         const char *key, const char *context,
                                         float *out, std::string *error) {
  const auto it = map.find(flutter::EncodableValue(key));
  if (it == map.end()) {
    *error = std::string(context) + " missing field: " + key;
    return false;
  }
  double value = 0.0;
  if (!ReadNumber(it->second, &value) || !std::isfinite(value) || value < 0.0 ||
      value > static_cast<double>((std::numeric_limits<float>::max)())) {
    *error = std::string(context) +
             " field must be finite non-negative number: " + key;
    return false;
  }
  *out = static_cast<float>(value);
  return true;
}

static bool ReadRequiredInt64AllowZero(const flutter::EncodableMap &map,
                                       const char *key, const char *context,
                                       int64_t *out, std::string *error) {
  const auto it = map.find(flutter::EncodableValue(key));
  if (it == map.end()) {
    *error = std::string(context) + " missing field: " + key;
    return false;
  }

  if (const auto *number = std::get_if<int32_t>(&it->second)) {
    if (*number >= 0) {
      *out = static_cast<int64_t>(*number);
      return true;
    }
  }
  if (const auto *number = std::get_if<int64_t>(&it->second)) {
    if (*number >= 0) {
      *out = *number;
      return true;
    }
  }
  if (const auto *number = std::get_if<double>(&it->second)) {
    if (std::isfinite(*number) && *number >= 0.0 &&
        *number <= static_cast<double>((std::numeric_limits<int64_t>::max)()) &&
        std::floor(*number) == *number) {
      *out = static_cast<int64_t>(*number);
      return true;
    }
  }

  {
    *error =
        std::string(context) + " field must be non-negative integer: " + key;
    return false;
  }
}

static bool ReadRequiredNonEmptyString(const flutter::EncodableMap &map,
                                       const char *key, const char *context,
                                       std::string *out, std::string *error) {
  const auto it = map.find(flutter::EncodableValue(key));
  if (it == map.end()) {
    *error = std::string(context) + " missing field: " + key;
    return false;
  }
  const auto *text = std::get_if<std::string>(&it->second);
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

static bool ReadOptionalString(const flutter::EncodableMap &map,
                               const char *key, const char *context,
                               std::string *out, std::string *error) {
  if (!out) {
    if (error) {
      *error = std::string(context) + " output missing for: " + key;
    }
    return false;
  }
  const auto it = map.find(flutter::EncodableValue(key));
  if (it == map.end()) {
    out->clear();
    return true;
  }
  const auto *text = std::get_if<std::string>(&it->second);
  if (!text) {
    *error = std::string(context) + " field must be string: " + key;
    return false;
  }
  *out = *text;
  return true;
}

static bool ReadOptionalBool(const flutter::EncodableMap &map, const char *key,
                             const char *context, bool *out,
                             std::string *error) {
  if (!out) {
    if (error) {
      *error = std::string(context) + " output missing for: " + key;
    }
    return false;
  }
  const auto it = map.find(flutter::EncodableValue(key));
  if (it == map.end()) {
    return true;
  }
  const auto *value = std::get_if<bool>(&it->second);
  if (!value) {
    *error = std::string(context) + " field must be bool: " + key;
    return false;
  }
  *out = *value;
  return true;
}

static bool ReadOptionalUint32AllowZero(const flutter::EncodableMap &map,
                                        const char *key, const char *context,
                                        uint32_t *out, std::string *error) {
  if (!out) {
    if (error) {
      *error = std::string(context) + " output missing for: " + key;
    }
    return false;
  }
  const auto it = map.find(flutter::EncodableValue(key));
  if (it == map.end()) {
    *out = 0u;
    return true;
  }
  double number = 0.0;
  if (!ReadNumber(it->second, &number) || number < 0.0 ||
      number > static_cast<double>((std::numeric_limits<uint32_t>::max)()) ||
      number != static_cast<double>(static_cast<uint32_t>(number))) {
    *error = std::string(context) + " field must be unsigned integer: " + key;
    return false;
  }
  *out = static_cast<uint32_t>(number);
  return true;
}

static bool ReadRequiredStringList(const flutter::EncodableMap &map,
                                   const char *key, const char *context,
                                   std::vector<std::string> *out,
                                   std::string *error) {
  const auto it = map.find(flutter::EncodableValue(key));
  if (it == map.end()) {
    *error = std::string(context) + " missing field: " + key;
    return false;
  }
  const auto *values = std::get_if<flutter::EncodableList>(&it->second);
  if (!values) {
    *error = std::string(context) + " field must be string list: " + key;
    return false;
  }
  out->clear();
  out->reserve(values->size());
  for (const flutter::EncodableValue &value : *values) {
    const auto *text = std::get_if<std::string>(&value);
    if (!text || text->find_first_not_of(" \t\r\n") == std::string::npos) {
      *error = std::string(context) +
               " list entries must be non-empty strings: " + key;
      return false;
    }
    out->push_back(*text);
  }
  return true;
}

static flutter::EncodableMap ExportEncoderDescriptorValue(const char *id,
                                                          const char *name,
                                                          const char *family) {
  return flutter::EncodableMap{
      {flutter::EncodableValue("id"), flutter::EncodableValue(std::string(id))},
      {flutter::EncodableValue("name"),
       flutter::EncodableValue(std::string(name))},
      {flutter::EncodableValue("family"),
       flutter::EncodableValue(std::string(family))},
  };
}

static flutter::EncodableMap
ExportCapabilityValue(const char *container, const char *codec,
                      flutter::EncodableList hardware_encoders,
                      flutter::EncodableList software_encoders,
                      bool supports_audio, const char *audio_encoder_id,
                      const char *audio_encoder_name) {
  return flutter::EncodableMap{
      {flutter::EncodableValue("container"),
       flutter::EncodableValue(std::string(container))},
      {flutter::EncodableValue("codec"),
       flutter::EncodableValue(std::string(codec))},
      {flutter::EncodableValue("hardwareEncoders"),
       flutter::EncodableValue(std::move(hardware_encoders))},
      {flutter::EncodableValue("softwareEncoders"),
       flutter::EncodableValue(std::move(software_encoders))},
      {flutter::EncodableValue("supportsAudio"),
       flutter::EncodableValue(supports_audio)},
      {flutter::EncodableValue("audioEncoder"),
       supports_audio
           ? flutter::EncodableValue(ExportEncoderDescriptorValue(
                 audio_encoder_id ? audio_encoder_id : "",
                 audio_encoder_name ? audio_encoder_name : "", "software"))
           : flutter::EncodableValue()},
  };
}

static const char *MediaExportContainerId(uint32_t container) {
  switch (static_cast<EngineMediaExportContainer>(container)) {
  case ENGINE_MEDIA_EXPORT_CONTAINER_MP4:
    return "mp4";
  case ENGINE_MEDIA_EXPORT_CONTAINER_WEBM:
    return "webm";
  }
  return nullptr;
}

static const char *MediaExportCodecId(uint32_t codec) {
  switch (static_cast<EngineMediaExportCodec>(codec)) {
  case ENGINE_MEDIA_EXPORT_CODEC_H264:
    return "h264";
  case ENGINE_MEDIA_EXPORT_CODEC_AV1:
    return "av1";
  case ENGINE_MEDIA_EXPORT_CODEC_VP8:
    return "vp8";
  case ENGINE_MEDIA_EXPORT_CODEC_VP9:
    return "vp9";
  }
  return nullptr;
}

static uint32_t MediaExportContainerValue(const std::string &id) {
  if (id == "mp4") {
    return static_cast<uint32_t>(ENGINE_MEDIA_EXPORT_CONTAINER_MP4);
  }
  if (id == "webm") {
    return static_cast<uint32_t>(ENGINE_MEDIA_EXPORT_CONTAINER_WEBM);
  }
  return 0u;
}

static uint32_t MediaExportCodecValue(const std::string &id) {
  if (id == "h264") {
    return static_cast<uint32_t>(ENGINE_MEDIA_EXPORT_CODEC_H264);
  }
  if (id == "av1") {
    return static_cast<uint32_t>(ENGINE_MEDIA_EXPORT_CODEC_AV1);
  }
  if (id == "vp8") {
    return static_cast<uint32_t>(ENGINE_MEDIA_EXPORT_CODEC_VP8);
  }
  if (id == "vp9") {
    return static_cast<uint32_t>(ENGINE_MEDIA_EXPORT_CODEC_VP9);
  }
  return 0u;
}

static uint32_t MediaExportEncoderModeValue(const std::string &id) {
  if (id == "auto") {
    return static_cast<uint32_t>(ENGINE_MEDIA_EXPORT_ENCODER_MODE_AUTO);
  }
  if (id == "hardware") {
    return static_cast<uint32_t>(ENGINE_MEDIA_EXPORT_ENCODER_MODE_HARDWARE);
  }
  if (id == "software") {
    return static_cast<uint32_t>(ENGINE_MEDIA_EXPORT_ENCODER_MODE_SOFTWARE);
  }
  return 0u;
}

static uint32_t MediaExportRateControlValue(const std::string &id) {
  if (id == "cbr") {
    return static_cast<uint32_t>(ENGINE_MEDIA_EXPORT_RATE_CONTROL_CBR);
  }
  if (id == "vbr") {
    return static_cast<uint32_t>(ENGINE_MEDIA_EXPORT_RATE_CONTROL_VBR);
  }
  if (id == "cq") {
    return static_cast<uint32_t>(ENGINE_MEDIA_EXPORT_RATE_CONTROL_CQ);
  }
  return 0u;
}

static flutter::EncodableList
ExportEncoderListFromCapability(const EngineMediaExportCapability &capability,
                                bool hardware) {
  using flutter::EncodableList;
  using flutter::EncodableValue;

  EncodableList encoders;
  const uint32_t has_encoder = hardware ? capability.has_hardware_encoder
                                        : capability.has_software_encoder;
  if (has_encoder == 0u) {
    return encoders;
  }
  const char *id = hardware ? capability.hardware_encoder_id
                            : capability.software_encoder_id;
  const char *name = hardware ? capability.hardware_encoder_name
                              : capability.software_encoder_name;
  encoders.push_back(EncodableValue(ExportEncoderDescriptorValue(
      id, name, hardware ? "hardware" : "software")));
  return encoders;
}

static flutter::EncodableList MediaExportCapabilitiesValue(
    const std::vector<EngineMediaExportCapability> &entries) {
  using flutter::EncodableList;
  using flutter::EncodableValue;

  EncodableList capabilities;
  capabilities.reserve(entries.size());
  for (const EngineMediaExportCapability &entry : entries) {
    const char *container = MediaExportContainerId(entry.container);
    const char *codec = MediaExportCodecId(entry.codec);
    if (!container || !codec) {
      continue;
    }
    capabilities.push_back(EncodableValue(ExportCapabilityValue(
        container, codec, ExportEncoderListFromCapability(entry, true),
        ExportEncoderListFromCapability(entry, false),
        entry.supports_audio != 0u, entry.audio_encoder_id,
        entry.audio_encoder_name)));
  }
  return capabilities;
}

static bool ParseMediaExportRequest(const flutter::EncodableMap &map,
                                    const char *context,
                                    ParsedMediaExportRequest *out_request,
                                    std::string *error) {
  if (!out_request) {
    if (error) {
      *error = std::string(context) + " output request missing";
    }
    return false;
  }

  ParsedMediaExportRequest request{};
  if (!ReadRequiredUint32(map, "compositionId", context,
                          &request.composition_id, error) ||
      !ReadRequiredNonEmptyString(map, "outputPath", context,
                                  &request.output_path, error) ||
      !ReadRequiredNonEmptyString(map, "container", context,
                                  &request.container_id, error) ||
      !ReadRequiredNonEmptyString(map, "codec", context, &request.codec_id,
                                  error) ||
      !ReadRequiredNonEmptyString(map, "encoderMode", context,
                                  &request.encoder_mode_id, error) ||
      !ReadRequiredNonEmptyString(map, "rateControl", context,
                                  &request.rate_control_id, error)) {
    return false;
  }

  const auto bitrate_it = map.find(flutter::EncodableValue("bitrateMbps"));
  if (bitrate_it == map.end()) {
    *error = std::string(context) + " missing field: bitrateMbps";
    return false;
  }
  if (!ReadNumber(bitrate_it->second, &request.bitrate_mbps) ||
      !std::isfinite(request.bitrate_mbps) || request.bitrate_mbps <= 0.0) {
    *error = std::string(context) +
             " field must be finite positive number: bitrateMbps";
    return false;
  }
  if (!ReadRequiredBool(map, "includeAudio", context, &request.include_audio,
                        error)) {
    return false;
  }

  const bool valid_pair =
      (request.container_id == "mp4" &&
       (request.codec_id == "h264" || request.codec_id == "av1")) ||
      (request.container_id == "webm" &&
       (request.codec_id == "vp8" || request.codec_id == "vp9" ||
        request.codec_id == "av1"));
  if (!valid_pair) {
    *error = std::string(context) + " unsupported container/codec pair";
    return false;
  }

  if (request.encoder_mode_id != "auto" &&
      request.encoder_mode_id != "hardware" &&
      request.encoder_mode_id != "software") {
    *error = std::string(context) + " unsupported encoderMode";
    return false;
  }
  if (request.rate_control_id != "cbr" && request.rate_control_id != "vbr" &&
      request.rate_control_id != "cq") {
    *error = std::string(context) + " unsupported rateControl";
    return false;
  }

  *out_request = std::move(request);
  return true;
}

static bool ParseCompositionSettingsParams(
    const flutter::EncodableMap &map, const char *context,
    EngineCompositionSettingsParams *out_params, std::string *error,
    bool require_composition_id = true) {
  EngineCompositionSettingsParams params =
      engine_composition_settings_params_defaults_v1();
  if (require_composition_id &&
      !ReadRequiredUint32(map, "compositionId", context, &params.composition_id,
                          error)) {
    return false;
  }
  if (!require_composition_id) {
    params.composition_id = 0u;
  }
  if (!ReadRequiredUint32(map, "width", context, &params.width, error) ||
      !ReadRequiredUint32(map, "height", context, &params.height, error) ||
      !ReadRequiredUint32(map, "fpsNumerator", context, &params.fps_numerator,
                          error) ||
      !ReadRequiredUint32(map, "fpsDenominator", context,
                          &params.fps_denominator, error) ||
      !ReadRequiredUint32(map, "durationFrames", context,
                          &params.duration_frames, error)) {
    return false;
  }

  const auto background_it =
      map.find(flutter::EncodableValue("backgroundRgba"));
  if (background_it == map.end()) {
    *error = std::string(context) + " missing field: backgroundRgba";
    return false;
  }
  const auto *background =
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

static bool ParseLayerCreateParams(const flutter::EncodableMap &map,
                                   const char *context,
                                   EngineLayerCreateParams *out_params,
                                   std::string *error) {
  EngineLayerCreateParams params = engine_layer_create_params_defaults_v1();
  if (!ReadRequiredUint32(map, "compositionId", context, &params.composition_id,
                          error)) {
    return false;
  }
  if (!ReadRequiredUint32AllowZero(map, "sourceCompositionId", context,
                                   &params.source_composition_id, error) ||
      !ReadRequiredUint32AllowZero(map, "creationMode", context,
                                   &params.creation_mode, error) ||
      !ReadRequiredUint32AllowZero(map, "labelSlot", context,
                                   &params.label_slot, error)) {
    return false;
  }

  *out_params = params;
  return true;
}

static bool ParseSolidLayerCreateParams(const flutter::EncodableMap &map,
                                        const char *context,
                                        EngineSolidLayerCreateParams *out_params,
                                        std::string *out_name,
                                        std::string *error) {
  if (!out_name) {
    *error = std::string(context) + " parser output storage missing";
    return false;
  }
  EngineSolidLayerCreateParams params =
      engine_solid_layer_create_params_defaults_v1();
  if (!ReadRequiredUint32(map, "compositionId", context, &params.composition_id,
                          error) ||
      !ReadRequiredUint32AllowZero(map, "labelSlot", context,
                                   &params.label_slot, error)) {
    return false;
  }
  const auto rgba_it = map.find(flutter::EncodableValue("rgba"));
  if (rgba_it == map.end()) {
    *error = std::string(context) + " missing required list: rgba";
    return false;
  }
  const auto *list = std::get_if<flutter::EncodableList>(&rgba_it->second);
  if (!list || list->size() != 4u) {
    *error = std::string(context) +
             " rgba must be a list of 4 numbers [r, g, b, a]";
    return false;
  }
  for (size_t i = 0; i < 4u; ++i) {
    const auto *value = std::get_if<double>(&(*list)[i]);
    if (!value) {
      *error = std::string(context) + " rgba entries must be numbers";
      return false;
    }
    params.solid_rgba[i] = static_cast<float>(*value);
  }
  if (!ReadOptionalString(map, "name", context, out_name, error)) {
    return false;
  }
  params.name = out_name->empty() ? nullptr : out_name->c_str();
  *out_params = params;
  return true;
}

static bool ParseMediaImportFileParams(const flutter::EncodableMap &map,
                                       const char *context,
                                       EngineMediaImportFileParams *out_params,
                                       std::string *out_path,
                                       std::string *error) {
  if (!out_path) {
    *error = std::string(context) + " parser output storage missing";
    return false;
  }
  EngineMediaImportFileParams params =
      engine_media_import_file_params_defaults_v1();
  if (!ReadRequiredNonEmptyString(map, "path", context, out_path, error) ||
      !ReadOptionalUint32AllowZero(map, "compositionId", context,
                                   &params.composition_id, error)) {
    return false;
  }
  params.path = out_path->c_str();
  *out_params = params;
  return true;
}

static bool
ParseMediaImportFolderParams(const flutter::EncodableMap &map,
                             const char *context,
                             EngineMediaImportFolderParams *out_params,
                             std::string *out_folder_path, std::string *error) {
  if (!out_folder_path) {
    *error = std::string(context) + " parser output storage missing";
    return false;
  }
  EngineMediaImportFolderParams params =
      engine_media_import_folder_params_defaults_v1();
  if (!ReadRequiredNonEmptyString(map, "folderPath", context, out_folder_path,
                                  error) ||
      !ReadOptionalUint32AllowZero(map, "compositionId", context,
                                   &params.composition_id, error)) {
    return false;
  }
  params.folder_path = out_folder_path->c_str();
  *out_params = params;
  return true;
}

static bool ParseMediaImportFilesParams(
    const flutter::EncodableMap &map, const char *context,
    EngineMediaImportFilesParams *out_params,
    std::vector<std::string> *out_paths, std::string *error) {
  if (!out_paths) {
    *error = std::string(context) + " parser output storage missing";
    return false;
  }
  EngineMediaImportFilesParams params =
      engine_media_import_files_params_defaults_v1();
  const auto paths_iter = map.find(flutter::EncodableValue("paths"));
  if (paths_iter == map.end() || paths_iter->second.IsNull()) {
    *error = std::string(context) + " expects field 'paths' (string list)";
    return false;
  }
  const auto *paths_list = std::get_if<flutter::EncodableList>(&paths_iter->second);
  if (!paths_list || paths_list->empty()) {
    *error = std::string(context) + " field 'paths' must be a non-empty list";
    return false;
  }
  out_paths->clear();
  out_paths->reserve(paths_list->size());
  for (const flutter::EncodableValue &value : *paths_list) {
    const auto *str = std::get_if<std::string>(&value);
    if (!str || str->empty()) {
      *error = std::string(context) + " field 'paths' must contain only non-empty strings";
      out_paths->clear();
      return false;
    }
    out_paths->push_back(*str);
  }
  if (!ReadOptionalUint32AllowZero(map, "compositionId", context,
                                   &params.composition_id, error)) {
    return false;
  }
  params.path_count = static_cast<uint32_t>(out_paths->size());
  *out_params = params;
  return true;
}

static bool ParseImportedMediaRemoveParams(
    const flutter::EncodableMap &map, const char *context,
    EngineImportedMediaRemoveParams *out_params, std::string *out_primary_uri,
    std::string *out_sequence_pattern, std::string *error) {
  if (!out_primary_uri || !out_sequence_pattern) {
    *error = std::string(context) + " parser output storage missing";
    return false;
  }
  EngineImportedMediaRemoveParams params =
      engine_imported_media_remove_params_defaults_v1();
  if (!ReadRequiredNonEmptyString(map, "primaryUri", context, out_primary_uri,
                                  error) ||
      !ReadRequiredUint32AllowZero(map, "sourceType", context,
                                   &params.source_type, error)) {
    return false;
  }
  if (!ReadOptionalString(map, "sequencePattern", context, out_sequence_pattern,
                          error)) {
    return false;
  }
  bool match_source_type = true;
  if (!ReadOptionalBool(map, "matchSourceType", context, &match_source_type,
                        error)) {
    return false;
  }
  params.primary_uri = out_primary_uri->c_str();
  params.sequence_pattern = out_sequence_pattern->c_str();
  params.match_source_type = match_source_type ? 1u : 0u;
  *out_params = params;
  return true;
}

static bool
ParsePaintLayerImportFileParams(const flutter::EncodableMap &map,
                                const char *context,
                                EnginePaintLayerImportFileParams *out_params,
                                std::string *out_path, std::string *error) {
  if (!out_path) {
    *error = std::string(context) + " parser output storage missing";
    return false;
  }
  EnginePaintLayerImportFileParams params =
      engine_paint_layer_import_file_params_defaults_v1();
  if (!ReadRequiredNonEmptyString(map, "path", context, out_path, error) ||
      !ReadRequiredUint32(map, "compositionId", context, &params.composition_id,
                          error) ||
      !ReadRequiredInt64AllowZero(map, "startFrame", context,
                                  &params.start_frame, error) ||
      !ReadRequiredUint32AllowZero(map, "labelSlot", context,
                                   &params.label_slot, error)) {
    return false;
  }
  params.path = out_path->c_str();
  *out_params = params;
  return true;
}

static bool ParsePaintLayerImportFolderParams(
    const flutter::EncodableMap &map, const char *context,
    EnginePaintLayerImportFolderParams *out_params,
    std::string *out_folder_path, std::string *error) {
  if (!out_folder_path) {
    *error = std::string(context) + " parser output storage missing";
    return false;
  }
  EnginePaintLayerImportFolderParams params =
      engine_paint_layer_import_folder_params_defaults_v1();
  if (!ReadRequiredNonEmptyString(map, "folderPath", context, out_folder_path,
                                  error) ||
      !ReadRequiredUint32(map, "compositionId", context, &params.composition_id,
                          error) ||
      !ReadRequiredInt64AllowZero(map, "startFrame", context,
                                  &params.start_frame, error) ||
      !ReadRequiredUint32AllowZero(map, "labelSlot", context,
                                   &params.label_slot, error)) {
    return false;
  }
  params.folder_path = out_folder_path->c_str();
  *out_params = params;
  return true;
}

static bool ParseMediaLayerCreateParams(
    const flutter::EncodableMap &map, const char *context,
    EngineMediaLayerCreateParams *out_params,
    std::vector<std::string> *out_sequence_entries,
    std::vector<const char *> *out_sequence_entry_ptrs, std::string *out_name,
    std::string *out_primary_uri, std::string *out_sequence_pattern,
    std::string *error) {
  if (!out_sequence_entries || !out_sequence_entry_ptrs || !out_name ||
      !out_primary_uri || !out_sequence_pattern) {
    *error = std::string(context) + " parser output storage missing";
    return false;
  }
  EngineMediaLayerCreateParams params =
      engine_media_layer_create_params_defaults_v1();
  if (!ReadRequiredUint32(map, "compositionId", context, &params.composition_id,
                          error) ||
      !ReadRequiredUint32AllowZero(map, "labelSlot", context,
                                   &params.label_slot, error) ||
      !ReadRequiredInt64AllowZero(map, "startFrame", context,
                                  &params.start_frame, error) ||
      !ReadRequiredUint32AllowZero(map, "layerDurationFrames", context,
                                   &params.layer_duration_frames, error) ||
      !ReadRequiredUint32AllowZero(map, "sourceType", context,
                                   &params.source_type, error) ||
      !ReadRequiredUint32AllowZero(map, "timingMode", context,
                                   &params.timing_mode, error) ||
      !ReadRequiredUint32AllowZero(map, "alphaMode", context,
                                   &params.alpha_mode, error) ||
      !ReadRequiredUint32AllowZero(map, "streamIndex", context,
                                   &params.stream_index, error) ||
      !ReadRequiredUint32(map, "width", context, &params.width, error) ||
      !ReadRequiredUint32(map, "height", context, &params.height, error) ||
      !ReadRequiredUint32AllowZero(map, "sourceFpsNumerator", context,
                                   &params.source_fps_numerator, error) ||
      !ReadRequiredUint32AllowZero(map, "sourceFpsDenominator", context,
                                   &params.source_fps_denominator, error) ||
      !ReadRequiredUint32AllowZero(map, "interpretFpsNumerator", context,
                                   &params.interpret_fps_numerator, error) ||
      !ReadRequiredUint32AllowZero(map, "interpretFpsDenominator", context,
                                   &params.interpret_fps_denominator, error) ||
      !ReadRequiredUint32(map, "durationFrames", context,
                          &params.duration_frames, error) ||
      !ReadRequiredInt64AllowZero(map, "sourceInFrame", context,
                                  &params.source_in_frame, error) ||
      !ReadRequiredInt64AllowZero(map, "sourceOutFrameExclusive", context,
                                  &params.source_out_frame_exclusive, error) ||
      !ReadRequiredFloatNonNegative(map, "playbackRate", context,
                                    &params.playback_rate, error) ||
      !ReadRequiredNonEmptyString(map, "primaryUri", context, out_primary_uri,
                                  error)) {
    return false;
  }
  const auto read_double = [&](const char *key, double *out_value) -> bool {
    const auto it = map.find(flutter::EncodableValue(key));
    if (it == map.end()) {
      *error = std::string(context) + " missing field: " + key;
      return false;
    }
    double value = 0.0;
    if (!ReadNumber(it->second, &value) || !std::isfinite(value) ||
        value < 0.0) {
      *error = std::string(context) +
               " field must be finite non-negative number: " + key;
      return false;
    }
    *out_value = value;
    return true;
  };
  if (!read_double("sourceInSeconds", &params.source_in_seconds) ||
      !read_double("sourceOutSeconds", &params.source_out_seconds)) {
    return false;
  }

  const auto name_it = map.find(flutter::EncodableValue("name"));
  if (name_it != map.end()) {
    const auto *text = std::get_if<std::string>(&name_it->second);
    if (!text) {
      *error = std::string(context) + " field must be string: name";
      return false;
    }
    *out_name = *text;
  } else {
    out_name->clear();
  }
  const auto pattern_it = map.find(flutter::EncodableValue("sequencePattern"));
  if (pattern_it != map.end()) {
    const auto *text = std::get_if<std::string>(&pattern_it->second);
    if (!text) {
      *error = std::string(context) + " field must be string: sequencePattern";
      return false;
    }
    *out_sequence_pattern = *text;
  } else {
    out_sequence_pattern->clear();
  }
  if (!ReadRequiredStringList(map, "sequenceEntries", context,
                              out_sequence_entries, error)) {
    return false;
  }
  out_sequence_entry_ptrs->clear();
  out_sequence_entry_ptrs->reserve(out_sequence_entries->size());
  for (const std::string &entry : *out_sequence_entries) {
    out_sequence_entry_ptrs->push_back(entry.c_str());
  }

  const auto revision_it = map.find(flutter::EncodableValue("sourceRevision"));
  if (revision_it == map.end()) {
    *error = std::string(context) + " missing field: sourceRevision";
    return false;
  }
  double revision_value = 0.0;
  if (!ReadNumber(revision_it->second, &revision_value) ||
      revision_value < 0.0 ||
      revision_value >
          static_cast<double>((std::numeric_limits<std::uint64_t>::max)()) ||
      std::floor(revision_value) != revision_value) {
    *error = std::string(context) +
             " field must be unsigned integer: sourceRevision";
    return false;
  }
  params.source_revision = static_cast<std::uint64_t>(revision_value);
  params.primary_uri = out_primary_uri->c_str();
  params.name = out_name->c_str();
  params.sequence_pattern = out_sequence_pattern->c_str();
  params.sequence_entry_count =
      static_cast<std::uint32_t>(out_sequence_entry_ptrs->size());
  params.sequence_entries = out_sequence_entry_ptrs->empty()
                                ? nullptr
                                : out_sequence_entry_ptrs->data();
  *out_params = params;
  return true;
}

static bool
ParseAudioLayerCreateParams(const flutter::EncodableMap &map,
                            const char *context,
                            EngineAudioLayerCreateParams *out_params,
                            std::string *out_name, std::string *error) {
  if (!out_name) {
    *error = std::string(context) + " parser output storage missing";
    return false;
  }
  EngineAudioLayerCreateParams params =
      engine_audio_layer_create_params_defaults_v1();
  std::int64_t source_id = 0;
  if (!ReadRequiredUint32(map, "compositionId", context, &params.composition_id,
                          error) ||
      !ReadRequiredUint32AllowZero(map, "labelSlot", context,
                                   &params.label_slot, error) ||
      !ReadRequiredInt64AllowZero(map, "sourceId", context, &source_id,
                                  error) ||
      !ReadRequiredUint32AllowZero(map, "streamIndex", context,
                                   &params.stream_index, error) ||
      !ReadRequiredInt64AllowZero(map, "startFrame", context,
                                  &params.start_frame, error) ||
      !ReadRequiredUint32AllowZero(map, "layerDurationFrames", context,
                                   &params.layer_duration_frames, error) ||
      !ReadRequiredInt64AllowZero(map, "sourceStartSample", context,
                                  &params.source_start_sample, error) ||
      !ReadRequiredInt64AllowZero(map, "sourceLengthSamples", context,
                                  &params.source_length_samples, error)) {
    return false;
  }
  const auto read_float = [&](const char *key, float *out_value) -> bool {
    const auto it = map.find(flutter::EncodableValue(key));
    if (it == map.end()) {
      *error = std::string(context) + " missing field: " + key;
      return false;
    }
    double value = 0.0;
    if (!ReadNumber(it->second, &value) || !std::isfinite(value) ||
        value < static_cast<double>((std::numeric_limits<float>::lowest)()) ||
        value > static_cast<double>((std::numeric_limits<float>::max)())) {
      *error = std::string(context) + " field must be finite number: " + key;
      return false;
    }
    *out_value = static_cast<float>(value);
    return true;
  };
  bool muted = false;
  bool solo = false;
  if (!read_float("gain", &params.gain) || !read_float("pan", &params.pan) ||
      !ReadRequiredBool(map, "muted", context, &muted, error) ||
      !ReadRequiredBool(map, "solo", context, &solo, error)) {
    return false;
  }
  params.source_id = static_cast<std::uint64_t>(source_id);
  params.muted = muted ? 1u : 0u;
  params.solo = solo ? 1u : 0u;

  const auto name_it = map.find(flutter::EncodableValue("name"));
  if (name_it != map.end()) {
    const auto *text = std::get_if<std::string>(&name_it->second);
    if (!text) {
      *error = std::string(context) + " field must be string: name";
      return false;
    }
    *out_name = *text;
    params.name = out_name->c_str();
  } else {
    out_name->clear();
  }

  *out_params = params;
  return true;
}

static bool ParseViewportCameraContext(const flutter::EncodableMap &map,
                                       const char *context,
                                       EngineViewportCameraContext *out_context,
                                       std::string *error) {
  std::string ignored_error;
  if (!error) {
    error = &ignored_error;
  }
  if (!out_context) {
    *error = std::string(context) + " output context missing";
    return false;
  }

  EngineViewportCameraContext camera_context =
      engine_viewport_camera_context_defaults_v1();
  if (!ReadRequiredUint32(map, "viewportWidth", context,
                          &camera_context.viewport_width, error) ||
      !ReadRequiredUint32(map, "viewportHeight", context,
                          &camera_context.viewport_height, error) ||
      !ReadRequiredUint32(map, "compositionWidth", context,
                          &camera_context.composition_width, error) ||
      !ReadRequiredUint32(map, "compositionHeight", context,
                          &camera_context.composition_height, error)) {
    return false;
  }

  const auto dpr_it = map.find(flutter::EncodableValue("devicePixelRatio"));
  if (dpr_it == map.end()) {
    *error = std::string(context) + " missing field: devicePixelRatio";
    return false;
  }
  double device_pixel_ratio = 0.0;
  if (!ReadNumber(dpr_it->second, &device_pixel_ratio) ||
      !std::isfinite(device_pixel_ratio)) {
    *error =
        std::string(context) + " field must be finite number: devicePixelRatio";
    return false;
  }

  camera_context.device_pixel_ratio = static_cast<float>(device_pixel_ratio);
  camera_context.reserved0 = 0u;
  camera_context.reserved1 = 0u;
  camera_context.reserved2 = 0u;
  *out_context = camera_context;
  return true;
}

static bool ParseTransformOverlaySettings(
    const flutter::EncodableMap &map, const char *context,
    EngineTransformOverlaySettings *out_settings, std::string *error) {
  std::string ignored_error;
  if (!error) {
    error = &ignored_error;
  }
  if (!out_settings) {
    *error = std::string(context) + " output settings missing";
    return false;
  }

  EngineTransformOverlaySettings settings =
      engine_transform_overlay_settings_defaults_v1();
  bool overlay_enabled = false;
  if (!ReadRequiredBool(map, "enabled", context, &overlay_enabled, error)) {
    return false;
  }
  bool snap_enabled = false;
  bool pivot_compensation_enabled = true;
  bool maintain_aspect_ratio_enabled = false;
  if (!ReadRequiredUint32AllowZero(map, "mode", context, &settings.mode,
                                   error) ||
      !ReadRequiredUint32AllowZero(map, "activeCompositionId", context,
                                   &settings.active_composition_id, error) ||
      !ReadRequiredUint32AllowZero(map, "activeLayerId", context,
                                   &settings.active_layer_id, error) ||
      !ReadRequiredUint32AllowZero(map, "targetKind", context,
                                   &settings.target_kind, error) ||
      !ReadRequiredUint32AllowZero(map, "space", context, &settings.space,
                                   error) ||
      !ReadRequiredBool(map, "pivotCompensationEnabled", context,
                        &pivot_compensation_enabled, error) ||
      !ReadRequiredBool(map, "snapEnabled", context, &snap_enabled, error) ||
      !ReadRequiredBool(map, "maintainAspectRatioEnabled", context,
                        &maintain_aspect_ratio_enabled, error) ||
      !ReadRequiredFloatNonNegative(map, "translateSnap", context,
                                    &settings.translate_snap, error) ||
      !ReadRequiredFloatNonNegative(map, "rotateSnapDegrees", context,
                                    &settings.rotate_snap_degrees, error) ||
      !ReadRequiredFloatNonNegative(map, "scaleSnap", context,
                                    &settings.scale_snap, error)) {
    return false;
  }

  settings.enabled = overlay_enabled ? 1u : 0u;
  settings.pivot_compensation_enabled = pivot_compensation_enabled ? 1u : 0u;
  settings.snap_enabled = snap_enabled ? 1u : 0u;
  settings.maintain_aspect_ratio_enabled =
      maintain_aspect_ratio_enabled ? 1u : 0u;
  *out_settings = settings;
  return true;
}

static bool ParseTransformOverride(const flutter::EncodableMap &map,
                                   const char *context,
                                   EngineTransformOverride *out_transform,
                                   std::string *error) {
  if (!out_transform) {
    *error = std::string(context) + " output transform missing";
    return false;
  }
  EngineTransformOverride transform = engine_transform_override_defaults_v1();
  double anchor_x = 0.0;
  double anchor_y = 0.0;
  double position_x = 0.0;
  double position_y = 0.0;
  double scale_x = 1.0;
  double scale_y = 1.0;
  double rotation_radians = 0.0;
  uint32_t target_kind = static_cast<uint32_t>(ENGINE_TRANSFORM_TARGET_LAYER);
  int64_t source_instance_id = 0;
  const auto read_finite_double = [&](const char *key, double *out_value) {
    const auto it = map.find(flutter::EncodableValue(key));
    if (it == map.end()) {
      *error = std::string(context) + " missing field: " + key;
      return false;
    }
    if (!ReadNumber(it->second, out_value) || !std::isfinite(*out_value)) {
      *error = std::string(context) + " field must be finite number: " + key;
      return false;
    }
    return true;
  };
  if (!ReadRequiredUint32(map, "compositionId", context,
                          &transform.composition_id, error) ||
      !ReadRequiredUint32(map, "layerId", context, &transform.layer_id,
                          error) ||
      !ReadRequiredUint32AllowZero(map, "targetKind", context, &target_kind,
                                   error) ||
      !ReadRequiredInt64AllowZero(map, "sourceInstanceId", context,
                                  &source_instance_id, error) ||
      !read_finite_double("anchorX", &anchor_x) ||
      !read_finite_double("anchorY", &anchor_y) ||
      !read_finite_double("positionX", &position_x) ||
      !read_finite_double("positionY", &position_y) ||
      !read_finite_double("scaleX", &scale_x) ||
      !read_finite_double("scaleY", &scale_y) ||
      !read_finite_double("rotationRadians", &rotation_radians)) {
    return false;
  }
  transform.target_kind = target_kind;
  transform.source_instance_id = static_cast<uint64_t>(source_instance_id);
  transform.anchor[0] = static_cast<float>(anchor_x);
  transform.anchor[1] = static_cast<float>(anchor_y);
  transform.position[0] = static_cast<float>(position_x);
  transform.position[1] = static_cast<float>(position_y);
  transform.scale[0] = static_cast<float>(scale_x);
  transform.scale[1] = static_cast<float>(scale_y);
  transform.rotation_radians = static_cast<float>(rotation_radians);
  *out_transform = transform;
  return true;
}

static std::string BoundedCString(const char *text, std::size_t capacity) {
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

static flutter::EncodableMap
CompositionSummaryMap(const EngineCompositionSummary &summary) {
  return flutter::EncodableMap{
      {flutter::EncodableValue("id"),
       flutter::EncodableValue(static_cast<int64_t>(summary.composition_id))},
      {flutter::EncodableValue("name"),
       flutter::EncodableValue(BoundedCString(
           summary.name, ENGINE_COMPOSITION_SUMMARY_NAME_CAPACITY))},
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

static flutter::EncodableList
ImportedMediaBatchList(const EngineImportedMediaBatch &batch);

static flutter::EncodableList
MissingMediaBatchList(const EngineMissingMediaBatch &batch);

static flutter::EncodableMap
ProjectSnapshotMap(const EngineProjectSnapshot &snapshot,
                   const std::vector<EngineCompositionSummary> &compositions,
                   const EngineImportedMediaBatch &imported_media,
                   const EngineMissingMediaBatch &missing_media) {
  flutter::EncodableList composition_list;
  composition_list.reserve(compositions.size());
  for (const EngineCompositionSummary &composition : compositions) {
    composition_list.push_back(
        flutter::EncodableValue(CompositionSummaryMap(composition)));
  }
  return flutter::EncodableMap{
      {flutter::EncodableValue("defaultCompositionId"),
       flutter::EncodableValue(
           static_cast<int64_t>(snapshot.default_composition_id))},
      {flutter::EncodableValue("activeCompositionId"),
       flutter::EncodableValue(
           static_cast<int64_t>(snapshot.active_composition_id))},
      {flutter::EncodableValue("compositionCount"),
       flutter::EncodableValue(
           static_cast<int64_t>(snapshot.composition_count))},
      {flutter::EncodableValue("compositions"),
       flutter::EncodableValue(composition_list)},
      {flutter::EncodableValue("importedMedia"),
       flutter::EncodableValue(ImportedMediaBatchList(imported_media))},
      {flutter::EncodableValue("missingMediaLayers"),
       flutter::EncodableValue(MissingMediaBatchList(missing_media))},
  };
}

static flutter::EncodableMap
LayerSummaryMap(const EngineLayerSummary &summary,
                const EngineAudioLayerProperties *audio_properties = nullptr) {
  flutter::EncodableMap map{
      {flutter::EncodableValue("compositionId"),
       flutter::EncodableValue(static_cast<int64_t>(summary.composition_id))},
      {flutter::EncodableValue("id"),
       flutter::EncodableValue(static_cast<int64_t>(summary.layer_id))},
      {flutter::EncodableValue("order"),
       flutter::EncodableValue(static_cast<int64_t>(summary.order))},
      {flutter::EncodableValue("kind"),
       flutter::EncodableValue(static_cast<int64_t>(summary.kind))},
      {flutter::EncodableValue("name"),
       flutter::EncodableValue(
           BoundedCString(summary.name, ENGINE_LAYER_SUMMARY_NAME_CAPACITY))},
      {flutter::EncodableValue("labelSlot"),
       flutter::EncodableValue(static_cast<int64_t>(summary.label_slot))},
      {flutter::EncodableValue("visible"),
       flutter::EncodableValue(summary.visible != 0u)},
      {flutter::EncodableValue("audioEnabled"),
       flutter::EncodableValue(summary.audio_enabled != 0u)},
      {flutter::EncodableValue("fxCount"),
       flutter::EncodableValue(static_cast<int64_t>(summary.fx_count))},
      {flutter::EncodableValue("blendMode"),
       flutter::EncodableValue(static_cast<int64_t>(summary.blend_mode))},
      {flutter::EncodableValue("sourceCompositionId"),
       flutter::EncodableValue(
           static_cast<int64_t>(summary.source_composition_id))},
      {flutter::EncodableValue("mediaSourceType"),
       flutter::EncodableValue(
           static_cast<int64_t>(summary.media_source_type))},
      {flutter::EncodableValue("mediaWidth"),
       flutter::EncodableValue(static_cast<int64_t>(summary.media_width))},
      {flutter::EncodableValue("mediaHeight"),
       flutter::EncodableValue(static_cast<int64_t>(summary.media_height))},
      {flutter::EncodableValue("mediaDurationFrames"),
       flutter::EncodableValue(
           static_cast<int64_t>(summary.media_duration_frames))},
      {flutter::EncodableValue("mediaFpsNumerator"),
       flutter::EncodableValue(
           static_cast<int64_t>(summary.media_fps_numerator))},
      {flutter::EncodableValue("mediaFpsDenominator"),
       flutter::EncodableValue(
           static_cast<int64_t>(summary.media_fps_denominator))},
      {flutter::EncodableValue("mediaResolved"),
       flutter::EncodableValue(summary.media_resolved != 0u)},
      {flutter::EncodableValue("mediaMissing"),
       flutter::EncodableValue(summary.media_missing != 0u)},
      {flutter::EncodableValue("startFrame"),
       flutter::EncodableValue(static_cast<int64_t>(summary.start_frame))},
      {flutter::EncodableValue("endFrameExclusive"),
       flutter::EncodableValue(
           static_cast<int64_t>(summary.end_frame_exclusive))},
      {flutter::EncodableValue("positionX"),
       flutter::EncodableValue(static_cast<double>(summary.position_x))},
      {flutter::EncodableValue("positionY"),
       flutter::EncodableValue(static_cast<double>(summary.position_y))},
      {flutter::EncodableValue("scaleX"),
       flutter::EncodableValue(static_cast<double>(summary.scale_x))},
      {flutter::EncodableValue("scaleY"),
       flutter::EncodableValue(static_cast<double>(summary.scale_y))},
      {flutter::EncodableValue("rotationDegrees"),
       flutter::EncodableValue(static_cast<double>(summary.rotation_degrees))},
      {flutter::EncodableValue("anchorX"),
       flutter::EncodableValue(static_cast<double>(summary.anchor_x))},
      {flutter::EncodableValue("anchorY"),
       flutter::EncodableValue(static_cast<double>(summary.anchor_y))},
      {flutter::EncodableValue("opacity"),
       flutter::EncodableValue(static_cast<double>(summary.opacity))},
      {flutter::EncodableValue("maskCount"),
       flutter::EncodableValue(static_cast<int64_t>(summary.mask_count))},
      {flutter::EncodableValue("isMaskSource"),
       flutter::EncodableValue(summary.is_mask_source != 0u)},
      {flutter::EncodableValue("maskTargetLayerId"),
       flutter::EncodableValue(
           static_cast<int64_t>(summary.mask_target_layer_id))},
  };
  if (audio_properties) {
    map.insert_or_assign(flutter::EncodableValue("audioSourceId"),
                         flutter::EncodableValue(static_cast<int64_t>(
                             audio_properties->source_id)));
    map.insert_or_assign(flutter::EncodableValue("audioStreamIndex"),
                         flutter::EncodableValue(static_cast<int64_t>(
                             audio_properties->stream_index)));
    map.insert_or_assign(flutter::EncodableValue("audioSourceStartSample"),
                         flutter::EncodableValue(static_cast<int64_t>(
                             audio_properties->source_start_sample)));
    map.insert_or_assign(flutter::EncodableValue("audioSourceLengthSamples"),
                         flutter::EncodableValue(static_cast<int64_t>(
                             audio_properties->source_length_samples)));
    map.insert_or_assign(
        flutter::EncodableValue("audioGain"),
        flutter::EncodableValue(static_cast<double>(audio_properties->gain)));
    map.insert_or_assign(
        flutter::EncodableValue("audioPan"),
        flutter::EncodableValue(static_cast<double>(audio_properties->pan)));
    map.insert_or_assign(flutter::EncodableValue("audioMuted"),
                         flutter::EncodableValue(summary.audio_enabled == 0u));
    map.insert_or_assign(flutter::EncodableValue("audioSolo"),
                         flutter::EncodableValue(audio_properties->solo != 0u));
  }
  return map;
}

static flutter::EncodableMap
MaskSlotSummaryMap(const EngineLayerMaskSlotSummary &summary) {
  return flutter::EncodableMap{
      {flutter::EncodableValue("compositionId"),
       flutter::EncodableValue(static_cast<int64_t>(summary.composition_id))},
      {flutter::EncodableValue("targetLayerId"),
       flutter::EncodableValue(static_cast<int64_t>(summary.target_layer_id))},
      {flutter::EncodableValue("slotId"),
       flutter::EncodableValue(static_cast<int64_t>(summary.slot_id))},
      {flutter::EncodableValue("order"),
       flutter::EncodableValue(static_cast<int64_t>(summary.order))},
      {flutter::EncodableValue("sourceLayerId"),
       flutter::EncodableValue(static_cast<int64_t>(summary.source_layer_id))},
      {flutter::EncodableValue("enabled"),
       flutter::EncodableValue(summary.enabled != 0u)},
      {flutter::EncodableValue("inverted"),
       flutter::EncodableValue(summary.inverted != 0u)},
      {flutter::EncodableValue("mode"),
       flutter::EncodableValue(static_cast<int64_t>(summary.mode))},
      {flutter::EncodableValue("opacity"),
       flutter::EncodableValue(static_cast<double>(summary.opacity))},
      {flutter::EncodableValue("featherRadius"),
       flutter::EncodableValue(static_cast<double>(summary.feather_radius))},
  };
}

static flutter::EncodableMap
MaskSlotListMap(const EngineLayerMaskList &list,
                const std::vector<EngineLayerMaskSlotSummary> &slots) {
  flutter::EncodableList slot_list;
  slot_list.reserve(slots.size());
  for (const EngineLayerMaskSlotSummary &slot : slots) {
    slot_list.emplace_back(MaskSlotSummaryMap(slot));
  }
  return flutter::EncodableMap{
      {flutter::EncodableValue("compositionId"),
       flutter::EncodableValue(static_cast<int64_t>(list.composition_id))},
      {flutter::EncodableValue("targetLayerId"),
       flutter::EncodableValue(static_cast<int64_t>(list.target_layer_id))},
      {flutter::EncodableValue("slotCount"),
       flutter::EncodableValue(static_cast<int64_t>(list.slot_count))},
      {flutter::EncodableValue("slots"), flutter::EncodableValue(slot_list)},
  };
}

static flutter::EncodableMap
CompositionLayerListMap(void *engine, const EngineCompositionLayerList &list,
                        const std::vector<EngineLayerSummary> &layers) {
  flutter::EncodableList layer_list;
  layer_list.reserve(layers.size());
  for (const EngineLayerSummary &layer : layers) {
    std::optional<EngineAudioLayerProperties> audio_properties;
    if (engine &&
        layer.kind == static_cast<uint32_t>(ENGINE_LAYER_KIND_AUDIO)) {
      EngineAudioLayerProperties properties =
          engine_audio_layer_properties_defaults_v1();
      if (engine_get_audio_layer_properties(engine, layer.composition_id,
                                            layer.layer_id,
                                            &properties) == ENGINE_STATUS_OK) {
        audio_properties = properties;
      }
    }
    layer_list.push_back(flutter::EncodableValue(LayerSummaryMap(
        layer, audio_properties ? &(*audio_properties) : nullptr)));
  }
  return flutter::EncodableMap{
      {flutter::EncodableValue("compositionId"),
       flutter::EncodableValue(static_cast<int64_t>(list.composition_id))},
      {flutter::EncodableValue("activeLayerId"),
       flutter::EncodableValue(static_cast<int64_t>(list.active_layer_id))},
      {flutter::EncodableValue("layerCount"),
       flutter::EncodableValue(static_cast<int64_t>(list.layer_count))},
      {flutter::EncodableValue("layers"), flutter::EncodableValue(layer_list)},
  };
}

static flutter::EncodableMap
ImportedMediaSummaryMap(const EngineImportedMediaSummary &summary) {
  flutter::EncodableList sequence_entries;
  sequence_entries.reserve(summary.sequence_entry_count);
  for (std::uint32_t index = 0u; index < summary.sequence_entry_count;
       ++index) {
    const char *entry =
        summary.sequence_entries ? summary.sequence_entries[index] : nullptr;
    sequence_entries.push_back(
        flutter::EncodableValue(entry ? std::string(entry) : std::string()));
  }
  return flutter::EncodableMap{
      {flutter::EncodableValue("sourceType"),
       flutter::EncodableValue(static_cast<int64_t>(summary.source_type))},
      {flutter::EncodableValue("timingMode"),
       flutter::EncodableValue(static_cast<int64_t>(summary.timing_mode))},
      {flutter::EncodableValue("alphaMode"),
       flutter::EncodableValue(static_cast<int64_t>(summary.alpha_mode))},
      {flutter::EncodableValue("streamIndex"),
       flutter::EncodableValue(static_cast<int64_t>(summary.stream_index))},
      {flutter::EncodableValue("width"),
       flutter::EncodableValue(static_cast<int64_t>(summary.width))},
      {flutter::EncodableValue("height"),
       flutter::EncodableValue(static_cast<int64_t>(summary.height))},
      {flutter::EncodableValue("sourceFpsNumerator"),
       flutter::EncodableValue(
           static_cast<int64_t>(summary.source_fps_numerator))},
      {flutter::EncodableValue("sourceFpsDenominator"),
       flutter::EncodableValue(
           static_cast<int64_t>(summary.source_fps_denominator))},
      {flutter::EncodableValue("interpretFpsNumerator"),
       flutter::EncodableValue(
           static_cast<int64_t>(summary.interpret_fps_numerator))},
      {flutter::EncodableValue("interpretFpsDenominator"),
       flutter::EncodableValue(
           static_cast<int64_t>(summary.interpret_fps_denominator))},
      {flutter::EncodableValue("durationFrames"),
       flutter::EncodableValue(static_cast<int64_t>(summary.duration_frames))},
      {flutter::EncodableValue("defaultLayerDurationFrames"),
       flutter::EncodableValue(
           static_cast<int64_t>(summary.default_layer_duration_frames))},
      {flutter::EncodableValue("sourceId"),
       flutter::EncodableValue(static_cast<int64_t>(summary.source_id))},
      {flutter::EncodableValue("hasVideo"),
       flutter::EncodableValue(summary.has_video != 0u)},
      {flutter::EncodableValue("hasAudio"),
       flutter::EncodableValue(summary.has_audio != 0u)},
      {flutter::EncodableValue("canCreateMediaLayer"),
       flutter::EncodableValue(summary.can_create_media_layer != 0u)},
      {flutter::EncodableValue("canCreateAudioLayer"),
       flutter::EncodableValue(summary.can_create_audio_layer != 0u)},
      {flutter::EncodableValue("audioStreamIndex"),
       flutter::EncodableValue(
           static_cast<int64_t>(summary.audio_stream_index))},
      {flutter::EncodableValue("audioSampleRate"),
       flutter::EncodableValue(
           static_cast<int64_t>(summary.audio_sample_rate))},
      {flutter::EncodableValue("audioChannelCount"),
       flutter::EncodableValue(
           static_cast<int64_t>(summary.audio_channel_count))},
      {flutter::EncodableValue("sourceInFrame"),
       flutter::EncodableValue(static_cast<int64_t>(summary.source_in_frame))},
      {flutter::EncodableValue("sourceOutFrameExclusive"),
       flutter::EncodableValue(
           static_cast<int64_t>(summary.source_out_frame_exclusive))},
      {flutter::EncodableValue("sourceInSeconds"),
       flutter::EncodableValue(summary.source_in_seconds)},
      {flutter::EncodableValue("sourceOutSeconds"),
       flutter::EncodableValue(summary.source_out_seconds)},
      {flutter::EncodableValue("audioDurationSeconds"),
       flutter::EncodableValue(summary.audio_duration_seconds)},
      {flutter::EncodableValue("playbackRate"),
       flutter::EncodableValue(static_cast<double>(summary.playback_rate))},
      {flutter::EncodableValue("sourceRevision"),
       flutter::EncodableValue(static_cast<int64_t>(summary.source_revision))},
      {flutter::EncodableValue("primaryUri"),
       flutter::EncodableValue(summary.primary_uri
                                   ? std::string(summary.primary_uri)
                                   : std::string())},
      {flutter::EncodableValue("displayName"),
       flutter::EncodableValue(summary.display_name
                                   ? std::string(summary.display_name)
                                   : std::string())},
      {flutter::EncodableValue("sequencePattern"),
       flutter::EncodableValue(summary.sequence_pattern
                                   ? std::string(summary.sequence_pattern)
                                   : std::string())},
      {flutter::EncodableValue("sequenceEntries"),
       flutter::EncodableValue(sequence_entries)},
  };
}

static flutter::EncodableList
ImportedMediaBatchList(const EngineImportedMediaBatch &batch) {
  flutter::EncodableList items;
  items.reserve(batch.item_count);
  for (std::uint32_t index = 0u; index < batch.item_count; ++index) {
    items.push_back(
        flutter::EncodableValue(ImportedMediaSummaryMap(batch.items[index])));
  }
  return items;
}

static std::string DisplayNameFromPath(const std::string &path) {
  try {
    return std::filesystem::path(path).filename().string();
  } catch (...) {
    return path;
  }
}

static int ProbeKindValue(AnimationAPP::MediaProbeKind kind) {
  switch (kind) {
  case AnimationAPP::MediaProbeKind::StaticImage:
    return 1;
  case AnimationAPP::MediaProbeKind::ImageSequence:
    return 2;
  case AnimationAPP::MediaProbeKind::Video:
    return 3;
  case AnimationAPP::MediaProbeKind::Audio:
    return 5;
  case AnimationAPP::MediaProbeKind::Unknown:
    return 0;
  }
  return 0;
}

static flutter::EncodableMap
MediaImportProbeMap(int kind, const std::string &display_name,
                    int sequence_count, int width, int height) {
  return flutter::EncodableMap{
      {flutter::EncodableValue("kind"), flutter::EncodableValue(kind)},
      {flutter::EncodableValue("displayName"),
       flutter::EncodableValue(display_name)},
      {flutter::EncodableValue("sequenceCount"),
       flutter::EncodableValue(sequence_count)},
      {flutter::EncodableValue("width"), flutter::EncodableValue(width)},
      {flutter::EncodableValue("height"), flutter::EncodableValue(height)},
  };
}

static flutter::EncodableMap
TransformOverrideMap(const EngineTransformOverride &transform) {
  return flutter::EncodableMap{
      {flutter::EncodableValue("compositionId"),
       flutter::EncodableValue(static_cast<int64_t>(transform.composition_id))},
      {flutter::EncodableValue("layerId"),
       flutter::EncodableValue(static_cast<int64_t>(transform.layer_id))},
      {flutter::EncodableValue("targetKind"),
       flutter::EncodableValue(static_cast<int64_t>(transform.target_kind))},
      {flutter::EncodableValue("sourceInstanceId"),
       flutter::EncodableValue(
           static_cast<int64_t>(transform.source_instance_id))},
      {flutter::EncodableValue("anchorX"),
       flutter::EncodableValue(static_cast<double>(transform.anchor[0]))},
      {flutter::EncodableValue("anchorY"),
       flutter::EncodableValue(static_cast<double>(transform.anchor[1]))},
      {flutter::EncodableValue("positionX"),
       flutter::EncodableValue(static_cast<double>(transform.position[0]))},
      {flutter::EncodableValue("positionY"),
       flutter::EncodableValue(static_cast<double>(transform.position[1]))},
      {flutter::EncodableValue("scaleX"),
       flutter::EncodableValue(static_cast<double>(transform.scale[0]))},
      {flutter::EncodableValue("scaleY"),
       flutter::EncodableValue(static_cast<double>(transform.scale[1]))},
      {flutter::EncodableValue("rotationRadians"),
       flutter::EncodableValue(
           static_cast<double>(transform.rotation_radians))},
  };
}

static flutter::EncodableMap ViewportTransformPickResultMap(
    const EngineViewportTransformPickResult &result) {
  return flutter::EncodableMap{
      {flutter::EncodableValue("compositionId"),
       flutter::EncodableValue(static_cast<int64_t>(result.composition_id))},
      {flutter::EncodableValue("layerId"),
       flutter::EncodableValue(static_cast<int64_t>(result.layer_id))},
      {flutter::EncodableValue("layerKind"),
       flutter::EncodableValue(static_cast<int64_t>(result.layer_kind))},
      {flutter::EncodableValue("scope"),
       flutter::EncodableValue(static_cast<int64_t>(result.scope))},
      {flutter::EncodableValue("targetKind"),
       flutter::EncodableValue(static_cast<int64_t>(result.target_kind))},
      {flutter::EncodableValue("sourceInstanceId"),
       flutter::EncodableValue(
           static_cast<int64_t>(result.source_instance_id))},
      {flutter::EncodableValue("drawingId"),
       flutter::EncodableValue(static_cast<int64_t>(result.drawing_id))},
  };
}

static flutter::EncodableMap
MissingMediaSummaryMap(const EngineMissingMediaSummary &summary) {
  return flutter::EncodableMap{
      {flutter::EncodableValue("compositionId"),
       flutter::EncodableValue(static_cast<int64_t>(summary.composition_id))},
      {flutter::EncodableValue("layerId"),
       flutter::EncodableValue(static_cast<int64_t>(summary.layer_id))},
      {flutter::EncodableValue("layerName"),
       flutter::EncodableValue(summary.layer_name
                                   ? std::string(summary.layer_name)
                                   : std::string())},
      {flutter::EncodableValue("sourceUri"),
       flutter::EncodableValue(summary.source_uri
                                   ? std::string(summary.source_uri)
                                   : std::string())},
  };
}

static flutter::EncodableList
MissingMediaBatchList(const EngineMissingMediaBatch &batch) {
  flutter::EncodableList items;
  items.reserve(batch.item_count);
  for (std::uint32_t index = 0u; index < batch.item_count; ++index) {
    items.push_back(
        flutter::EncodableValue(MissingMediaSummaryMap(batch.items[index])));
  }
  return items;
}

static flutter::EncodableMap
ExposureSpanSummaryMap(const EngineExposureSpanSummary &summary) {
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
      {flutter::EncodableValue("isBlank"), flutter::EncodableValue(is_blank)},
  };
}

static flutter::EncodableMap RasterLayerTimelineMap(
    const EngineRasterLayerTimeline &layer,
    const std::vector<EngineExposureSpanSummary> &exposures) {
  flutter::EncodableList exposure_list;
  exposure_list.reserve(layer.exposure_count);
  const uint32_t end_index = layer.exposure_start_index + layer.exposure_count;
  for (uint32_t index = layer.exposure_start_index;
       index < end_index && index < exposures.size(); ++index) {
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
       flutter::EncodableValue(
           static_cast<int64_t>(layer.fixed_exposure_length))},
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
    const EngineCompositionTimeline &timeline,
    const std::vector<EngineRasterLayerTimeline> &layers,
    const std::vector<EngineExposureSpanSummary> &exposures,
    const std::vector<EngineAnimatedPropertyGroup> &property_groups,
    const std::vector<EngineAnimatedPropertyChannel> &property_channels,
    const std::vector<EngineAnimationKeyframeSummary> &keyframes) {
  flutter::EncodableList layer_list;
  layer_list.reserve(layers.size());
  for (const EngineRasterLayerTimeline &layer : layers) {
    layer_list.push_back(
        flutter::EncodableValue(RasterLayerTimelineMap(layer, exposures)));
  }
  flutter::EncodableList previous_tint;
  flutter::EncodableList next_tint;
  previous_tint.reserve(4);
  next_tint.reserve(4);
  for (int index = 0; index < 4; ++index) {
    previous_tint.push_back(flutter::EncodableValue(
        static_cast<double>(timeline.onion_previous_tint_rgba[index])));
    next_tint.push_back(flutter::EncodableValue(
        static_cast<double>(timeline.onion_next_tint_rgba[index])));
  }
  flutter::EncodableList property_group_list;
  property_group_list.reserve(property_groups.size());
  for (const EngineAnimatedPropertyGroup &group : property_groups) {
    const bool effect_group = group.domain == 2u;
    const uint64_t effect_instance_id = effect_group ? group.reserved0 : 0u;
    flutter::EncodableList property_channel_list;
    property_channel_list.reserve(group.channel_count);
    for (uint32_t channel_offset = 0u;
         channel_offset < group.channel_count &&
         group.channel_start_index + channel_offset < property_channels.size();
         ++channel_offset) {
      const EngineAnimatedPropertyChannel &channel =
          property_channels[group.channel_start_index + channel_offset];
      flutter::EncodableList keyframe_list;
      keyframe_list.reserve(channel.keyframe_count);
      for (uint32_t keyframe_offset = 0u;
           keyframe_offset < channel.keyframe_count &&
           channel.keyframe_start_index + keyframe_offset < keyframes.size();
           ++keyframe_offset) {
        const EngineAnimationKeyframeSummary &keyframe =
            keyframes[channel.keyframe_start_index + keyframe_offset];
        const int64_t key_time_units =
            keyframe.frame_index *
                static_cast<int64_t>(
                    AnimationAPP::FrameTime::kSubframeResolution) +
            static_cast<int64_t>(keyframe.subframe);
        flutter::EncodableMap keyframe_map{
            {flutter::EncodableValue("compositionId"),
             flutter::EncodableValue(
                 static_cast<int64_t>(keyframe.composition_id))},
            {flutter::EncodableValue("layerId"),
             flutter::EncodableValue(static_cast<int64_t>(keyframe.layer_id))},
            {flutter::EncodableValue("domain"),
             flutter::EncodableValue(static_cast<int64_t>(keyframe.domain))},
            {flutter::EncodableValue("slotIndex"),
             flutter::EncodableValue(
                 static_cast<int64_t>(keyframe.slot_index))},
            {flutter::EncodableValue("componentIndex"),
             flutter::EncodableValue(
                 static_cast<int64_t>(keyframe.component_index))},
            {flutter::EncodableValue("frameIndex"),
             flutter::EncodableValue(
                 static_cast<int64_t>(keyframe.frame_index))},
            {flutter::EncodableValue("subframe"),
             flutter::EncodableValue(static_cast<int64_t>(keyframe.subframe))},
            {flutter::EncodableValue("timeUnits"),
             flutter::EncodableValue(key_time_units)},
            {flutter::EncodableValue("value"),
             flutter::EncodableValue(static_cast<double>(keyframe.value))},
            {flutter::EncodableValue("interpolation"),
             flutter::EncodableValue(
                 static_cast<int64_t>(keyframe.interpolation))},
            {flutter::EncodableValue("inTangentMode"),
             flutter::EncodableValue(
                 static_cast<int64_t>(keyframe.in_tangent_mode))},
            {flutter::EncodableValue("outTangentMode"),
             flutter::EncodableValue(
                 static_cast<int64_t>(keyframe.out_tangent_mode))},
            {flutter::EncodableValue("inTangentSlope"),
             flutter::EncodableValue(
                 static_cast<double>(keyframe.in_tangent_slope))},
            {flutter::EncodableValue("outTangentSlope"),
             flutter::EncodableValue(
                 static_cast<double>(keyframe.out_tangent_slope))},
            {flutter::EncodableValue("inTangentFrameDelta"),
             flutter::EncodableValue(
                 static_cast<double>(keyframe.in_tangent_frame_delta))},
            {flutter::EncodableValue("outTangentFrameDelta"),
             flutter::EncodableValue(
                 static_cast<double>(keyframe.out_tangent_frame_delta))},
        };
        if (effect_group) {
          keyframe_map[flutter::EncodableValue("effectInstanceId")] =
              flutter::EncodableValue(static_cast<int64_t>(effect_instance_id));
        }
        keyframe_list.push_back(flutter::EncodableValue(std::move(keyframe_map)));
      }
      flutter::EncodableMap channel_map{
          {flutter::EncodableValue("compositionId"),
           flutter::EncodableValue(
               static_cast<int64_t>(channel.composition_id))},
          {flutter::EncodableValue("layerId"),
           flutter::EncodableValue(static_cast<int64_t>(channel.layer_id))},
          {flutter::EncodableValue("domain"),
           flutter::EncodableValue(static_cast<int64_t>(channel.domain))},
          {flutter::EncodableValue("slotIndex"),
           flutter::EncodableValue(
               static_cast<int64_t>(channel.slot_index))},
          {flutter::EncodableValue("componentIndex"),
           flutter::EncodableValue(
               static_cast<int64_t>(channel.component_index))},
          {flutter::EncodableValue("keyframeCount"),
           flutter::EncodableValue(
               static_cast<int64_t>(channel.keyframe_count))},
          {flutter::EncodableValue("keyframes"),
           flutter::EncodableValue(keyframe_list)},
      };
      if (effect_group) {
        channel_map[flutter::EncodableValue("effectInstanceId")] =
            flutter::EncodableValue(static_cast<int64_t>(effect_instance_id));
      }
      property_channel_list.push_back(
          flutter::EncodableValue(std::move(channel_map)));
    }
    flutter::EncodableMap group_map{
        {flutter::EncodableValue("compositionId"),
         flutter::EncodableValue(static_cast<int64_t>(group.composition_id))},
        {flutter::EncodableValue("layerId"),
         flutter::EncodableValue(static_cast<int64_t>(group.layer_id))},
        {flutter::EncodableValue("domain"),
         flutter::EncodableValue(static_cast<int64_t>(group.domain))},
        {flutter::EncodableValue("slotIndex"),
         flutter::EncodableValue(static_cast<int64_t>(group.slot_index))},
        {flutter::EncodableValue("channelCount"),
         flutter::EncodableValue(static_cast<int64_t>(group.channel_count))},
        {flutter::EncodableValue("channels"),
         flutter::EncodableValue(property_channel_list)},
    };
    if (effect_group) {
      group_map[flutter::EncodableValue("effectInstanceId")] =
          flutter::EncodableValue(static_cast<int64_t>(effect_instance_id));
    }
    property_group_list.push_back(flutter::EncodableValue(std::move(group_map)));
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
       flutter::EncodableValue(
           static_cast<int64_t>(timeline.raster_layer_count))},
      {flutter::EncodableValue("exposureCount"),
       flutter::EncodableValue(static_cast<int64_t>(timeline.exposure_count))},
      {flutter::EncodableValue("animatedPropertyGroupCount"),
       flutter::EncodableValue(
           static_cast<int64_t>(timeline.animated_property_group_count))},
      {flutter::EncodableValue("animatedPropertyChannelCount"),
       flutter::EncodableValue(
           static_cast<int64_t>(timeline.animated_property_channel_count))},
      {flutter::EncodableValue("keyframeCount"),
       flutter::EncodableValue(static_cast<int64_t>(timeline.keyframe_count))},
      {flutter::EncodableValue("onionEnabled"),
       flutter::EncodableValue(timeline.onion_enabled != 0u)},
      {flutter::EncodableValue("onionPreviousCount"),
       flutter::EncodableValue(
           static_cast<int64_t>(timeline.onion_previous_count))},
      {flutter::EncodableValue("onionNextCount"),
       flutter::EncodableValue(
           static_cast<int64_t>(timeline.onion_next_count))},
      {flutter::EncodableValue("onionColorMode"),
       flutter::EncodableValue(
           static_cast<int64_t>(timeline.onion_color_mode))},
      {flutter::EncodableValue("onionOpacityLevelsEnabled"),
       flutter::EncodableValue(timeline.onion_opacity_levels_enabled != 0u)},
      {flutter::EncodableValue("onionOpacityStart"),
       flutter::EncodableValue(
           static_cast<double>(timeline.onion_opacity_start))},
      {flutter::EncodableValue("onionOpacityStep"),
       flutter::EncodableValue(
           static_cast<double>(timeline.onion_opacity_step))},
      {flutter::EncodableValue("onionPreviousTintRgba"),
       flutter::EncodableValue(previous_tint)},
      {flutter::EncodableValue("onionNextTintRgba"),
       flutter::EncodableValue(next_tint)},
      {flutter::EncodableValue("onionSampling"),
       flutter::EncodableValue(static_cast<int64_t>(timeline.onion_sampling))},
      {flutter::EncodableValue("rasterLayers"),
       flutter::EncodableValue(layer_list)},
      {flutter::EncodableValue("animatedPropertyGroups"),
       flutter::EncodableValue(property_group_list)},
  };
}

static EngineStatus ReadProjectSnapshotFromEngine(
    void *engine, EngineProjectSnapshot *out_snapshot,
    std::vector<EngineCompositionSummary> *out_compositions,
    EngineImportedMediaBatch *out_imported_media,
    EngineMissingMediaBatch *out_missing_media) {
  if (!engine || !out_snapshot || !out_compositions || !out_imported_media ||
      !out_missing_media) {
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  engine_release_imported_media_batch(out_imported_media);
  engine_release_missing_media_batch(out_missing_media);
  EngineProjectSnapshot snapshot = engine_project_snapshot_defaults_v1();
  EngineStatus status =
      engine_get_project_snapshot(engine, &snapshot, nullptr, 0u);
  if (status != ENGINE_STATUS_OK) {
    return status;
  }

  std::vector<EngineCompositionSummary> compositions(
      snapshot.composition_count);
  for (EngineCompositionSummary &composition : compositions) {
    composition = engine_composition_summary_defaults_v1();
  }
  status = engine_get_project_snapshot(
      engine, &snapshot, compositions.empty() ? nullptr : compositions.data(),
      static_cast<uint32_t>(compositions.size()));
  if (status != ENGINE_STATUS_OK) {
    return status;
  }
  status = engine_get_project_imported_media(engine, out_imported_media);
  if (status != ENGINE_STATUS_OK) {
    engine_release_imported_media_batch(out_imported_media);
    return status;
  }
  status = engine_get_project_missing_media(engine, out_missing_media);
  if (status != ENGINE_STATUS_OK) {
    engine_release_imported_media_batch(out_imported_media);
    engine_release_missing_media_batch(out_missing_media);
    return status;
  }

  *out_snapshot = snapshot;
  *out_compositions = std::move(compositions);
  return ENGINE_STATUS_OK;
}

static EngineStatus
ReadCompositionLayersFromEngine(void *engine, uint32_t composition_id,
                                EngineCompositionLayerList *out_list,
                                std::vector<EngineLayerSummary> *out_layers) {
  if (!engine || !out_list || !out_layers) {
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  EngineCompositionLayerList list = engine_composition_layer_list_defaults_v1();
  EngineStatus status =
      engine_get_composition_layers(engine, composition_id, &list, nullptr, 0u);
  if (status != ENGINE_STATUS_OK) {
    return status;
  }

  std::vector<EngineLayerSummary> layers(list.layer_count);
  for (EngineLayerSummary &layer : layers) {
    layer = engine_layer_summary_defaults_v1();
  }
  status = engine_get_composition_layers(
      engine, composition_id, &list, layers.empty() ? nullptr : layers.data(),
      static_cast<uint32_t>(layers.size()));
  if (status != ENGINE_STATUS_OK) {
    return status;
  }

  *out_list = list;
  *out_layers = std::move(layers);
  return ENGINE_STATUS_OK;
}

static EngineStatus ReadCompositionTimelineFromEngine(
    void *engine, uint32_t composition_id,
    EngineCompositionTimeline *out_timeline,
    std::vector<EngineRasterLayerTimeline> *out_layers,
    std::vector<EngineExposureSpanSummary> *out_exposures,
    std::vector<EngineAnimatedPropertyGroup> *out_property_groups,
    std::vector<EngineAnimatedPropertyChannel> *out_property_channels,
    std::vector<EngineAnimationKeyframeSummary> *out_keyframes) {
  if (!engine || !out_timeline || !out_layers || !out_exposures ||
      !out_property_groups || !out_property_channels || !out_keyframes) {
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }
  EngineCompositionTimeline timeline =
      engine_composition_timeline_defaults_v1();
  EngineStatus status = engine_get_composition_timeline(
      engine, composition_id, &timeline, nullptr, 0u, nullptr, 0u, nullptr, 0u,
      nullptr, 0u, nullptr, 0u);
  if (status != ENGINE_STATUS_OK) {
    return status;
  }

  std::vector<EngineRasterLayerTimeline> layers(timeline.raster_layer_count);
  for (EngineRasterLayerTimeline &layer : layers) {
    layer = engine_raster_layer_timeline_defaults_v1();
  }
  std::vector<EngineExposureSpanSummary> exposures(timeline.exposure_count);
  for (EngineExposureSpanSummary &exposure : exposures) {
    exposure = engine_exposure_span_summary_defaults_v1();
  }
  std::vector<EngineAnimatedPropertyGroup> property_groups(
      timeline.animated_property_group_count);
  for (EngineAnimatedPropertyGroup &group : property_groups) {
    group = engine_animated_property_group_defaults_v1();
  }
  std::vector<EngineAnimatedPropertyChannel> property_channels(
      timeline.animated_property_channel_count);
  for (EngineAnimatedPropertyChannel &channel : property_channels) {
    channel = engine_animated_property_channel_defaults_v1();
  }
  std::vector<EngineAnimationKeyframeSummary> keyframes(
      timeline.keyframe_count);
  for (EngineAnimationKeyframeSummary &keyframe : keyframes) {
    keyframe = engine_animation_keyframe_summary_defaults_v1();
  }
  status = engine_get_composition_timeline(
      engine, composition_id, &timeline,
      layers.empty() ? nullptr : layers.data(),
      static_cast<uint32_t>(layers.size()),
      exposures.empty() ? nullptr : exposures.data(),
      static_cast<uint32_t>(exposures.size()),
      property_groups.empty() ? nullptr : property_groups.data(),
      static_cast<uint32_t>(property_groups.size()),
      property_channels.empty() ? nullptr : property_channels.data(),
      static_cast<uint32_t>(property_channels.size()),
      keyframes.empty() ? nullptr : keyframes.data(),
      static_cast<uint32_t>(keyframes.size()));
  if (status != ENGINE_STATUS_OK) {
    return status;
  }

  *out_timeline = timeline;
  *out_layers = std::move(layers);
  *out_exposures = std::move(exposures);
  *out_property_groups = std::move(property_groups);
  *out_property_channels = std::move(property_channels);
  *out_keyframes = std::move(keyframes);
  return ENGINE_STATUS_OK;
}

static flutter::EncodableMap LifecycleProjectResult(
    const EngineProjectSnapshot &snapshot,
    const std::vector<EngineCompositionSummary> &compositions,
    const EngineImportedMediaBatch &imported_media,
    const EngineMissingMediaBatch &missing_media) {
  return flutter::EncodableMap{
      {flutter::EncodableValue("statusCode"),
       flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
      {flutter::EncodableValue("projectSnapshot"),
       flutter::EncodableValue(ProjectSnapshotMap(
           snapshot, compositions, imported_media, missing_media))},
  };
}

} // namespace

// ---------------------------------------------------------------------------
// Static registration
// ---------------------------------------------------------------------------

/*static*/
void EnginePlugin::RegisterWithRegistrar(
    flutter::PluginRegistrarWindows *registrar) {
  auto plugin = std::make_unique<EnginePlugin>(registrar);
  registrar->AddPlugin(std::move(plugin));
}

// ---------------------------------------------------------------------------
// Constructor / destructor
// ---------------------------------------------------------------------------

EnginePlugin::EnginePlugin(flutter::PluginRegistrarWindows *registrar)
    : plugin_registrar_(registrar),
      texture_registrar_(registrar->texture_registrar()),
      viewport_debug_enabled_(ViewportDebugEnabled()) {
  using namespace flutter;
  if (FlutterView *view = registrar->GetView()) {
    flutter_hwnd_ = view->GetNativeWindow();
  }
  window_proc_delegate_id_ = registrar->RegisterTopLevelWindowProcDelegate(
      [this](HWND, UINT message, WPARAM, LPARAM) -> std::optional<LRESULT> {
        if (message != kPresentationEventMessage) {
          return std::nullopt;
        }
        DrainPresentationEvents();
        DrainExportEvents();
        DrainHardwareCapsProbeResults();
        return 0;
      });

  // engine/lifecycle  —  init / resize / dispose / save / load
  lifecycle_channel_ = std::make_unique<MethodChannel<EncodableValue>>(
      registrar->messenger(), "engine/lifecycle",
      &StandardMethodCodec::GetInstance());

  lifecycle_channel_->SetMethodCallHandler(
      [this](const MethodCall<EncodableValue> &call,
             std::unique_ptr<MethodResult<EncodableValue>> result) {
        HandleLifecycleCall(call, std::move(result));
      });

  // engine/input  —  pointer events forwarded from Dart
  input_channel_ = std::make_unique<MethodChannel<EncodableValue>>(
      registrar->messenger(), "engine/input",
      &StandardMethodCodec::GetInstance());

  input_channel_->SetMethodCallHandler(
      [this](const MethodCall<EncodableValue> &call,
             std::unique_ptr<MethodResult<EncodableValue>> result) {
        HandleInputCall(call, std::move(result));
      });

  presentation_event_channel_ = std::make_unique<EventChannel<EncodableValue>>(
      registrar->messenger(), "engine/presentation_events",
      &StandardMethodCodec::GetInstance());
  presentation_event_channel_->SetStreamHandler(
      std::make_unique<StreamHandlerFunctions<EncodableValue>>(
          [this](const EncodableValue *,
                 std::unique_ptr<EventSink<EncodableValue>> &&events)
              -> std::unique_ptr<StreamHandlerError<EncodableValue>> {
            std::lock_guard<std::mutex> lock(presentation_event_mutex_);
            presentation_event_sink_ = std::move(events);
            return nullptr;
          },
          [this](const EncodableValue *)
              -> std::unique_ptr<StreamHandlerError<EncodableValue>> {
            std::lock_guard<std::mutex> lock(presentation_event_mutex_);
            presentation_event_sink_.reset();
            pending_presentation_events_.clear();
            return nullptr;
          }));

  export_event_channel_ = std::make_unique<EventChannel<EncodableValue>>(
      registrar->messenger(), "engine/export_events",
      &StandardMethodCodec::GetInstance());
  export_event_channel_->SetStreamHandler(
      std::make_unique<StreamHandlerFunctions<EncodableValue>>(
          [this](const EncodableValue *,
                 std::unique_ptr<EventSink<EncodableValue>> &&events)
              -> std::unique_ptr<StreamHandlerError<EncodableValue>> {
            std::lock_guard<std::mutex> lock(export_event_mutex_);
            export_event_sink_ = std::move(events);
            return nullptr;
          },
          [this](const EncodableValue *)
              -> std::unique_ptr<StreamHandlerError<EncodableValue>> {
            std::lock_guard<std::mutex> lock(export_event_mutex_);
            export_event_sink_.reset();
            pending_export_events_.clear();
            return nullptr;
          }));
}

EnginePlugin::~EnginePlugin() {
  Shutdown();
  if (plugin_registrar_ && window_proc_delegate_id_ != 0) {
    plugin_registrar_->UnregisterTopLevelWindowProcDelegate(
        window_proc_delegate_id_);
    window_proc_delegate_id_ = 0;
  }
}

// ---------------------------------------------------------------------------
// WGL context
// ---------------------------------------------------------------------------

bool EnginePlugin::CreateGLContext() {
  // Hidden 1x1 window — only used to obtain an HDC for the WGL context.
  gl_hwnd_ =
      CreateWindowExW(0, L"STATIC", L"", WS_OVERLAPPED, 0, 0, 1, 1, nullptr,
                      nullptr, GetModuleHandleW(nullptr), nullptr);
  if (!gl_hwnd_)
    return false;

  gl_hdc_ = GetDC(gl_hwnd_);
  if (!gl_hdc_)
    return false;

  // Set a basic pixel format (we render to an FBO, so this just needs to be
  // valid enough to create a WGL context).
  PIXELFORMATDESCRIPTOR pfd{};
  pfd.nSize = sizeof(PIXELFORMATDESCRIPTOR);
  pfd.nVersion = 1;
  pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
  pfd.iPixelType = PFD_TYPE_RGBA;
  pfd.cColorBits = 32;
  pfd.cDepthBits = 24;
  pfd.cStencilBits = 8;
  pfd.iLayerType = PFD_MAIN_PLANE;

  int pf = ChoosePixelFormat(gl_hdc_, &pfd);
  if (!pf || !SetPixelFormat(gl_hdc_, pf, &pfd))
    return false;

  // Bootstrap context — needed to obtain wglCreateContextAttribsARB.
  HGLRC bootstrap = wglCreateContext(gl_hdc_);
  if (!bootstrap)
    return false;
  wglMakeCurrent(gl_hdc_, bootstrap);

  auto wglCreateContextAttribsARB =
      reinterpret_cast<PFNWGLCREATECONTEXTATTRIBSARBPROC>(
          wglGetProcAddress("wglCreateContextAttribsARB"));

  wglMakeCurrent(nullptr, nullptr);
  wglDeleteContext(bootstrap);

  if (!wglCreateContextAttribsARB)
    return false;

  // Create OpenGL 3.3 core profile context.
  const int attribs[] = {
      WGL_CONTEXT_MAJOR_VERSION_ARB,
      3,
      WGL_CONTEXT_MINOR_VERSION_ARB,
      3,
      WGL_CONTEXT_PROFILE_MASK_ARB,
      WGL_CONTEXT_CORE_PROFILE_BIT_ARB,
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

void EnginePlugin::AllocateBuffers(HostTextureRecord &record, int width,
                                   int height, bool reset_presentation) {
  size_t bytes = static_cast<size_t>(width) * height * 4;
  record.width = width;
  record.height = height;
  record.back_buf.assign(bytes, 0);
  if (reset_presentation) {
    record.pres_buf.assign(bytes, 0);
    record.back_metadata = HostTextureRecord::PresentationMetadata{};
    record.presented_metadata = HostTextureRecord::PresentationMetadata{};
    record.presented_width = 0;
    record.presented_height = 0;
    record.buf_ready = false;
  } else if (record.pres_buf.empty()) {
    record.pres_buf.assign(bytes, 0);
  }
}

EnginePlugin::HostTextureRecord *EnginePlugin::GetTextureRecordLocked() {
  return texture_record_.get();
}

const EnginePlugin::HostTextureRecord *
EnginePlugin::GetTextureRecordLocked() const {
  return texture_record_.get();
}

bool EnginePlugin::AllPresentationReadersReleasedLocked() const {
  const HostTextureRecord *record = GetTextureRecordLocked();
  return !record || record->pres_buf_readers == 0;
}

int64_t
EnginePlugin::RequestRasterPayloadThumbnail(const flutter::EncodableMap &args,
                                            std::string *error) {
  if (!engine_) {
    if (error)
      *error = "requestRasterPayloadThumbnail requires an initialized engine";
    return -1;
  }

  EngineRasterPayloadThumbnailRequest request =
      engine_raster_payload_thumbnail_request_defaults_v1();
  const int64_t payload_id_i64 =
      GetArg<int64_t>(args, "payloadId",
                      static_cast<int64_t>(GetArg<int>(args, "payloadId", -1)));
  request.payload_id = static_cast<uint64_t>(payload_id_i64);
  request.output_size =
      static_cast<uint32_t>(GetArg<int>(args, "outputSize", 128));

  if (payload_id_i64 <= 0 || request.output_size == 0u ||
      request.output_size > 1024u) {
    if (error)
      *error = "requestRasterPayloadThumbnail received invalid arguments";
    return -1;
  }

  const size_t byte_count = static_cast<size_t>(request.output_size) *
                            static_cast<size_t>(request.output_size) * 4u;
  std::vector<uint8_t> pixels(byte_count, 0u);
  EngineRasterPayloadThumbnailResult thumbnail_result =
      engine_raster_payload_thumbnail_result_defaults_v1();
  EngineStatus status = ENGINE_STATUS_OK;
  try {
    RunEngineTaskSync([this, &request, &pixels, &thumbnail_result, &status]() {
      status = engine_render_raster_payload_thumbnail_rgba8(
          engine_, &request, pixels.data(), pixels.size(), &thumbnail_result);
    });
  } catch (const std::exception &e) {
    if (error)
      *error = e.what();
    return -1;
  }
  if (status != ENGINE_STATUS_OK) {
    const auto detail = ReadEngineLastError();
    if (error) {
      *error = detail.empty() ? "requestRasterPayloadThumbnail failed" : detail;
    }
    return -1;
  }

  auto record = std::make_unique<HostTextureRecord>();
  record->owner = this;
  record->width = static_cast<int>(thumbnail_result.width);
  record->height = static_cast<int>(thumbnail_result.height);
  record->presented_width = static_cast<int>(thumbnail_result.width);
  record->presented_height = static_cast<int>(thumbnail_result.height);
  record->pres_buf = std::move(pixels);
  record->buf_ready = true;
  HostTextureRecord *record_ptr = record.get();
  record->texture_variant =
      std::make_unique<flutter::TextureVariant>(flutter::PixelBufferTexture(
          [this, record_ptr](size_t w,
                             size_t h) -> const FlutterDesktopPixelBuffer * {
            return CopyPixelBuffer(record_ptr, w, h);
          }));
  record->texture_id =
      texture_registrar_->RegisterTexture(record->texture_variant.get());
  if (record->texture_id == -1) {
    if (error)
      *error = "requestRasterPayloadThumbnail failed to register texture";
    return -1;
  }

  const int64_t texture_id = record->texture_id;
  {
    std::lock_guard<std::mutex> lock(buffer_mutex_);
    thumbnail_records_by_texture_[texture_id] = std::move(record);
  }
  texture_registrar_->MarkTextureFrameAvailable(texture_id);
  return texture_id;
}

bool EnginePlugin::ReleaseRasterPayloadThumbnail(int64_t texture_id) {
  std::unique_ptr<HostTextureRecord> retired_record;
  {
    std::lock_guard<std::mutex> lock(buffer_mutex_);
    auto it = thumbnail_records_by_texture_.find(texture_id);
    if (it == thumbnail_records_by_texture_.end() || !it->second) {
      return false;
    }
    it->second->active = false;
    retired_record = std::move(it->second);
    thumbnail_records_by_texture_.erase(it);
  }
  if (!retired_record) {
    return false;
  }
  if (retired_record->texture_id != -1) {
    texture_registrar_->UnregisterTexture(retired_record->texture_id);
  }
  {
    std::unique_lock<std::mutex> lock(buffer_mutex_);
    buffer_cv_.wait(lock, [record = retired_record.get()] {
      return !record || record->pres_buf_readers == 0;
    });
  }
  return true;
}

void EnginePlugin::ClearThumbnailTextures() {
  std::vector<int64_t> texture_ids;
  std::vector<std::unique_ptr<HostTextureRecord>> retired_records;
  {
    std::lock_guard<std::mutex> lock(buffer_mutex_);
    retired_records.reserve(thumbnail_records_by_texture_.size());
    for (auto &entry : thumbnail_records_by_texture_) {
      if (!entry.second) {
        continue;
      }
      entry.second->active = false;
      if (entry.second->texture_id != -1) {
        texture_ids.push_back(entry.second->texture_id);
      }
      retired_records.push_back(std::move(entry.second));
    }
    thumbnail_records_by_texture_.clear();
  }

  for (int64_t texture_id : texture_ids) {
    texture_registrar_->UnregisterTexture(texture_id);
  }

  {
    std::unique_lock<std::mutex> lock(buffer_mutex_);
    buffer_cv_.wait(lock, [&retired_records] {
      for (const auto &record : retired_records) {
        if (record && record->pres_buf_readers > 0) {
          return false;
        }
      }
      return true;
    });
  }
}

void EnginePlugin::PostEngineTask(std::function<void()> task) {
  EngineTask entry{};
  entry.task = std::move(task);
  entry.is_preview = false;
  entry.trace_posted_at = std::chrono::steady_clock::now();
  {
    std::lock_guard<std::mutex> lock(task_mutex_);
    // Sync tasks (setActiveFrame, save, load, composition settings)
    // are never dropped; the MethodChannel caller is already blocked
    // waiting on the std::promise, so dropping would deadlock it. If
    // the queue is full when a sync task arrives, the queue will
    // hold it; the engine thread catches up at the next tick. This
    // mirrors the input-event queue's policy for non-coalescible
    // pointer events.
    pending_tasks_.push_back(std::move(entry));
    const uint64_t depth = static_cast<uint64_t>(pending_tasks_.size());
    engine_task_queue_depth_.store(depth, std::memory_order_relaxed);
    uint64_t peak =
        engine_task_queue_depth_peak_.load(std::memory_order_relaxed);
    while (depth > peak && !engine_task_queue_depth_peak_.compare_exchange_weak(
                               peak, depth, std::memory_order_relaxed)) {
    }
  }
  if (PlaybackTraceEnabled()) {
    LogPlaybackTrace("[playback.trace] post task kind=sync queue_depth=%llu",
                     static_cast<unsigned long long>(pending_tasks_.size()));
  }
  task_cv_.notify_one();
}

void EnginePlugin::PostEngineTaskNoWait(std::function<void()> task) {
  EngineTask entry{};
  entry.task = std::move(task);
  entry.is_preview = true;
  entry.trace_posted_at = std::chrono::steady_clock::now();
  {
    std::lock_guard<std::mutex> lock(task_mutex_);
    pending_tasks_.push_back(std::move(entry));
    const uint64_t depth = static_cast<uint64_t>(pending_tasks_.size());
    engine_task_queue_depth_.store(depth, std::memory_order_relaxed);
    uint64_t peak =
        engine_task_queue_depth_peak_.load(std::memory_order_relaxed);
    while (depth > peak && !engine_task_queue_depth_peak_.compare_exchange_weak(
                               peak, depth, std::memory_order_relaxed)) {
    }
  }
  if (PlaybackTraceEnabled()) {
    LogPlaybackTrace("[playback.trace] post task kind=preview queue_depth=%llu",
                     static_cast<unsigned long long>(pending_tasks_.size()));
  }
  task_cv_.notify_one();
}

bool EnginePlugin::DrainEngineTasks() {
  std::deque<EngineTask> local;
  {
    std::lock_guard<std::mutex> lock(task_mutex_);
    std::swap(local, pending_tasks_);
    engine_task_queue_depth_.store(0, std::memory_order_relaxed);
  }

  const bool ran_tasks = !local.empty();
  const auto drain_started = std::chrono::steady_clock::now();
  uint64_t preview_count = 0u;
  uint64_t sync_count = 0u;
  uint64_t oldest_age_us = 0u;
  while (!local.empty()) {
    EngineTask entry = std::move(local.front());
    local.pop_front();
    if (entry.is_preview) {
      ++preview_count;
    } else {
      ++sync_count;
    }
    const auto age_us = std::chrono::duration_cast<std::chrono::microseconds>(
                            drain_started - entry.trace_posted_at)
                            .count();
    if (static_cast<uint64_t>(age_us) > oldest_age_us) {
      oldest_age_us = static_cast<uint64_t>(age_us);
    }
    if (entry.task) {
      entry.task();
    }
  }
  const auto drain_ended = std::chrono::steady_clock::now();
  const auto drain_us = std::chrono::duration_cast<std::chrono::microseconds>(
                            drain_ended - drain_started)
                            .count();

  if (preview_count != 0u) {
    engine_task_preview_drained_window_.fetch_add(preview_count,
                                                  std::memory_order_relaxed);
  }
  if (sync_count != 0u) {
    engine_task_sync_drained_window_.fetch_add(sync_count,
                                               std::memory_order_relaxed);
  }
  engine_task_drain_wall_time_us_window_.fetch_add(
      static_cast<uint64_t>(drain_us), std::memory_order_relaxed);
  {
    uint64_t peak_age =
        engine_task_oldest_age_us_window_peak_.load(std::memory_order_relaxed);
    while (oldest_age_us > peak_age &&
           !engine_task_oldest_age_us_window_peak_.compare_exchange_weak(
               peak_age, oldest_age_us, std::memory_order_relaxed)) {
    }
  }

  if (PlaybackTraceEnabled() && ran_tasks) {
    LogPlaybackTrace("[playback.trace] drain complete preview=%llu sync=%llu "
                     "wall_us=%lld oldest_age_us=%llu",
                     static_cast<unsigned long long>(preview_count),
                     static_cast<unsigned long long>(sync_count),
                     static_cast<long long>(drain_us),
                     static_cast<unsigned long long>(oldest_age_us));
  }

  LogBridgeTransportMetricsIfNeeded();
  return ran_tasks;
}

bool EnginePlugin::DrainInputEvents() {
  std::deque<EnginePointerEvent> local_events;
  {
    std::lock_guard<std::mutex> lock(input_mutex_);
    local_events.swap(input_events_);
    input_queue_depth_.store(input_events_.size(), std::memory_order_relaxed);
  }
  input_cv_.notify_all();

  const bool had_events = !local_events.empty();
  for (const auto &event : local_events) {
    if (!engine_) {
      continue;
    }
    const EngineStatus status = engine_post_movement(engine_, &event);
    if (status != ENGINE_STATUS_OK) {
      const auto detail = ReadEngineLastError();
      HostEngineLog(1, "[engine.pointer] status=%d detail=%s\n",
                    static_cast<int>(status),
                    detail.empty() ? "<none>" : detail.c_str());
    }
  }
  return had_events;
}

void EnginePlugin::EnqueueViewportPan(double output_dx, double output_dy) {
  {
    std::lock_guard<std::mutex> lock(preview_camera_mutex_);
    if (preview_pan_pending_) {
      preview_camera_coalesced_window_.fetch_add(1u, std::memory_order_relaxed);
    }
    preview_pan_pending_ = true;
    preview_pan_dx_ += output_dx;
    preview_pan_dy_ += output_dy;
    preview_camera_queue_depth_.store((preview_pan_pending_ ? 1u : 0u) +
                                          (preview_zoom_pending_ ? 1u : 0u),
                                      std::memory_order_relaxed);
  }
  task_cv_.notify_one();
}

void EnginePlugin::EnqueueViewportZoom(double anchor_output_x,
                                       double anchor_output_y,
                                       double zoom_factor) {
  {
    std::lock_guard<std::mutex> lock(preview_camera_mutex_);
    if (preview_zoom_pending_) {
      preview_camera_coalesced_window_.fetch_add(1u, std::memory_order_relaxed);
    }
    preview_zoom_pending_ = true;
    preview_zoom_anchor_x_ = anchor_output_x;
    preview_zoom_anchor_y_ = anchor_output_y;
    preview_zoom_factor_ *= zoom_factor;
    preview_camera_queue_depth_.store((preview_pan_pending_ ? 1u : 0u) +
                                          (preview_zoom_pending_ ? 1u : 0u),
                                      std::memory_order_relaxed);
  }
  task_cv_.notify_one();
}

bool EnginePlugin::DrainViewportPreviewCommands() {
  bool pan_pending = false;
  double pan_dx = 0.0;
  double pan_dy = 0.0;
  bool zoom_pending = false;
  double zoom_x = 0.0;
  double zoom_y = 0.0;
  double zoom_factor = 1.0;
  {
    std::lock_guard<std::mutex> lock(preview_camera_mutex_);
    pan_pending = preview_pan_pending_;
    pan_dx = preview_pan_dx_;
    pan_dy = preview_pan_dy_;
    zoom_pending = preview_zoom_pending_;
    zoom_x = preview_zoom_anchor_x_;
    zoom_y = preview_zoom_anchor_y_;
    zoom_factor = preview_zoom_factor_;
    preview_pan_pending_ = false;
    preview_pan_dx_ = 0.0;
    preview_pan_dy_ = 0.0;
    preview_zoom_pending_ = false;
    preview_zoom_factor_ = 1.0;
    preview_camera_queue_depth_.store(0u, std::memory_order_relaxed);
  }
  if (!engine_) {
    return false;
  }
  bool applied = false;
  if (pan_pending && (pan_dx != 0.0 || pan_dy != 0.0)) {
    const EngineStatus status = engine_pan_viewport_by(
        engine_, static_cast<float>(pan_dx), static_cast<float>(pan_dy));
    applied = applied || status == ENGINE_STATUS_OK;
    if (status != ENGINE_STATUS_OK) {
      HostEngineLog(1, "[engine.viewport] pan status=%d\n",
                    static_cast<int>(status));
    }
  }
  if (zoom_pending && std::isfinite(zoom_factor) && zoom_factor > 0.0) {
    const EngineStatus status = engine_zoom_viewport_at(
        engine_, static_cast<float>(zoom_x), static_cast<float>(zoom_y),
        static_cast<float>(zoom_factor));
    applied = applied || status == ENGINE_STATUS_OK;
    if (status != ENGINE_STATUS_OK) {
      HostEngineLog(1, "[engine.viewport] zoom status=%d\n",
                    static_cast<int>(status));
    }
  }
  return applied;
}

void EnginePlugin::EnqueuePreviewFrameRequest(uint32_t composition_id,
                                              int64_t frame_index,
                                              uint64_t generation) {
  PreviewFrameRequest request{};
  request.composition_id = composition_id;
  request.frame_index = frame_index;
  request.generation = generation;
  request.posted_at = std::chrono::steady_clock::now();

  {
    std::lock_guard<std::mutex> lock(preview_mutex_);
    uint64_t dropped = 0u;
    if (latest_preview_frame_.has_value()) {
      ++dropped;
    }
    if (dropped > 0u) {
      preview_frame_dropped_window_.fetch_add(dropped,
                                              std::memory_order_relaxed);
    }
    latest_preview_frame_ = request;
    preview_frame_queue_depth_.store(1u, std::memory_order_relaxed);
  }
  task_cv_.notify_one();
}

bool EnginePlugin::DrainPreviewFrameRequest(
    HostTextureRecord::PresentationMetadata *metadata) {
  PreviewFrameRequest request{};
  bool has_request = false;
  {
    std::lock_guard<std::mutex> lock(preview_mutex_);
    if (latest_preview_frame_.has_value()) {
      request = *latest_preview_frame_;
      latest_preview_frame_.reset();
      has_request = true;
    }
    preview_frame_queue_depth_.store(
        latest_preview_frame_.has_value() ? 1u : 0u, std::memory_order_relaxed);
  }
  if (!has_request || !engine_) {
    return false;
  }

  preview_frame_drained_window_.fetch_add(1u, std::memory_order_relaxed);
  const EngineStatus active_status =
      engine_set_active_composition(engine_, request.composition_id);
  const EngineStatus frame_status =
      active_status == ENGINE_STATUS_OK
          ? engine_set_active_frame(engine_, request.composition_id,
                                    request.frame_index)
          : active_status;
  if (frame_status != ENGINE_STATUS_OK) {
    HostEngineLog(1,
                  "[engine.preview] request frame status=%d composition_id=%u "
                  "frame=%lld generation=%llu\n",
                  static_cast<int>(frame_status),
                  static_cast<unsigned>(request.composition_id),
                  static_cast<long long>(request.frame_index),
                  static_cast<unsigned long long>(request.generation));
    return false;
  }

  if (metadata) {
    metadata->composition_id = request.composition_id;
    metadata->frame_index = request.frame_index;
    metadata->content_rendered = false;
    metadata->reason = "preview-frame";
  }
  return true;
}

bool EnginePlugin::TryDropOldestMoveEventLocked() {
  for (auto it = input_events_.begin(); it != input_events_.end(); ++it) {
    if (it->phase == static_cast<uint16_t>(ENGINE_POINTER_MOVE) ||
        it->phase == static_cast<uint16_t>(ENGINE_POINTER_HOVER)) {
      input_events_.erase(it);
      pointer_move_dropped_window_.fetch_add(1, std::memory_order_relaxed);
      input_queue_depth_.store(input_events_.size(), std::memory_order_relaxed);
      return true;
    }
  }
  return false;
}

void EnginePlugin::EnqueueInputEvent(const EnginePointerEvent &event) {
  pointer_events_window_.fetch_add(1, std::memory_order_relaxed);
  last_input_time_ms_.store(SteadyNowMs(), std::memory_order_relaxed);
  std::unique_lock<std::mutex> lock(input_mutex_);

  const bool coalescible_pointer_event =
      event.phase == static_cast<uint16_t>(ENGINE_POINTER_MOVE) ||
      event.phase == static_cast<uint16_t>(ENGINE_POINTER_HOVER);
  if (coalescible_pointer_event) {
    for (auto it = input_events_.rbegin(); it != input_events_.rend(); ++it) {
      if (it->pointer_id != event.pointer_id) {
        continue;
      }
      if (it->phase == event.phase) {
        *it = event;
        pointer_move_coalesced_window_.fetch_add(1, std::memory_order_relaxed);
        lock.unlock();
        task_cv_.notify_one();
        return;
      }
      break;
    }
  }

  while (input_events_.size() >= kMaxInputQueueDepth) {
    if (coalescible_pointer_event) {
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
  while (depth > peak && !input_queue_depth_peak_.compare_exchange_weak(
                             peak, depth, std::memory_order_relaxed)) {
  }
  lock.unlock();
  task_cv_.notify_one();
}

void EnginePlugin::RunEngineTaskSync(const std::function<void()> &task) {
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

std::chrono::steady_clock::duration
EnginePlugin::CompositionFrameInterval() const {
  std::uint64_t frame_interval_us = 0u;
  if (engine_ &&
      engine_get_active_composition_frame_interval_us(
          engine_, &frame_interval_us) == ENGINE_STATUS_OK &&
      frame_interval_us > 0u) {
    return std::chrono::duration_cast<std::chrono::steady_clock::duration>(
        std::chrono::microseconds(static_cast<int64_t>(frame_interval_us)));
  }
  constexpr std::uint64_t kMicrosecondsPerSecond = 1'000'000ull;
  constexpr std::uint64_t kDefaultFrameIntervalUs =
      (kMicrosecondsPerSecond *
           static_cast<std::uint64_t>(
               AnimationAPP::EngineDefaults::kCompositionFpsDenominator) +
       static_cast<std::uint64_t>(
           AnimationAPP::EngineDefaults::kCompositionFpsNumerator / 2u)) /
      static_cast<std::uint64_t>(
          AnimationAPP::EngineDefaults::kCompositionFpsNumerator);
  return std::chrono::duration_cast<std::chrono::steady_clock::duration>(
      std::chrono::microseconds(static_cast<int64_t>(kDefaultFrameIntervalUs)));
}

void EnginePlugin::EmitPresentationEvent(
    const HostTextureRecord::PresentationMetadata &metadata) {
  HWND target = flutter_hwnd_ ? GetAncestor(flutter_hwnd_, GA_ROOT) : nullptr;
  if (!target) {
    target = flutter_hwnd_;
  }
  if (!target) {
    return;
  }

  {
    std::lock_guard<std::mutex> lock(presentation_event_mutex_);
    if (!presentation_event_sink_) {
      return;
    }
    if (pending_presentation_events_.size() >=
        kMaxPresentationEventQueueDepth) {
      pending_presentation_events_.pop_front();
    }
    pending_presentation_events_.push_back(metadata);
  }
  PostMessage(target, kPresentationEventMessage, 0, 0);
}

void EnginePlugin::DrainPresentationEvents() {
  std::lock_guard<std::mutex> lock(presentation_event_mutex_);
  if (!presentation_event_sink_) {
    pending_presentation_events_.clear();
    return;
  }
  while (!pending_presentation_events_.empty()) {
    const auto metadata = pending_presentation_events_.front();
    pending_presentation_events_.pop_front();
    presentation_event_sink_->Success(
        flutter::EncodableValue(flutter::EncodableMap{
            {flutter::EncodableValue("compositionId"),
             flutter::EncodableValue(
                 static_cast<int64_t>(metadata.composition_id))},
            {flutter::EncodableValue("frameIndex"),
             flutter::EncodableValue(
                 static_cast<int64_t>(metadata.frame_index))},
            {flutter::EncodableValue("renderTimeUs"),
             flutter::EncodableValue(
                 static_cast<int64_t>(metadata.render_time_us))},
            {flutter::EncodableValue("readbackTimeUs"),
             flutter::EncodableValue(
                 static_cast<int64_t>(metadata.readback_time_us))},
            {flutter::EncodableValue("publishTimeUs"),
             flutter::EncodableValue(
                 static_cast<int64_t>(metadata.publish_time_us))},
            {flutter::EncodableValue("contentRendered"),
             flutter::EncodableValue(metadata.content_rendered)},
            {flutter::EncodableValue("reason"),
             flutter::EncodableValue(metadata.reason)},
        }));
  }
}

void EnginePlugin::EmitExportEvent(const ExportEventMetadata &metadata) {
  HWND target = flutter_hwnd_ ? GetAncestor(flutter_hwnd_, GA_ROOT) : nullptr;
  if (!target) {
    target = flutter_hwnd_;
  }
  if (!target) {
    return;
  }

  {
    std::lock_guard<std::mutex> lock(export_event_mutex_);
    if (!export_event_sink_) {
      return;
    }
    if (pending_export_events_.size() >= kMaxExportEventQueueDepth) {
      pending_export_events_.pop_front();
    }
    pending_export_events_.push_back(metadata);
  }
  PostMessage(target, kPresentationEventMessage, 0, 0);
}

void EnginePlugin::DrainExportEvents() {
  std::lock_guard<std::mutex> lock(export_event_mutex_);
  if (!export_event_sink_) {
    pending_export_events_.clear();
    return;
  }
  while (!pending_export_events_.empty()) {
    const auto metadata = pending_export_events_.front();
    pending_export_events_.pop_front();
    flutter::EncodableMap event_map{
        {flutter::EncodableValue("type"),
         flutter::EncodableValue(metadata.type)},
        {flutter::EncodableValue("compositionId"),
         flutter::EncodableValue(
             static_cast<int64_t>(metadata.composition_id))},
        {flutter::EncodableValue("outputPath"),
         flutter::EncodableValue(metadata.output_path)},
        {flutter::EncodableValue("progress"),
         flutter::EncodableValue(metadata.progress)},
    };
    if (!metadata.error_text.empty()) {
      event_map[flutter::EncodableValue("errorText")] =
          flutter::EncodableValue(metadata.error_text);
    }
    export_event_sink_->Success(flutter::EncodableValue(std::move(event_map)));
  }
}

void EnginePlugin::DrainHardwareCapsProbeResults() {
  std::deque<HardwareCapsProbeCompletion> completions;
  {
    std::lock_guard<std::mutex> lock(hardware_caps_probe_result_mutex_);
    completions.swap(pending_hardware_caps_probe_results_);
  }
  while (!completions.empty()) {
    auto completion = std::move(completions.front());
    completions.pop_front();
    if (!completion.result) {
      continue;
    }
    completion.result->Success(
        HardwareCapsProbeResultValue(completion.status, completion.probe_result,
                                     completion.capabilities_json));
  }
}

flutter::EncodableValue EnginePlugin::ViewportDebugStateValue() const {
  std::lock_guard<std::mutex> lock(debug_viewport_mutex_);
  return flutter::EncodableValue(flutter::EncodableMap{
      {flutter::EncodableValue("enabled"),
       flutter::EncodableValue(viewport_debug_enabled_)},
      {flutter::EncodableValue("detachedActive"),
       flutter::EncodableValue(debug_viewport_window_ &&
                               debug_viewport_window_->active())},
      {flutter::EncodableValue("focused"),
       flutter::EncodableValue(debug_viewport_focused_)},
      {flutter::EncodableValue("width"),
       flutter::EncodableValue(debug_viewport_width_)},
      {flutter::EncodableValue("height"),
       flutter::EncodableValue(debug_viewport_height_)},
      {flutter::EncodableValue("devicePixelRatio"),
       flutter::EncodableValue(debug_viewport_device_pixel_ratio_)},
  });
}

void EnginePlugin::HandleDebugViewportResize(int width, int height,
                                             double device_pixel_ratio) {
  EngineViewportCameraContext camera_context{};
  bool has_camera_context = false;
  {
    std::lock_guard<std::mutex> lock(debug_viewport_mutex_);
    debug_viewport_width_ = width;
    debug_viewport_height_ = height;
    debug_viewport_device_pixel_ratio_ = device_pixel_ratio;
    if (debug_viewport_camera_context_valid_ && width > 0 && height > 0) {
      camera_context = debug_viewport_camera_context_;
      camera_context.viewport_width = static_cast<uint32_t>(width);
      camera_context.viewport_height = static_cast<uint32_t>(height);
      camera_context.device_pixel_ratio = 1.0f;
      debug_viewport_camera_context_ = camera_context;
      has_camera_context = true;
    }
  }
  if (!engine_ || width <= 0 || height <= 0) {
    return;
  }
  PostEngineTask([this, width, height, camera_context, has_camera_context]() {
    if (!engine_) {
      return;
    }
    engine_resize(engine_, width, height);
    if (has_camera_context) {
      engine_set_viewport_camera_context(engine_, &camera_context);
    }
  });
}

void EnginePlugin::HandleDebugViewportFocusChanged(bool focused) {
  std::lock_guard<std::mutex> lock(debug_viewport_mutex_);
  debug_viewport_focused_ = focused;
}

void EnginePlugin::HandleDebugViewportClosed() {
  {
    std::lock_guard<std::mutex> lock(debug_viewport_mutex_);
    debug_viewport_focused_ = false;
    debug_viewport_width_ = 0;
    debug_viewport_height_ = 0;
  }
  CancelDebugViewportStroke();
}

bool EnginePlugin::DebugViewportInputAllowed(
    const EnginePointerEvent &event) const {
  std::lock_guard<std::mutex> lock(debug_viewport_mutex_);
  const bool brush_allowed =
      debug_viewport_interaction_state_.brush_tool_active &&
      debug_viewport_interaction_state_.active_layer_accepts_input;
  const bool transform_allowed =
      debug_viewport_interaction_state_.transform_tool_active;
  const bool allow_tool = brush_allowed || transform_allowed;
  switch (event.phase) {
  case ENGINE_POINTER_DOWN:
    return allow_tool;
  case ENGINE_POINTER_MOVE:
  case ENGINE_POINTER_UP:
  case ENGINE_POINTER_CANCEL:
    return debug_viewport_interaction_state_.stroke_active;
  case ENGINE_POINTER_HOVER:
    return allow_tool && !debug_viewport_interaction_state_.stroke_active;
  default:
    return false;
  }
}

void EnginePlugin::CancelDebugViewportStroke() {
  DebugViewportInteractionState state{};
  {
    std::lock_guard<std::mutex> lock(debug_viewport_mutex_);
    if (!debug_viewport_interaction_state_.stroke_active) {
      return;
    }
    state = debug_viewport_interaction_state_;
    debug_viewport_interaction_state_.stroke_active = false;
    debug_viewport_interaction_state_.stroke_pointer_id = 0;
  }
  if (!engine_) {
    return;
  }
  EnginePointerEvent cancel = engine_pointer_event_v2_defaults();
  cancel.coordinate_space =
      static_cast<uint16_t>(ENGINE_POINTER_SPACE_ENGINE_OUTPUT_PIXELS);
  cancel.phase = static_cast<uint16_t>(ENGINE_POINTER_CANCEL);
  cancel.kind = static_cast<uint16_t>(ENGINE_POINTER_KIND_MOUSE);
  cancel.pointer_id = state.stroke_pointer_id;
  PostEngineTask([this, cancel]() mutable {
    if (engine_) {
      engine_post_movement(engine_, &cancel);
    }
  });
}

void EnginePlugin::UpdateViewportInteractionState(
    const flutter::EncodableMap &args,
    std::unique_ptr<flutter::MethodResult<flutter::EncodableValue>> *result) {
  DebugViewportInteractionState next{};
  next.selected_tool = GetArg<std::string>(args, "selectedTool", "");
  next.active_composition_id = GetArg<int>(args, "activeCompositionId", 0);
  next.active_layer_id = GetArg<int>(args, "activeLayerId", 0);
  next.active_layer_accepts_input =
      GetArg<bool>(args, "activeLayerAcceptsInput", false);
  next.brush_tool_active = GetArg<bool>(args, "brushToolActive", false);
  next.transform_tool_active = GetArg<bool>(args, "transformToolActive", false);

  bool should_cancel = false;
  {
    std::lock_guard<std::mutex> lock(debug_viewport_mutex_);
    const bool tool_still_allows_input =
        (next.brush_tool_active && next.active_layer_accepts_input) ||
        next.transform_tool_active;
    should_cancel = debug_viewport_interaction_state_.stroke_active &&
                    (!tool_still_allows_input ||
                     debug_viewport_interaction_state_.active_composition_id !=
                         next.active_composition_id ||
                     debug_viewport_interaction_state_.active_layer_id !=
                         next.active_layer_id);
    next.stroke_active =
        should_cancel ? false : debug_viewport_interaction_state_.stroke_active;
    next.stroke_pointer_id =
        should_cancel ? 0 : debug_viewport_interaction_state_.stroke_pointer_id;
    debug_viewport_interaction_state_ = next;
  }
  if (should_cancel) {
    CancelDebugViewportStroke();
  }
  (*result)->Success(StatusOkValue());
}

void EnginePlugin::LogBridgeTransportMetricsIfNeeded() {
  static bool debug_gate_logged = false;
  const bool input_debug_enabled = InputDebugEnabled();
  const bool bridge_transport_debug_enabled = BridgeTransportDebugEnabled();
  if (!bridge_transport_debug_enabled) {
    std::lock_guard<std::mutex> lock(metrics_mutex_);
    pointer_events_window_.exchange(0);
    pointer_move_coalesced_window_.exchange(0);
    pointer_move_dropped_window_.exchange(0);
    input_queue_depth_peak_.exchange(0);
    state_command_request_bytes_window_.exchange(0);
    state_command_response_bytes_window_.exchange(0);
    undo_command_count_window_.exchange(0);
    undo_command_request_bytes_window_.exchange(0);
    undo_command_response_bytes_window_.exchange(0);
    undo_command_time_us_window_.exchange(0);
    buffer_copy_bytes_window_.exchange(0);
    buffer_copy_time_us_window_.exchange(0);
    buffer_copy_samples_window_.exchange(0);
    readback_time_us_window_.exchange(0);
    readback_samples_window_.exchange(0);
    engine_task_queue_depth_peak_.exchange(0);
    engine_task_preview_drained_window_.exchange(0);
    engine_task_sync_drained_window_.exchange(0);
    engine_task_drain_wall_time_us_window_.exchange(0);
    engine_task_oldest_age_us_window_peak_.exchange(0);
    preview_frame_dropped_window_.exchange(0);
    preview_frame_drained_window_.exchange(0);
    preview_camera_coalesced_window_.exchange(0);
    render_tick_count_window_.exchange(0);
    metrics_window_start_ = std::chrono::steady_clock::now();
    return;
  }

  if (!debug_gate_logged) {
    HostBridgeTransportLog(
        "metrics_gate enabled=%d bridge_debug=%d input_debug=%d undo_debug=%d",
        bridge_transport_debug_enabled ? 1 : 0, BridgeDebugEnabled() ? 1 : 0,
        input_debug_enabled ? 1 : 0,
        EnvEnabled("ANIMATIONAPP_UNDO_DEBUG") ? 1 : 0);
    debug_gate_logged = true;
  }
  std::lock_guard<std::mutex> lock(metrics_mutex_);
  const auto now = std::chrono::steady_clock::now();
  const auto elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                              now - metrics_window_start_)
                              .count();
  if (elapsed_ms < 1000) {
    return;
  }

  if (!bridge_transport_debug_enabled) {
    return;
  }

  const double elapsed_s = static_cast<double>(elapsed_ms) / 1000.0;
  const auto pointer_events = pointer_events_window_.exchange(0);
  const auto pointer_move_coalesced =
      pointer_move_coalesced_window_.exchange(0);
  const auto pointer_move_dropped = pointer_move_dropped_window_.exchange(0);
  const auto queue_peak = input_queue_depth_peak_.exchange(0);
  const auto state_request_bytes =
      state_command_request_bytes_window_.exchange(0);
  const auto state_response_bytes =
      state_command_response_bytes_window_.exchange(0);
  const auto undo_count = undo_command_count_window_.exchange(0);
  const auto undo_request_bytes =
      undo_command_request_bytes_window_.exchange(0);
  const auto undo_response_bytes =
      undo_command_response_bytes_window_.exchange(0);
  const auto undo_time_us = undo_command_time_us_window_.exchange(0);
  const auto copy_bytes = buffer_copy_bytes_window_.exchange(0);
  const auto copy_time_us = buffer_copy_time_us_window_.exchange(0);
  const auto copy_samples = buffer_copy_samples_window_.exchange(0);
  const auto readback_us = readback_time_us_window_.exchange(0);
  const auto readback_samples = readback_samples_window_.exchange(0);
  const auto engine_task_queue_peak = engine_task_queue_depth_peak_.exchange(0);
  const auto engine_task_preview_drained =
      engine_task_preview_drained_window_.exchange(0);
  const auto engine_task_sync_drained =
      engine_task_sync_drained_window_.exchange(0);
  const auto engine_task_drain_wall_us =
      engine_task_drain_wall_time_us_window_.exchange(0);
  const auto engine_task_oldest_age_peak_us =
      engine_task_oldest_age_us_window_peak_.exchange(0);
  const auto preview_frame_dropped = preview_frame_dropped_window_.exchange(0);
  const auto preview_frame_drained = preview_frame_drained_window_.exchange(0);
  const auto preview_camera_coalesced =
      preview_camera_coalesced_window_.exchange(0);
  const auto render_tick_count = render_tick_count_window_.exchange(0);

  const double pointer_eps = pointer_events / elapsed_s;
  const double request_bytes_per_second = state_request_bytes / elapsed_s;
  const double response_bytes_per_second = state_response_bytes / elapsed_s;
  const double copy_bytes_per_frame =
      readback_samples > 0 ? static_cast<double>(copy_bytes) /
                                 static_cast<double>(readback_samples)
                           : 0.0;
  const double undo_avg_ms = undo_count > 0
                                 ? (static_cast<double>(undo_time_us) /
                                    static_cast<double>(undo_count)) /
                                       1000.0
                                 : 0.0;
  const double copy_ms = copy_samples > 0
                             ? (static_cast<double>(copy_time_us) /
                                static_cast<double>(copy_samples)) /
                                   1000.0
                             : 0.0;
  const double readback_ms = readback_samples > 0
                                 ? (static_cast<double>(readback_us) /
                                    static_cast<double>(readback_samples)) /
                                       1000.0
                                 : 0.0;
  const double render_ticks_per_sec = render_tick_count / elapsed_s;
  const double engine_task_drain_per_sec =
      (engine_task_preview_drained + engine_task_sync_drained) / elapsed_s;
  const double engine_task_drain_avg_us =
      (engine_task_preview_drained + engine_task_sync_drained) > 0
          ? static_cast<double>(engine_task_drain_wall_us) /
                static_cast<double>(engine_task_preview_drained +
                                    engine_task_sync_drained)
          : 0.0;

  HostBridgeTransportLog(
      "pointer_eps=%.2f input_queue_depth=%llu "
      "pointer_move_coalesced=%llu pointer_move_dropped=%llu "
      "state_command_request_bytes_per_sec=%.2f "
      "state_command_response_bytes_per_sec=%.2f "
      "undo_commands=%llu undo_request_bytes=%llu undo_response_bytes=%llu "
      "undo_avg_ms=%.3f render_readback_ms=%.3f "
      "buffer_publish_ms=%.3f buffer_publish_bytes_per_frame=%.2f "
      "engine_task_queue_peak=%llu "
      "engine_task_preview_drained=%llu engine_task_sync_drained=%llu "
      "engine_task_drain_per_sec=%.2f engine_task_drain_avg_us=%.2f "
      "engine_task_oldest_age_peak_us=%llu "
      "preview_frame_drained=%llu preview_frame_dropped=%llu "
      "preview_camera_coalesced=%llu "
      "render_ticks_per_sec=%.2f",
      pointer_eps, static_cast<unsigned long long>(queue_peak),
      static_cast<unsigned long long>(pointer_move_coalesced),
      static_cast<unsigned long long>(pointer_move_dropped),
      request_bytes_per_second, response_bytes_per_second,
      static_cast<unsigned long long>(undo_count),
      static_cast<unsigned long long>(undo_request_bytes),
      static_cast<unsigned long long>(undo_response_bytes), undo_avg_ms,
      readback_ms, copy_ms, copy_bytes_per_frame,
      static_cast<unsigned long long>(engine_task_queue_peak),
      static_cast<unsigned long long>(engine_task_preview_drained),
      static_cast<unsigned long long>(engine_task_sync_drained),
      engine_task_drain_per_sec, engine_task_drain_avg_us,
      static_cast<unsigned long long>(engine_task_oldest_age_peak_us),
      static_cast<unsigned long long>(preview_frame_drained),
      static_cast<unsigned long long>(preview_frame_dropped),
      static_cast<unsigned long long>(preview_camera_coalesced),
      render_ticks_per_sec);

  metrics_window_start_ = now;
}

// ---------------------------------------------------------------------------
// Lifecycle
// ---------------------------------------------------------------------------

int64_t EnginePlugin::Init(int canvas_width, int canvas_height,
                           const std::string &assets, const std::string &docs,
                           const std::string &user_effects) {
  if (engine_) {
    return default_texture_id_;
  }

  const PresentationSize canvas_size =
      ClampPresentationSize(canvas_width, canvas_height);
  canvas_width = canvas_size.width;
  canvas_height = canvas_size.height;

  if (!CreateGLContext())
    return -1;

  // Make context current on THIS (platform) thread to call engine_create
  // (which calls gladLoadGL and creates GL resources).
  wglMakeCurrent(gl_hdc_, gl_ctx_);

  EngineInitParams params{};
  params.viewport_width = canvas_width;
  params.viewport_height = canvas_height;
  params.assets_path = assets.c_str();
  params.docs_path = docs.c_str();
  params.user_effects_path = user_effects.c_str();
  params.log_callback = nullptr; // Phase 5 wires up Dart log sink.

  engine_ = engine_create(&params);

  if (!engine_) {
    wglMakeCurrent(nullptr, nullptr);
    DestroyGLContext();
    return -1;
  }

  if (viewport_debug_enabled_) {
    engine_set_present_transparency_background(engine_, 1, 0.12f, 0.14f, 0.18f);
  }

  const EngineStatus resize_status =
      engine_resize(engine_, canvas_width, canvas_height);
  if (resize_status != ENGINE_STATUS_OK) {
    engine_destroy(engine_);
    engine_ = nullptr;
    wglMakeCurrent(nullptr, nullptr);
    DestroyGLContext();
    return -1;
  }

  // Release context — render thread will own it from now on.
  wglMakeCurrent(nullptr, nullptr);

  if (viewport_debug_enabled_) {
    debug_viewport_window_ = std::make_unique<DebugViewportWindow>();
    DebugViewportWindow::Callbacks callbacks;
    callbacks.on_resize = [this](int width, int height,
                                 double device_pixel_ratio) {
      HandleDebugViewportResize(width, height, device_pixel_ratio);
    };
    callbacks.on_focus_changed = [this](bool focused) {
      HandleDebugViewportFocusChanged(focused);
    };
    callbacks.on_closed = [this]() { HandleDebugViewportClosed(); };
    callbacks.on_pointer = [this](const EnginePointerEvent &event) {
      if (!DebugViewportInputAllowed(event)) {
        return;
      }
      {
        std::lock_guard<std::mutex> lock(debug_viewport_mutex_);
        if (event.phase == ENGINE_POINTER_DOWN) {
          debug_viewport_interaction_state_.stroke_active = true;
          debug_viewport_interaction_state_.stroke_pointer_id =
              event.pointer_id;
        } else if (event.phase == ENGINE_POINTER_UP ||
                   event.phase == ENGINE_POINTER_CANCEL) {
          debug_viewport_interaction_state_.stroke_active = false;
          debug_viewport_interaction_state_.stroke_pointer_id = 0;
        }
      }
      EnqueueInputEvent(event);
    };
    callbacks.on_pan = [this](float output_dx, float output_dy) {
      PostEngineTask([this, output_dx, output_dy]() {
        if (engine_) {
          engine_pan_viewport_by(engine_, output_dx, output_dy);
        }
      });
    };
    callbacks.on_zoom = [this](float anchor_output_x, float anchor_output_y,
                               float zoom_factor) {
      PostEngineTask([this, anchor_output_x, anchor_output_y, zoom_factor]() {
        if (engine_) {
          engine_zoom_viewport_at(engine_, anchor_output_x, anchor_output_y,
                                  zoom_factor);
        }
      });
    };
    if (!debug_viewport_window_->Create(
            GetModuleHandleW(nullptr), L"AnimationAPP Viewport Debug",
            canvas_width, canvas_height, callbacks)) {
      wglMakeCurrent(gl_hdc_, gl_ctx_);
      engine_destroy(engine_);
      engine_ = nullptr;
      wglMakeCurrent(nullptr, nullptr);
      DestroyGLContext();
      return -1;
    }
    default_texture_id_ = -1;
  } else {
    auto record = std::make_unique<HostTextureRecord>();
    record->owner = this;
    AllocateBuffers(*record, canvas_width, canvas_height,
                    /*reset_presentation=*/true);

    record->texture_variant =
        std::make_unique<flutter::TextureVariant>(flutter::PixelBufferTexture(
            [this, record_ptr = record.get()](
                size_t w, size_t h) -> const FlutterDesktopPixelBuffer * {
              return CopyPixelBuffer(record_ptr, w, h);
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
  }

  // Start render thread.
  running_.store(true);
  render_thread_ = std::thread([this] { RenderLoop(); });

  return default_texture_id_;
}

void EnginePlugin::Resize(int width, int height) {
  if (!engine_)
    return;
  ResizeOutputTexture(width, height);
}

bool EnginePlugin::ResizeOutputTexture(int canvas_width, int canvas_height) {
  if (!engine_ || canvas_width <= 0 || canvas_height <= 0) {
    return false;
  }
  if (viewport_debug_enabled_) {
    std::lock_guard<std::mutex> lock(debug_viewport_mutex_);
    debug_viewport_width_ = canvas_width;
    debug_viewport_height_ = canvas_height;
    return true;
  }

  const PresentationSize canvas_size =
      ClampPresentationSize(canvas_width, canvas_height);
  canvas_width = canvas_size.width;
  canvas_height = canvas_size.height;

  EngineStatus status = ENGINE_STATUS_OK;
  try {
    RunEngineTaskSync([this, canvas_width, canvas_height, &status]() {
      status = engine_ ? engine_resize(engine_, canvas_width, canvas_height)
                       : ENGINE_STATUS_INVALID_HANDLE;
      if (status == ENGINE_STATUS_OK) {
        std::lock_guard<std::mutex> lock(buffer_mutex_);
        HostTextureRecord *record = GetTextureRecordLocked();
        if (record) {
          // Keep the old presentation buffer valid until the next rendered
          // frame publishes matching-size pixels into pres_buf.
          if (record->width != canvas_width ||
              record->height != canvas_height || record->back_buf.empty()) {
            AllocateBuffers(*record, canvas_width, canvas_height,
                            /*reset_presentation=*/false);
          }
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
  if (!engine_)
    return;

  running_.store(false);
  buffer_cv_.notify_all();
  task_cv_.notify_all();
  input_cv_.notify_all();
  if (render_thread_.joinable())
    render_thread_.join();

  ClearThumbnailTextures();
  {
    std::lock_guard<std::mutex> lock(export_job_mutex_);
    export_job_state_ = ExportJobState{};
  }
  {
    std::lock_guard<std::mutex> lock(export_event_mutex_);
    pending_export_events_.clear();
  }

  // engine_destroy must be called with the context current.
  wglMakeCurrent(gl_hdc_, gl_ctx_);
  if (viewport_debug_enabled_ && debug_viewport_window_ &&
      debug_viewport_window_->hdc()) {
    wglMakeCurrent(debug_viewport_window_->hdc(), gl_ctx_);
  }
  engine_destroy(engine_);
  engine_ = nullptr;
  wglMakeCurrent(nullptr, nullptr);

  {
    std::unique_lock<std::mutex> lock(buffer_mutex_);
    buffer_cv_.wait(lock,
                    [this] { return AllPresentationReadersReleasedLocked(); });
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

  if (debug_viewport_window_) {
    debug_viewport_window_->Destroy();
    debug_viewport_window_.reset();
  }

  DestroyGLContext();
}

// ---------------------------------------------------------------------------
// Render loop (runs on dedicated thread)
// ---------------------------------------------------------------------------

void EnginePlugin::RenderLoop() {
  HDC present_hdc = gl_hdc_;
  if (viewport_debug_enabled_ && debug_viewport_window_ &&
      debug_viewport_window_->hdc()) {
    present_hdc = debug_viewport_window_->hdc();
  }
  wglMakeCurrent(present_hdc, gl_ctx_);

  using clock = std::chrono::steady_clock;
  auto next_tick = clock::now();
  bool playback_clock_active = false;
  auto playback_next_frame_time = next_tick;
  auto playback_interval = CompositionFrameInterval();
  constexpr uint32_t kMaxPlaybackFramesPerPump = 240u;
  int64_t last_trace_frame_index = std::numeric_limits<int64_t>::min();
  uint64_t duplicate_same_frame_ticks = 0u;
  uint64_t camera_only_playback_ticks = 0u;
  std::vector<std::uint8_t> debug_readback_buffer;
  int debug_readback_width = 0;
  int debug_readback_height = 0;

  while (running_.load()) {
    const bool had_input = DrainInputEvents();
    const bool playback_active =
        preview_playback_active_.load(std::memory_order_relaxed);
    const bool allow_frame_drop =
        preview_frame_drop_allowed_.load(std::memory_order_relaxed);
    const auto interval = CompositionFrameInterval();
    const auto tick_started = clock::now();
    uint32_t playback_advance_frames = 0u;
    if (playback_active) {
      if (!allow_frame_drop) {
        if (!playback_clock_active || interval != playback_interval) {
          playback_clock_active = true;
          playback_next_frame_time = tick_started;
        }
        playback_interval = interval;
        if (playback_next_frame_time <= tick_started) {
          playback_advance_frames = 1u;
          // No-drop preserves comp frames, but the clock must stay anchored to
          // real time so late ticks can catch up without drifting behind audio.
          playback_next_frame_time += playback_interval;
        }
      } else {
        if (!playback_clock_active || interval != playback_interval) {
          playback_clock_active = true;
          playback_next_frame_time = tick_started;
          playback_interval = interval;
        }
        while (playback_next_frame_time <= tick_started &&
               playback_advance_frames < kMaxPlaybackFramesPerPump) {
          ++playback_advance_frames;
          playback_next_frame_time += playback_interval;
        }
        if (playback_advance_frames == kMaxPlaybackFramesPerPump &&
            playback_next_frame_time <= tick_started) {
          playback_next_frame_time = tick_started + playback_interval;
        }
      }
    } else {
      playback_clock_active = false;
      playback_interval = interval;
    }
    const bool defer_camera_preview =
        playback_active && playback_advance_frames == 0u;
    const uint64_t deferred_camera_depth =
        defer_camera_preview
            ? preview_camera_queue_depth_.load(std::memory_order_relaxed)
            : 0u;
    if (PlaybackTraceEnabled() && deferred_camera_depth != 0u) {
      LogPlaybackTrace(
          "[playback.trace] camera_preview deferred depth=%llu "
          "next_playback_in_ms=%lld",
          static_cast<unsigned long long>(deferred_camera_depth),
          static_cast<long long>(
              std::chrono::duration_cast<std::chrono::milliseconds>(
                  playback_next_frame_time - tick_started)
                  .count()));
    }
    const bool ran_camera_preview =
        defer_camera_preview ? false : DrainViewportPreviewCommands();
    // Drain queued engine tasks before scrub preview seeks. Playback stop posts
    // engine_stop_audio here; processing it first keeps audio from advancing
    // under a newly requested scrub frame without blocking the Flutter thread.
    const bool ran_tasks = DrainEngineTasks();
    HostTextureRecord::PresentationMetadata preview_frame_metadata{};
    const bool preview_frame_event =
        DrainPreviewFrameRequest(&preview_frame_metadata);

    int64_t texture_to_mark = -1;
    bool emit_presentation_event = false;
    HostTextureRecord::PresentationMetadata event_metadata{};
    HostTextureRecord *record = nullptr;
    EnginePresentationPumpResult pump_result{};
    pump_result.struct_size =
        static_cast<uint32_t>(sizeof(EnginePresentationPumpResult));
    bool can_render = false;
    {
      std::unique_lock<std::mutex> lock(buffer_mutex_);
      if (!running_.load()) {
        break;
      }
      if (viewport_debug_enabled_) {
        const bool window_presentable =
            debug_viewport_window_ && debug_viewport_window_->hdc();
        can_render = window_presentable;
      } else {
        record = GetTextureRecordLocked();
        if (record && record->active && !record->back_buf.empty()) {
          texture_record_rendering_ = true;
          can_render = true;
        }
      }
    }

    if (can_render) {
      EnginePresentationPumpParams params =
          engine_presentation_pump_params_defaults();
      params.playback_active = playback_active ? 1 : 0;
      params.playback_advance_frames = playback_advance_frames;
      params.allow_frame_drop = allow_frame_drop ? 1 : 0;
      params.force_present = 0;

      void *pump_dst = nullptr;
      if (viewport_debug_enabled_) {
        int output_width = 0;
        int output_height = 0;
        {
          std::lock_guard<std::mutex> lock(debug_viewport_mutex_);
          output_width = debug_viewport_width_;
          output_height = debug_viewport_height_;
        }
        if (output_width > 0 && output_height > 0) {
          const size_t required_bytes = static_cast<size_t>(output_width) *
                                        static_cast<size_t>(output_height) * 4u;
          if (debug_readback_width != output_width ||
              debug_readback_height != output_height ||
              debug_readback_buffer.size() != required_bytes) {
            debug_readback_buffer.resize(required_bytes);
            debug_readback_width = output_width;
            debug_readback_height = output_height;
          }
          pump_dst = debug_readback_buffer.data();
        } else {
          debug_readback_buffer.clear();
          debug_readback_width = 0;
          debug_readback_height = 0;
        }
      } else {
        pump_dst = record->back_buf.data();
      }

      (void)engine_pump_presentation(engine_, &params, pump_dst, 0,
                                     &pump_result);

      if (viewport_debug_enabled_) {
        const EngineStatus present_status =
            engine_render_frame_to_current_surface(engine_, 0);
        if (present_status == ENGINE_STATUS_OK && debug_viewport_window_ &&
            debug_viewport_window_->hdc()) {
          SwapBuffers(debug_viewport_window_->hdc());
        }
      }
    }

    if (!viewport_debug_enabled_) {
      std::unique_lock<std::mutex> lock(buffer_mutex_);
      const bool published = can_render && pump_result.readback_published != 0;
      const bool presentation_work = pump_result.rendered != 0 ||
                                     pump_result.readback_queued != 0 ||
                                     pump_result.readback_published != 0 ||
                                     pump_result.readback_skipped != 0;
      const bool playback_frame_event =
          pump_result.playback_frame_advanced != 0;
      if (can_render &&
          (presentation_work || playback_frame_event || preview_frame_event)) {
        if (presentation_work) {
          readback_time_us_window_.fetch_add(pump_result.readback_time_us,
                                             std::memory_order_relaxed);
          readback_samples_window_.fetch_add(1, std::memory_order_relaxed);
        }

        buffer_cv_.wait(lock, [record, published, this] {
          return (!published || record->pres_buf_readers == 0) ||
                 !running_.load();
        });
        if (!running_.load()) {
          texture_record_rendering_ = false;
          lock.unlock();
          buffer_cv_.notify_all();
          break;
        }

        const size_t presented_bytes = record->back_buf.size();
        if (published && record->pres_buf.size() != presented_bytes) {
          record->pres_buf.resize(presented_bytes);
        }

        const auto copy_start = std::chrono::steady_clock::now();
        if (published) {
          record->pres_buf.swap(record->back_buf);
        }
        const auto copy_end = std::chrono::steady_clock::now();
        if (published) {
          record->back_metadata.composition_id =
              pump_result.published_composition_id;
          record->back_metadata.frame_index = pump_result.published_frame_index;
          record->back_metadata.render_time_us = pump_result.render_time_us;
          record->back_metadata.readback_time_us = pump_result.readback_time_us;
          record->back_metadata.publish_time_us = static_cast<uint64_t>(
              std::chrono::duration_cast<std::chrono::microseconds>(copy_end -
                                                                    copy_start)
                  .count());
          record->back_metadata.content_rendered =
              pump_result.content_rendered != 0;
          record->back_metadata.reason =
              pump_result.audio_clock_active != 0 ? "audio-clock" : "published";
          record->presented_metadata = record->back_metadata;
        }
        buffer_copy_bytes_window_.fetch_add(published ? presented_bytes : 0u,
                                            std::memory_order_relaxed);
        if (presentation_work) {
          buffer_copy_time_us_window_.fetch_add(
              static_cast<uint64_t>(
                  std::chrono::duration_cast<std::chrono::microseconds>(
                      copy_end - copy_start)
                      .count()),
              std::memory_order_relaxed);
          buffer_copy_samples_window_.fetch_add(1, std::memory_order_relaxed);
        }
        if (published) {
          record->presented_width = record->width;
          record->presented_height = record->height;
          record->buf_ready = true;
        }
        if (published) {
          texture_to_mark = record->texture_id;
          event_metadata = record->presented_metadata;
          emit_presentation_event = true;
        }
        if (!published && pump_result.readback_skipped != 0) {
          event_metadata.composition_id =
              preview_frame_event ? preview_frame_metadata.composition_id
                                  : pump_result.queued_composition_id;
          event_metadata.frame_index = preview_frame_event
                                           ? preview_frame_metadata.frame_index
                                           : pump_result.queued_frame_index;
          event_metadata.render_time_us = pump_result.render_time_us;
          event_metadata.readback_time_us = pump_result.readback_time_us;
          event_metadata.publish_time_us = 0u;
          event_metadata.content_rendered = false;
          event_metadata.reason = preview_frame_event
                                      ? "preview-frame-readback-skipped"
                                      : "readback-skipped";
          emit_presentation_event = true;
        } else if (!published && playback_frame_event &&
                   pump_result.readback_queued == 0) {
          event_metadata.composition_id = pump_result.queued_composition_id;
          event_metadata.frame_index = pump_result.queued_frame_index;
          event_metadata.render_time_us = pump_result.render_time_us;
          event_metadata.readback_time_us = pump_result.readback_time_us;
          event_metadata.publish_time_us = 0u;
          event_metadata.content_rendered = false;
          event_metadata.reason = "playback-frame";
          emit_presentation_event = true;
        }
        if (!published && !playback_frame_event && preview_frame_event &&
            pump_result.readback_queued == 0) {
          event_metadata = preview_frame_metadata;
          event_metadata.render_time_us = pump_result.render_time_us;
          event_metadata.readback_time_us = pump_result.readback_time_us;
          event_metadata.publish_time_us = 0u;
          event_metadata.content_rendered = false;
          emit_presentation_event = true;
        }
      }

      if (can_render) {
        texture_record_rendering_ = false;
      }
      lock.unlock();
      buffer_cv_.notify_all();
    } else {
      const bool published = can_render && pump_result.readback_published != 0;
      const bool playback_frame_event =
          pump_result.playback_frame_advanced != 0;
      if (published) {
        event_metadata.composition_id = pump_result.published_composition_id;
        event_metadata.frame_index = pump_result.published_frame_index;
        event_metadata.render_time_us = pump_result.render_time_us;
        event_metadata.readback_time_us = pump_result.readback_time_us;
        event_metadata.publish_time_us = 0u;
        event_metadata.content_rendered = pump_result.content_rendered != 0;
        event_metadata.reason = pump_result.audio_clock_active != 0
                                    ? "debug-audio-clock"
                                    : "debug-published";
        emit_presentation_event = true;
      }
      if (!published && pump_result.readback_skipped != 0) {
        event_metadata.composition_id =
            preview_frame_event ? preview_frame_metadata.composition_id
                                : pump_result.queued_composition_id;
        event_metadata.frame_index = preview_frame_event
                                         ? preview_frame_metadata.frame_index
                                         : pump_result.queued_frame_index;
        event_metadata.render_time_us = pump_result.render_time_us;
        event_metadata.readback_time_us = pump_result.readback_time_us;
        event_metadata.publish_time_us = 0u;
        event_metadata.content_rendered = false;
        event_metadata.reason = preview_frame_event
                                    ? "debug-preview-frame-readback-skipped"
                                    : "debug-readback-skipped";
        emit_presentation_event = true;
      } else if (!published && playback_frame_event &&
                 pump_result.readback_queued == 0) {
        event_metadata.composition_id = pump_result.queued_composition_id;
        event_metadata.frame_index = pump_result.queued_frame_index;
        event_metadata.render_time_us = pump_result.render_time_us;
        event_metadata.readback_time_us = pump_result.readback_time_us;
        event_metadata.publish_time_us = 0u;
        event_metadata.content_rendered = false;
        event_metadata.reason = "debug-playback-frame";
        emit_presentation_event = true;
      }
    }

    if (!viewport_debug_enabled_ && texture_to_mark != -1) {
      texture_registrar_->MarkTextureFrameAvailable(texture_to_mark);
    }
    if (emit_presentation_event) {
      EmitPresentationEvent(event_metadata);
    }

    if (PlaybackTraceEnabled() &&
        (pump_result.rendered != 0 || pump_result.readback_published != 0 ||
         pump_result.playback_frame_advanced != 0)) {
      render_tick_count_window_.fetch_add(1, std::memory_order_relaxed);
      const int64_t trace_frame_index = pump_result.readback_published != 0
                                            ? pump_result.published_frame_index
                                            : pump_result.queued_frame_index;
      const bool same_frame_tick = trace_frame_index == last_trace_frame_index;
      if (same_frame_tick) {
        ++duplicate_same_frame_ticks;
      }
      last_trace_frame_index = trace_frame_index;
      if (playback_active && ran_camera_preview &&
          pump_result.playback_frame_advanced == 0) {
        ++camera_only_playback_ticks;
      }
      LogPlaybackTrace(
          "[playback.trace] render_tick can_render=%d ran_tasks=%d "
          "had_input=%d camera_preview=%d rendered=%d readback_queued=%d "
          "readback_published=%d readback_skipped=%d playback_advanced=%d "
          "audio_clock=%d audio_seeked=%d "
          "comp_drop_allowed=%d preview_frame=%d composition_id=%u "
          "frame_index=%lld "
          "render_us=%llu readback_us=%llu same_frame=%d "
          "same_frame_ticks=%llu camera_only_playback_ticks=%llu "
          "camera_deferred=%d",
          can_render ? 1 : 0, ran_tasks ? 1 : 0, had_input ? 1 : 0,
          ran_camera_preview ? 1 : 0, pump_result.rendered,
          pump_result.readback_queued, pump_result.readback_published,
          pump_result.readback_skipped, pump_result.playback_frame_advanced,
          pump_result.audio_clock_active, pump_result.audio_clock_seeked,
          allow_frame_drop ? 1 : 0, preview_frame_event ? 1 : 0,
          static_cast<unsigned>(pump_result.readback_published != 0
                                    ? pump_result.published_composition_id
                                    : pump_result.queued_composition_id),
          static_cast<long long>(trace_frame_index),
          static_cast<unsigned long long>(pump_result.render_time_us),
          static_cast<unsigned long long>(pump_result.readback_time_us),
          same_frame_tick ? 1 : 0,
          static_cast<unsigned long long>(duplicate_same_frame_ticks),
          static_cast<unsigned long long>(camera_only_playback_ticks),
          defer_camera_preview ? 1 : 0);
    }

    next_tick =
        playback_active ? playback_next_frame_time : (clock::now() + interval);
    const auto now = clock::now();
    if (!playback_active && next_tick <= now) {
      next_tick = now + interval;
    }
    std::unique_lock<std::mutex> wait_lock(task_mutex_);
    task_cv_.wait_until(wait_lock, next_tick, [this, playback_active] {
      return !running_.load() ||
             engine_task_queue_depth_.load(std::memory_order_relaxed) != 0u ||
             (!playback_active && preview_camera_queue_depth_.load(
                                      std::memory_order_relaxed) != 0u) ||
             preview_frame_queue_depth_.load(std::memory_order_relaxed) != 0u ||
             input_queue_depth_.load(std::memory_order_relaxed) != 0u;
    });

    LogBridgeTransportMetricsIfNeeded();
  }

  wglMakeCurrent(nullptr, nullptr);
}

// ---------------------------------------------------------------------------
// PixelBufferTexture callback (Flutter raster thread)
// ---------------------------------------------------------------------------

const FlutterDesktopPixelBuffer *
EnginePlugin::CopyPixelBuffer(HostTextureRecord *record, size_t /*width*/,
                              size_t /*height*/) {
  std::lock_guard<std::mutex> lock(buffer_mutex_);
  if (!record || !record->active || !record->buf_ready ||
      record->pres_buf.empty() || record->presented_width <= 0 ||
      record->presented_height <= 0) {
    return nullptr;
  }

  ++record->pres_buf_readers;
  record->desktop_pixel_buffer.buffer = record->pres_buf.data();
  record->desktop_pixel_buffer.width =
      static_cast<size_t>(record->presented_width);
  record->desktop_pixel_buffer.height =
      static_cast<size_t>(record->presented_height);
  record->desktop_pixel_buffer.release_callback = [](void *release_context) {
    auto *record = static_cast<HostTextureRecord *>(release_context);
    EnginePlugin *plugin = record->owner;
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
    const flutter::MethodCall<flutter::EncodableValue> &call,
    std::unique_ptr<flutter::MethodResult<flutter::EncodableValue>> result) {
  const auto &name = call.method_name();

  if (name == "init") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "init expects a map");
      return;
    }

    int w = GetArg<int>(*args, "width", 800);
    int h = GetArg<int>(*args, "height", 600);

    std::string assets = GetArg<std::string>(*args, "assetsPath", "assets/");
    std::string docs = GetArg<std::string>(*args, "docsPath", "");
    std::string user_effects =
        GetArg<std::string>(*args, "userEffectsPath", "");

    int64_t tid = Init(w, h, assets, docs, user_effects);
    const bool init_succeeded =
        tid != -1 || (viewport_debug_enabled_ && engine_ != nullptr);
    if (!init_succeeded) {
      result->Error("INIT_FAILED", "engine_create failed");
    } else {
      flutter::EncodableMap payload{
          {flutter::EncodableValue("textureId"), flutter::EncodableValue(tid)},
          {flutter::EncodableValue("initialized"),
           flutter::EncodableValue(true)},
          {flutter::EncodableValue("viewportDebugState"),
           ViewportDebugStateValue()},
      };
      result->Success(flutter::EncodableValue(payload));
    }

  } else if (name == "logMessage") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "logMessage expects a map");
      return;
    }
    const int level = GetArg<int>(*args, "level", 0);
    const std::string message = GetArg<std::string>(*args, "message", "");
    if (message.empty()) {
      result->Error("BAD_ARGS", "logMessage missing field: message");
      return;
    }
    HostEngineLog(level, "%s", message.c_str());
    result->Success(StatusOkValue());

  } else if (name == "resize") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "resize expects a map");
      return;
    }
    if (!engine_) {
      result->Error("RESIZE_FAILED", "missing engine instance");
      return;
    }
    const int width = GetArg<int>(*args, "width", 0);
    const int height = GetArg<int>(*args, "height", 0);
    if (!ResizeOutputTexture(width, height)) {
      const auto detail = ReadEngineLastError();
      result->Error("RESIZE_FAILED", detail.empty() ? "resize failed" : detail);
      return;
    }
    result->Success(
        flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK)));

  } else if (name == "getViewportDebugState") {
    result->Success(ViewportDebugStateValue());

  } else if (name == "setViewportInteractionState") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "setViewportInteractionState expects a map");
      return;
    }
    UpdateViewportInteractionState(*args, &result);
    return;

  } else if (name == "setViewportCameraContext") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "setViewportCameraContext expects a map");
      return;
    }
    if (!engine_) {
      result->Error("SET_VIEWPORT_CAMERA_CONTEXT_FAILED",
                    "missing engine instance");
      return;
    }

    EngineViewportCameraContext camera_context =
        engine_viewport_camera_context_defaults_v1();
    std::string parse_error;
    if (!ParseViewportCameraContext(*args, "setViewportCameraContext",
                                    &camera_context, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }
    if (viewport_debug_enabled_) {
      std::lock_guard<std::mutex> lock(debug_viewport_mutex_);
      if (debug_viewport_width_ > 0 && debug_viewport_height_ > 0) {
        camera_context.viewport_width =
            static_cast<uint32_t>(debug_viewport_width_);
        camera_context.viewport_height =
            static_cast<uint32_t>(debug_viewport_height_);
        camera_context.device_pixel_ratio = 1.0f;
      }
      debug_viewport_camera_context_ = camera_context;
      debug_viewport_camera_context_valid_ = true;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, &camera_context, &status]() {
        status = engine_ ? engine_set_viewport_camera_context(engine_,
                                                              &camera_context)
                         : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception &e) {
      result->Error("SET_VIEWPORT_CAMERA_CONTEXT_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(),
                              "SET_VIEWPORT_CAMERA_CONTEXT_FAILED",
                              "engine_set_viewport_camera_context", status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "panViewportBy") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "panViewportBy expects a map");
      return;
    }
    if (!engine_) {
      result->Error("PAN_VIEWPORT_FAILED", "missing engine instance");
      return;
    }
    double output_dx = 0.0;
    double output_dy = 0.0;
    const auto dx_it = args->find(flutter::EncodableValue("outputDx"));
    const auto dy_it = args->find(flutter::EncodableValue("outputDy"));
    if (dx_it == args->end() || dy_it == args->end() ||
        !ReadNumber(dx_it->second, &output_dx) ||
        !ReadNumber(dy_it->second, &output_dy) || !std::isfinite(output_dx) ||
        !std::isfinite(output_dy)) {
      result->Error("BAD_ARGS",
                    "panViewportBy requires finite outputDx/outputDy");
      return;
    }

    EnqueueViewportPan(output_dx, output_dy);
    result->Success(StatusOkValue());

  } else if (name == "zoomViewportAt") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "zoomViewportAt expects a map");
      return;
    }
    if (!engine_) {
      result->Error("ZOOM_VIEWPORT_FAILED", "missing engine instance");
      return;
    }
    double anchor_output_x = 0.0;
    double anchor_output_y = 0.0;
    double zoom_factor = 0.0;
    const auto x_it = args->find(flutter::EncodableValue("anchorOutputX"));
    const auto y_it = args->find(flutter::EncodableValue("anchorOutputY"));
    const auto factor_it = args->find(flutter::EncodableValue("zoomFactor"));
    if (x_it == args->end() || y_it == args->end() ||
        factor_it == args->end() ||
        !ReadNumber(x_it->second, &anchor_output_x) ||
        !ReadNumber(y_it->second, &anchor_output_y) ||
        !ReadNumber(factor_it->second, &zoom_factor) ||
        !std::isfinite(anchor_output_x) || !std::isfinite(anchor_output_y) ||
        !std::isfinite(zoom_factor)) {
      result->Error("BAD_ARGS", "zoomViewportAt requires finite "
                                "anchorOutputX/anchorOutputY/zoomFactor");
      return;
    }

    EnqueueViewportZoom(anchor_output_x, anchor_output_y, zoom_factor);
    result->Success(StatusOkValue());

  } else if (name == "resetViewportCamera") {
    if (!engine_) {
      result->Error("RESET_VIEWPORT_CAMERA_FAILED", "missing engine instance");
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, &status]() {
        status = engine_ ? engine_reset_viewport_camera(engine_)
                         : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception &e) {
      result->Error("RESET_VIEWPORT_CAMERA_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "RESET_VIEWPORT_CAMERA_FAILED",
                              "engine_reset_viewport_camera", status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "setViewportActualSize") {
    if (!engine_) {
      result->Error("SET_VIEWPORT_ACTUAL_SIZE_FAILED",
                    "missing engine instance");
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, &status]() {
        status = engine_ ? engine_set_viewport_actual_size(engine_)
                         : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception &e) {
      result->Error("SET_VIEWPORT_ACTUAL_SIZE_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "SET_VIEWPORT_ACTUAL_SIZE_FAILED",
                              "engine_set_viewport_actual_size", status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "setViewportSamplingMode") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "setViewportSamplingMode expects a map");
      return;
    }
    if (!engine_) {
      result->Error("SET_VIEWPORT_SAMPLING_MODE_FAILED",
                    "missing engine instance");
      return;
    }
    const int mode_value = GetArg<int>(*args, "mode", -1);
    if (mode_value != static_cast<int>(ENGINE_VIEWPORT_SAMPLING_PIXELATED) &&
        mode_value != static_cast<int>(ENGINE_VIEWPORT_SAMPLING_FILTERED)) {
      result->Error("BAD_ARGS",
                    "setViewportSamplingMode requires supported mode");
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, &status, mode_value]() {
        status = engine_
                     ? engine_set_viewport_sampling_mode(
                           engine_,
                           static_cast<EngineViewportSamplingMode>(mode_value))
                     : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception &e) {
      result->Error("SET_VIEWPORT_SAMPLING_MODE_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "SET_VIEWPORT_SAMPLING_MODE_FAILED",
                              "engine_set_viewport_sampling_mode", status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "setViewportProxyLevel") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "setViewportProxyLevel expects a map");
      return;
    }
    if (!engine_) {
      result->Error("SET_VIEWPORT_PROXY_LEVEL_FAILED",
                    "missing engine instance");
      return;
    }
    const int level_value = GetArg<int>(*args, "level", -1);
    if (level_value != static_cast<int>(ENGINE_VIEWPORT_PROXY_FULL) &&
        level_value != static_cast<int>(ENGINE_VIEWPORT_PROXY_HALF) &&
        level_value != static_cast<int>(ENGINE_VIEWPORT_PROXY_THIRD) &&
        level_value != static_cast<int>(ENGINE_VIEWPORT_PROXY_QUARTER)) {
      result->Error("BAD_ARGS",
                    "setViewportProxyLevel requires supported level");
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, &status, level_value]() {
        status = engine_
                     ? engine_set_viewport_proxy_level(
                           engine_,
                           static_cast<EngineViewportProxyLevel>(level_value))
                     : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception &e) {
      result->Error("SET_VIEWPORT_PROXY_LEVEL_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "SET_VIEWPORT_PROXY_LEVEL_FAILED",
                              "engine_set_viewport_proxy_level", status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "setTransformOverlaySettings") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "setTransformOverlaySettings expects a map");
      return;
    }
    if (!engine_) {
      result->Error("SET_TRANSFORM_OVERLAY_SETTINGS_FAILED",
                    "missing engine instance");
      return;
    }

    EngineTransformOverlaySettings settings =
        engine_transform_overlay_settings_defaults_v1();
    std::string parse_error;
    if (!ParseTransformOverlaySettings(*args, "setTransformOverlaySettings",
                                       &settings, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, &status, &settings]() {
        status = engine_
                     ? engine_set_transform_overlay_settings(engine_, &settings)
                     : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception &e) {
      result->Error("SET_TRANSFORM_OVERLAY_SETTINGS_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(),
                              "SET_TRANSFORM_OVERLAY_SETTINGS_FAILED",
                              "engine_set_transform_overlay_settings", status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "createProject") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "createProject expects a map");
      return;
    }
    if (!engine_) {
      result->Error("CREATE_PROJECT_FAILED", "missing engine instance");
      return;
    }

    EngineCompositionSettingsParams params{};
    std::string parse_error;
    if (!ParseCompositionSettingsParams(*args, "createProject", &params,
                                        &parse_error, false)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    EngineProjectSnapshot snapshot = engine_project_snapshot_defaults_v1();
    std::vector<EngineCompositionSummary> compositions;
    EngineImportedMediaBatch imported_media =
        engine_imported_media_batch_defaults_v1();
    EngineMissingMediaBatch missing_media =
        engine_missing_media_batch_defaults_v1();
    try {
      RunEngineTaskSync([this, &params, &status, &snapshot, &compositions,
                         &imported_media, &missing_media]() {
        if (!engine_) {
          status = ENGINE_STATUS_INVALID_HANDLE;
          return;
        }
        status = engine_create_project(engine_, &params);
        if (status == ENGINE_STATUS_OK) {
          status =
              ReadProjectSnapshotFromEngine(engine_, &snapshot, &compositions,
                                            &imported_media, &missing_media);
        }
      });
    } catch (const std::exception &e) {
      engine_release_imported_media_batch(&imported_media);
      engine_release_missing_media_batch(&missing_media);
      result->Error("CREATE_PROJECT_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "CREATE_PROJECT_FAILED",
                              "engine_create_project", status);
      return;
    }

    ClearThumbnailTextures();
    result->Success(flutter::EncodableValue(LifecycleProjectResult(
        snapshot, compositions, imported_media, missing_media)));
    engine_release_imported_media_batch(&imported_media);
    engine_release_missing_media_batch(&missing_media);

  } else if (name == "createComposition") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "createComposition expects a map");
      return;
    }
    if (!engine_) {
      result->Error("CREATE_COMPOSITION_FAILED", "missing engine instance");
      return;
    }

    EngineCompositionSettingsParams params{};
    std::string parse_error;
    if (!ParseCompositionSettingsParams(*args, "createComposition", &params,
                                        &parse_error, false)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    uint32_t composition_id = 0u;
    EngineProjectSnapshot snapshot = engine_project_snapshot_defaults_v1();
    std::vector<EngineCompositionSummary> compositions;
    EngineImportedMediaBatch imported_media =
        engine_imported_media_batch_defaults_v1();
    EngineMissingMediaBatch missing_media =
        engine_missing_media_batch_defaults_v1();
    try {
      RunEngineTaskSync([this, &params, &status, &composition_id, &snapshot,
                         &compositions, &imported_media, &missing_media]() {
        if (!engine_) {
          status = ENGINE_STATUS_INVALID_HANDLE;
          return;
        }
        status = engine_create_composition(engine_, &params, &composition_id);
        if (status != ENGINE_STATUS_OK) {
          return;
        }
        status = ReadProjectSnapshotFromEngine(
            engine_, &snapshot, &compositions, &imported_media, &missing_media);
      });
    } catch (const std::exception &e) {
      engine_release_imported_media_batch(&imported_media);
      engine_release_missing_media_batch(&missing_media);
      result->Error("CREATE_COMPOSITION_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "CREATE_COMPOSITION_FAILED",
                              "engine_create_composition", status);
      return;
    }
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("compositionId"),
         flutter::EncodableValue(static_cast<int64_t>(composition_id))},
        {flutter::EncodableValue("projectSnapshot"),
         flutter::EncodableValue(ProjectSnapshotMap(
             snapshot, compositions, imported_media, missing_media))},
    }));
    engine_release_imported_media_batch(&imported_media);
    engine_release_missing_media_batch(&missing_media);

  } else if (name == "updateCompositionSettings") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "updateCompositionSettings expects a map");
      return;
    }
    if (!engine_) {
      result->Error("UPDATE_COMPOSITION_SETTINGS_FAILED",
                    "missing engine instance");
      return;
    }

    EngineCompositionSettingsParams params{};
    std::string parse_error;
    if (!ParseCompositionSettingsParams(*args, "updateCompositionSettings",
                                        &params, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, &params, &status]() {
        status = engine_ ? engine_update_composition_settings(engine_, &params)
                         : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception &e) {
      result->Error("UPDATE_COMPOSITION_SETTINGS_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(),
                              "UPDATE_COMPOSITION_SETTINGS_FAILED",
                              "engine_update_composition_settings", status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "setDefaultComposition") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "setDefaultComposition expects a map");
      return;
    }
    if (!engine_) {
      result->Error("SET_DEFAULT_COMPOSITION_FAILED",
                    "missing engine instance");
      return;
    }

    uint32_t composition_id = 0u;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "setDefaultComposition",
                            &composition_id, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    EngineProjectSnapshot snapshot = engine_project_snapshot_defaults_v1();
    std::vector<EngineCompositionSummary> compositions;
    EngineImportedMediaBatch imported_media =
        engine_imported_media_batch_defaults_v1();
    EngineMissingMediaBatch missing_media =
        engine_missing_media_batch_defaults_v1();
    try {
      RunEngineTaskSync([this, composition_id, &status, &snapshot,
                         &compositions, &imported_media, &missing_media]() {
        if (!engine_) {
          status = ENGINE_STATUS_INVALID_HANDLE;
          return;
        }
        status = engine_set_default_composition(engine_, composition_id);
        if (status != ENGINE_STATUS_OK) {
          return;
        }
        status = ReadProjectSnapshotFromEngine(
            engine_, &snapshot, &compositions, &imported_media, &missing_media);
      });
    } catch (const std::exception &e) {
      engine_release_imported_media_batch(&imported_media);
      engine_release_missing_media_batch(&missing_media);
      result->Error("SET_DEFAULT_COMPOSITION_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "SET_DEFAULT_COMPOSITION_FAILED",
                              "engine_set_default_composition", status);
      return;
    }
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("projectSnapshot"),
         flutter::EncodableValue(ProjectSnapshotMap(
             snapshot, compositions, imported_media, missing_media))},
    }));
    engine_release_imported_media_batch(&imported_media);
    engine_release_missing_media_batch(&missing_media);

  } else if (name == "renameComposition") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "renameComposition expects a map");
      return;
    }
    if (!engine_) {
      result->Error("RENAME_COMPOSITION_FAILED", "missing engine instance");
      return;
    }

    uint32_t composition_id = 0u;
    std::string composition_name;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "renameComposition",
                            &composition_id, &parse_error) ||
        !ReadRequiredNonEmptyString(*args, "name", "renameComposition",
                                    &composition_name, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    EngineProjectSnapshot snapshot = engine_project_snapshot_defaults_v1();
    std::vector<EngineCompositionSummary> compositions;
    EngineImportedMediaBatch imported_media =
        engine_imported_media_batch_defaults_v1();
    EngineMissingMediaBatch missing_media =
        engine_missing_media_batch_defaults_v1();
    try {
      RunEngineTaskSync([this, composition_id, &composition_name, &status,
                         &snapshot, &compositions, &imported_media,
                         &missing_media]() {
        if (!engine_) {
          status = ENGINE_STATUS_INVALID_HANDLE;
          return;
        }
        status = engine_rename_composition(engine_, composition_id,
                                           composition_name.c_str());
        if (status != ENGINE_STATUS_OK) {
          return;
        }
        status = ReadProjectSnapshotFromEngine(
            engine_, &snapshot, &compositions, &imported_media, &missing_media);
      });
    } catch (const std::exception &e) {
      engine_release_imported_media_batch(&imported_media);
      engine_release_missing_media_batch(&missing_media);
      result->Error("RENAME_COMPOSITION_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "RENAME_COMPOSITION_FAILED",
                              "engine_rename_composition", status);
      return;
    }
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("projectSnapshot"),
         flutter::EncodableValue(ProjectSnapshotMap(
             snapshot, compositions, imported_media, missing_media))},
    }));
    engine_release_imported_media_batch(&imported_media);
    engine_release_missing_media_batch(&missing_media);

  } else if (name == "deleteComposition") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "deleteComposition expects a map");
      return;
    }
    if (!engine_) {
      result->Error("DELETE_COMPOSITION_FAILED", "missing engine instance");
      return;
    }

    uint32_t composition_id = 0u;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "deleteComposition",
                            &composition_id, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    EngineProjectSnapshot snapshot = engine_project_snapshot_defaults_v1();
    std::vector<EngineCompositionSummary> compositions;
    EngineImportedMediaBatch imported_media =
        engine_imported_media_batch_defaults_v1();
    EngineMissingMediaBatch missing_media =
        engine_missing_media_batch_defaults_v1();
    try {
      RunEngineTaskSync([this, composition_id, &status, &snapshot,
                         &compositions, &imported_media, &missing_media]() {
        if (!engine_) {
          status = ENGINE_STATUS_INVALID_HANDLE;
          return;
        }
        status = engine_delete_composition(engine_, composition_id);
        if (status != ENGINE_STATUS_OK) {
          return;
        }
        status = ReadProjectSnapshotFromEngine(
            engine_, &snapshot, &compositions, &imported_media, &missing_media);
      });
    } catch (const std::exception &e) {
      engine_release_imported_media_batch(&imported_media);
      engine_release_missing_media_batch(&missing_media);
      result->Error("DELETE_COMPOSITION_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "DELETE_COMPOSITION_FAILED",
                              "engine_delete_composition", status);
      return;
    }
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("projectSnapshot"),
         flutter::EncodableValue(ProjectSnapshotMap(
             snapshot, compositions, imported_media, missing_media))},
    }));
    engine_release_imported_media_batch(&imported_media);
    engine_release_missing_media_batch(&missing_media);

  } else if (name == "probeMediaImportFile") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "probeMediaImportFile expects a map");
      return;
    }

    EngineMediaImportFileParams params{};
    std::string path_storage;
    std::string parse_error;
    if (!ParseMediaImportFileParams(*args, "probeMediaImportFile", &params,
                                    &path_storage, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    const AnimationAPP::MediaProbeResult probe =
        AnimationAPP::probe_media_file(path_storage);
    const int kind = probe.isValid() ? ProbeKindValue(probe.kind) : 0;
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("probe"),
         flutter::EncodableValue(MediaImportProbeMap(
             kind, DisplayNameFromPath(path_storage),
             probe.kind == AnimationAPP::MediaProbeKind::ImageSequence ? 1 : 0,
             static_cast<int>(probe.width), static_cast<int>(probe.height)))},
    }));

  } else if (name == "probeMediaImportFolder") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "probeMediaImportFolder expects a map");
      return;
    }

    EngineMediaImportFolderParams params{};
    std::string folder_path_storage;
    std::string parse_error;
    if (!ParseMediaImportFolderParams(*args, "probeMediaImportFolder", &params,
                                      &folder_path_storage, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    const std::vector<AnimationAPP::ImageSequenceSource> sequences =
        AnimationAPP::scan_folder_sequences(folder_path_storage);
    int width = 0;
    int height = 0;
    if (!sequences.empty()) {
      width = static_cast<int>(sequences.front().width);
      height = static_cast<int>(sequences.front().height);
    }
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("probe"),
         flutter::EncodableValue(MediaImportProbeMap(
             sequences.empty() ? 0 : 4,
             DisplayNameFromPath(folder_path_storage),
             static_cast<int>(sequences.size()), width, height))},
    }));

  } else if (name == "importMediaFile") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "importMediaFile expects a map");
      return;
    }
    if (!engine_) {
      result->Error("IMPORT_MEDIA_FILE_FAILED", "missing engine instance");
      return;
    }

    EngineMediaImportFileParams params{};
    std::string path_storage;
    std::string parse_error;
    if (!ParseMediaImportFileParams(*args, "importMediaFile", &params,
                                    &path_storage, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    EngineImportedMediaBatch batch = engine_imported_media_batch_defaults_v1();
    EngineProjectSnapshot snapshot = engine_project_snapshot_defaults_v1();
    std::vector<EngineCompositionSummary> compositions;
    EngineImportedMediaBatch imported_media =
        engine_imported_media_batch_defaults_v1();
    EngineMissingMediaBatch missing_media =
        engine_missing_media_batch_defaults_v1();
    try {
      RunEngineTaskSync([this, &params, &status, &batch, &snapshot,
                         &compositions, &imported_media, &missing_media]() {
        if (!engine_) {
          status = ENGINE_STATUS_INVALID_HANDLE;
          return;
        }
        status = engine_import_media_file(engine_, &params, &batch);
        if (status != ENGINE_STATUS_OK) {
          return;
        }
        status = ReadProjectSnapshotFromEngine(
            engine_, &snapshot, &compositions, &imported_media, &missing_media);
      });
    } catch (const std::exception &e) {
      engine_release_imported_media_batch(&batch);
      engine_release_imported_media_batch(&imported_media);
      engine_release_missing_media_batch(&missing_media);
      result->Error("IMPORT_MEDIA_FILE_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      engine_release_imported_media_batch(&batch);
      FinishEngineStatusError(result.get(), "IMPORT_MEDIA_FILE_FAILED",
                              "engine_import_media_file", status);
      return;
    }
    if (batch.item_count == 0u || !batch.items) {
      engine_release_imported_media_batch(&batch);
      engine_release_imported_media_batch(&imported_media);
      engine_release_missing_media_batch(&missing_media);
      result->Error("IMPORT_MEDIA_FILE_FAILED",
                    "engine_import_media_file returned unexpected batch");
      return;
    }
    const flutter::EncodableList imported_batch = ImportedMediaBatchList(batch);
    engine_release_imported_media_batch(&batch);
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("importedMedia"),
         flutter::EncodableValue(imported_batch)},
        {flutter::EncodableValue("projectSnapshot"),
         flutter::EncodableValue(ProjectSnapshotMap(
             snapshot, compositions, imported_media, missing_media))},
    }));
    engine_release_imported_media_batch(&imported_media);
    engine_release_missing_media_batch(&missing_media);

  } else if (name == "importMediaFolder") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "importMediaFolder expects a map");
      return;
    }
    if (!engine_) {
      result->Error("IMPORT_MEDIA_FOLDER_FAILED", "missing engine instance");
      return;
    }

    EngineMediaImportFolderParams params{};
    std::string folder_path_storage;
    std::string parse_error;
    if (!ParseMediaImportFolderParams(*args, "importMediaFolder", &params,
                                      &folder_path_storage, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    EngineImportedMediaBatch batch = engine_imported_media_batch_defaults_v1();
    EngineProjectSnapshot snapshot = engine_project_snapshot_defaults_v1();
    std::vector<EngineCompositionSummary> compositions;
    EngineImportedMediaBatch imported_media_batch =
        engine_imported_media_batch_defaults_v1();
    EngineMissingMediaBatch missing_media =
        engine_missing_media_batch_defaults_v1();
    try {
      RunEngineTaskSync([this, &params, &status, &batch, &snapshot,
                         &compositions, &imported_media_batch,
                         &missing_media]() {
        if (!engine_) {
          status = ENGINE_STATUS_INVALID_HANDLE;
          return;
        }
        status = engine_import_media_folder(engine_, &params, &batch);
        if (status != ENGINE_STATUS_OK) {
          return;
        }
        status = ReadProjectSnapshotFromEngine(
            engine_, &snapshot, &compositions, &imported_media_batch,
            &missing_media);
      });
    } catch (const std::exception &e) {
      engine_release_imported_media_batch(&batch);
      engine_release_imported_media_batch(&imported_media_batch);
      engine_release_missing_media_batch(&missing_media);
      result->Error("IMPORT_MEDIA_FOLDER_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      engine_release_imported_media_batch(&batch);
      FinishEngineStatusError(result.get(), "IMPORT_MEDIA_FOLDER_FAILED",
                              "engine_import_media_folder", status);
      return;
    }
    const flutter::EncodableList imported_media = ImportedMediaBatchList(batch);
    engine_release_imported_media_batch(&batch);
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("importedMedia"),
         flutter::EncodableValue(imported_media)},
        {flutter::EncodableValue("projectSnapshot"),
         flutter::EncodableValue(ProjectSnapshotMap(
             snapshot, compositions, imported_media_batch, missing_media))},
    }));
    engine_release_imported_media_batch(&imported_media_batch);
    engine_release_missing_media_batch(&missing_media);

  } else if (name == "importMediaFiles") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "importMediaFiles expects a map");
      return;
    }
    if (!engine_) {
      result->Error("IMPORT_MEDIA_FILES_FAILED", "missing engine instance");
      return;
    }

    EngineMediaImportFilesParams params{};
    std::vector<std::string> paths_storage;
    std::vector<const char *> path_pointers;
    std::string parse_error;
    if (!ParseMediaImportFilesParams(*args, "importMediaFiles", &params,
                                     &paths_storage, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }
    path_pointers.reserve(paths_storage.size());
    for (const std::string &path : paths_storage) {
      path_pointers.push_back(path.c_str());
    }
    params.paths = path_pointers.empty() ? nullptr : path_pointers.data();

    EngineStatus status = ENGINE_STATUS_OK;
    EngineImportedMediaBatch batch = engine_imported_media_batch_defaults_v1();
    EngineProjectSnapshot snapshot = engine_project_snapshot_defaults_v1();
    std::vector<EngineCompositionSummary> compositions;
    EngineImportedMediaBatch imported_media_batch =
        engine_imported_media_batch_defaults_v1();
    EngineMissingMediaBatch missing_media =
        engine_missing_media_batch_defaults_v1();
    try {
      RunEngineTaskSync([this, &params, &status, &batch, &snapshot,
                         &compositions, &imported_media_batch,
                         &missing_media]() {
        if (!engine_) {
          status = ENGINE_STATUS_INVALID_HANDLE;
          return;
        }
        status = engine_import_media_files(engine_, &params, &batch);
        if (status != ENGINE_STATUS_OK) {
          return;
        }
        status = ReadProjectSnapshotFromEngine(
            engine_, &snapshot, &compositions, &imported_media_batch,
            &missing_media);
      });
    } catch (const std::exception &e) {
      engine_release_imported_media_batch(&batch);
      engine_release_imported_media_batch(&imported_media_batch);
      engine_release_missing_media_batch(&missing_media);
      result->Error("IMPORT_MEDIA_FILES_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      engine_release_imported_media_batch(&batch);
      FinishEngineStatusError(result.get(), "IMPORT_MEDIA_FILES_FAILED",
                              "engine_import_media_files", status);
      return;
    }
    const flutter::EncodableList imported_media = ImportedMediaBatchList(batch);
    engine_release_imported_media_batch(&batch);
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("importedMedia"),
         flutter::EncodableValue(imported_media)},
        {flutter::EncodableValue("projectSnapshot"),
         flutter::EncodableValue(ProjectSnapshotMap(
             snapshot, compositions, imported_media_batch, missing_media))},
    }));
    engine_release_imported_media_batch(&imported_media_batch);
    engine_release_missing_media_batch(&missing_media);

  } else if (name == "removeImportedMedia") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "removeImportedMedia expects a map");
      return;
    }
    if (!engine_) {
      result->Error("REMOVE_IMPORTED_MEDIA_FAILED", "missing engine instance");
      return;
    }

    EngineImportedMediaRemoveParams params{};
    std::string primary_uri_storage;
    std::string sequence_pattern_storage;
    std::string parse_error;
    if (!ParseImportedMediaRemoveParams(
            *args, "removeImportedMedia", &params, &primary_uri_storage,
            &sequence_pattern_storage, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    EngineProjectSnapshot snapshot = engine_project_snapshot_defaults_v1();
    std::vector<EngineCompositionSummary> compositions;
    EngineImportedMediaBatch imported_media =
        engine_imported_media_batch_defaults_v1();
    EngineMissingMediaBatch missing_media =
        engine_missing_media_batch_defaults_v1();
    try {
      RunEngineTaskSync([this, &params, &status, &snapshot, &compositions,
                         &imported_media, &missing_media]() {
        if (!engine_) {
          status = ENGINE_STATUS_INVALID_HANDLE;
          return;
        }
        status = engine_remove_imported_media(engine_, &params);
        if (status != ENGINE_STATUS_OK) {
          return;
        }
        status = ReadProjectSnapshotFromEngine(
            engine_, &snapshot, &compositions, &imported_media, &missing_media);
      });
    } catch (const std::exception &e) {
      engine_release_imported_media_batch(&imported_media);
      engine_release_missing_media_batch(&missing_media);
      result->Error("REMOVE_IMPORTED_MEDIA_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      engine_release_imported_media_batch(&imported_media);
      engine_release_missing_media_batch(&missing_media);
      FinishEngineStatusError(result.get(), "REMOVE_IMPORTED_MEDIA_FAILED",
                              "engine_remove_imported_media", status);
      return;
    }
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("projectSnapshot"),
         flutter::EncodableValue(ProjectSnapshotMap(
             snapshot, compositions, imported_media, missing_media))},
    }));
    engine_release_imported_media_batch(&imported_media);
    engine_release_missing_media_batch(&missing_media);

  } else if (name == "importStillAsPaintLayer") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "importStillAsPaintLayer expects a map");
      return;
    }
    if (!engine_) {
      result->Error("IMPORT_STILL_AS_PAINT_LAYER_FAILED",
                    "missing engine instance");
      return;
    }

    EnginePaintLayerImportFileParams params{};
    std::string path_storage;
    std::string parse_error;
    if (!ParsePaintLayerImportFileParams(*args, "importStillAsPaintLayer",
                                         &params, &path_storage,
                                         &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    uint32_t layer_id = 0u;
    EngineProjectSnapshot snapshot = engine_project_snapshot_defaults_v1();
    std::vector<EngineCompositionSummary> compositions;
    EngineImportedMediaBatch imported_media =
        engine_imported_media_batch_defaults_v1();
    EngineMissingMediaBatch missing_media =
        engine_missing_media_batch_defaults_v1();
    try {
      RunEngineTaskSync([this, &params, &status, &layer_id, &snapshot,
                         &compositions, &imported_media, &missing_media]() {
        if (!engine_) {
          status = ENGINE_STATUS_INVALID_HANDLE;
          return;
        }
        status =
            engine_import_still_as_paint_layer(engine_, &params, &layer_id);
        if (status != ENGINE_STATUS_OK) {
          return;
        }
        status = ReadProjectSnapshotFromEngine(
            engine_, &snapshot, &compositions, &imported_media, &missing_media);
      });
    } catch (const std::exception &e) {
      engine_release_imported_media_batch(&imported_media);
      engine_release_missing_media_batch(&missing_media);
      result->Error("IMPORT_STILL_AS_PAINT_LAYER_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(),
                              "IMPORT_STILL_AS_PAINT_LAYER_FAILED",
                              "engine_import_still_as_paint_layer", status);
      return;
    }
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("layerId"),
         flutter::EncodableValue(static_cast<int64_t>(layer_id))},
        {flutter::EncodableValue("projectSnapshot"),
         flutter::EncodableValue(ProjectSnapshotMap(
             snapshot, compositions, imported_media, missing_media))},
    }));
    engine_release_imported_media_batch(&imported_media);
    engine_release_missing_media_batch(&missing_media);

  } else if (name == "importSequenceFolderAsPaintLayer") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS",
                    "importSequenceFolderAsPaintLayer expects a map");
      return;
    }
    if (!engine_) {
      result->Error("IMPORT_SEQUENCE_FOLDER_AS_PAINT_LAYER_FAILED",
                    "missing engine instance");
      return;
    }

    EnginePaintLayerImportFolderParams params{};
    std::string folder_path_storage;
    std::string parse_error;
    if (!ParsePaintLayerImportFolderParams(
            *args, "importSequenceFolderAsPaintLayer", &params,
            &folder_path_storage, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    uint32_t layer_id = 0u;
    EngineProjectSnapshot snapshot = engine_project_snapshot_defaults_v1();
    std::vector<EngineCompositionSummary> compositions;
    EngineImportedMediaBatch imported_media =
        engine_imported_media_batch_defaults_v1();
    EngineMissingMediaBatch missing_media =
        engine_missing_media_batch_defaults_v1();
    try {
      RunEngineTaskSync([this, &params, &status, &layer_id, &snapshot,
                         &compositions, &imported_media, &missing_media]() {
        if (!engine_) {
          status = ENGINE_STATUS_INVALID_HANDLE;
          return;
        }
        status = engine_import_sequence_folder_as_paint_layer(engine_, &params,
                                                              &layer_id);
        if (status != ENGINE_STATUS_OK) {
          return;
        }
        status = ReadProjectSnapshotFromEngine(
            engine_, &snapshot, &compositions, &imported_media, &missing_media);
      });
    } catch (const std::exception &e) {
      engine_release_imported_media_batch(&imported_media);
      engine_release_missing_media_batch(&missing_media);
      result->Error("IMPORT_SEQUENCE_FOLDER_AS_PAINT_LAYER_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(
          result.get(), "IMPORT_SEQUENCE_FOLDER_AS_PAINT_LAYER_FAILED",
          "engine_import_sequence_folder_as_paint_layer", status);
      return;
    }
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("layerId"),
         flutter::EncodableValue(static_cast<int64_t>(layer_id))},
        {flutter::EncodableValue("projectSnapshot"),
         flutter::EncodableValue(ProjectSnapshotMap(
             snapshot, compositions, imported_media, missing_media))},
    }));
    engine_release_imported_media_batch(&imported_media);
    engine_release_missing_media_batch(&missing_media);

  } else if (name == "createRasterLayer") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "createRasterLayer expects a map");
      return;
    }
    if (!engine_) {
      result->Error("CREATE_RASTER_LAYER_FAILED", "missing engine instance");
      return;
    }

    EngineLayerCreateParams params{};
    std::string parse_error;
    if (!ParseLayerCreateParams(*args, "createRasterLayer", &params,
                                &parse_error)) {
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
    } catch (const std::exception &e) {
      result->Error("CREATE_RASTER_LAYER_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "CREATE_RASTER_LAYER_FAILED",
                              "engine_create_raster_layer", status);
      return;
    }
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("layerId"),
         flutter::EncodableValue(static_cast<int64_t>(layer_id))},
    }));

  } else if (name == "createCompositionLayer") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "createCompositionLayer expects a map");
      return;
    }
    if (!engine_) {
      result->Error("CREATE_COMPOSITION_LAYER_FAILED",
                    "missing engine instance");
      return;
    }

    EngineLayerCreateParams params{};
    std::string parse_error;
    if (!ParseLayerCreateParams(*args, "createCompositionLayer", &params,
                                &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    uint32_t layer_id = 0u;
    try {
      RunEngineTaskSync([this, &params, &status, &layer_id]() {
        status = engine_ ? engine_create_composition_layer(engine_, &params,
                                                           &layer_id)
                         : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception &e) {
      result->Error("CREATE_COMPOSITION_LAYER_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "CREATE_COMPOSITION_LAYER_FAILED",
                              "engine_create_composition_layer", status);
      return;
    }
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("layerId"),
         flutter::EncodableValue(static_cast<int64_t>(layer_id))},
    }));

  } else if (name == "createAdjustmentLayer") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "createAdjustmentLayer expects a map");
      return;
    }
    if (!engine_) {
      result->Error("CREATE_ADJUSTMENT_LAYER_FAILED",
                    "missing engine instance");
      return;
    }

    EngineLayerCreateParams params{};
    std::string parse_error;
    if (!ParseLayerCreateParams(*args, "createAdjustmentLayer", &params,
                                &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    uint32_t layer_id = 0u;
    try {
      RunEngineTaskSync([this, &params, &status, &layer_id]() {
        status = engine_ ? engine_create_adjustment_layer(engine_, &params,
                                                          &layer_id)
                         : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception &e) {
      result->Error("CREATE_ADJUSTMENT_LAYER_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "CREATE_ADJUSTMENT_LAYER_FAILED",
                              "engine_create_adjustment_layer", status);
      return;
    }
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("layerId"),
         flutter::EncodableValue(static_cast<int64_t>(layer_id))},
    }));

  } else if (name == "createSolidLayer") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "createSolidLayer expects a map");
      return;
    }
    if (!engine_) {
      result->Error("CREATE_SOLID_LAYER_FAILED", "missing engine instance");
      return;
    }

    EngineSolidLayerCreateParams params{};
    std::string name_storage;
    std::string parse_error;
    if (!ParseSolidLayerCreateParams(*args, "createSolidLayer", &params,
                                    &name_storage, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    uint32_t layer_id = 0u;
    try {
      RunEngineTaskSync([this, &params, &status, &layer_id]() {
        status = engine_ ? engine_create_solid_layer(engine_, &params, &layer_id)
                         : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception &e) {
      result->Error("CREATE_SOLID_LAYER_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "CREATE_SOLID_LAYER_FAILED",
                              "engine_create_solid_layer", status);
      return;
    }
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("layerId"),
         flutter::EncodableValue(static_cast<int64_t>(layer_id))},
    }));

  } else if (name == "createMediaLayer") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "createMediaLayer expects a map");
      return;
    }
    if (!engine_) {
      result->Error("CREATE_MEDIA_LAYER_FAILED", "missing engine instance");
      return;
    }

    EngineMediaLayerCreateParams params{};
    std::vector<std::string> sequence_entries;
    std::vector<const char *> sequence_entry_ptrs;
    std::string layer_name;
    std::string primary_uri;
    std::string sequence_pattern;
    std::string parse_error;
    if (!ParseMediaLayerCreateParams(*args, "createMediaLayer", &params,
                                     &sequence_entries, &sequence_entry_ptrs,
                                     &layer_name, &primary_uri,
                                     &sequence_pattern, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    uint32_t layer_id = 0u;
    try {
      RunEngineTaskSync([this, &params, &status, &layer_id]() {
        status = engine_
                     ? engine_create_media_layer(engine_, &params, &layer_id)
                     : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception &e) {
      result->Error("CREATE_MEDIA_LAYER_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "CREATE_MEDIA_LAYER_FAILED",
                              "engine_create_media_layer", status);
      return;
    }
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("layerId"),
         flutter::EncodableValue(static_cast<int64_t>(layer_id))},
    }));

  } else if (name == "createAudioLayer") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "createAudioLayer expects a map");
      return;
    }
    if (!engine_) {
      result->Error("CREATE_AUDIO_LAYER_FAILED", "missing engine instance");
      return;
    }

    EngineAudioLayerCreateParams params{};
    std::string layer_name;
    std::string parse_error;
    if (!ParseAudioLayerCreateParams(*args, "createAudioLayer", &params,
                                     &layer_name, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    uint32_t layer_id = 0u;
    try {
      RunEngineTaskSync([this, &params, &status, &layer_id]() {
        status = engine_
                     ? engine_create_audio_layer(engine_, &params, &layer_id)
                     : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception &e) {
      result->Error("CREATE_AUDIO_LAYER_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "CREATE_AUDIO_LAYER_FAILED",
                              "engine_create_audio_layer", status);
      return;
    }
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("layerId"),
         flutter::EncodableValue(static_cast<int64_t>(layer_id))},
    }));

  } else if (name == "setAudioLayerProperties") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "setAudioLayerProperties expects a map");
      return;
    }
    if (!engine_) {
      result->Error("SET_AUDIO_LAYER_PROPERTIES_FAILED",
                    "missing engine instance");
      return;
    }

    EngineAudioLayerProperties properties =
        engine_audio_layer_properties_defaults_v1();
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "setAudioLayerProperties",
                            &properties.composition_id, &parse_error) ||
        !ReadRequiredUint32(*args, "layerId", "setAudioLayerProperties",
                            &properties.layer_id, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }
    const auto gain_it = args->find(flutter::EncodableValue("gain"));
    const auto pan_it = args->find(flutter::EncodableValue("pan"));
    double gain = 0.0;
    double pan = 0.0;
    if (gain_it == args->end() || pan_it == args->end() ||
        !ReadNumber(gain_it->second, &gain) || !std::isfinite(gain) ||
        !ReadNumber(pan_it->second, &pan) || !std::isfinite(pan)) {
      result->Error("BAD_ARGS",
                    "setAudioLayerProperties gain/pan must be finite numbers");
      return;
    }
    properties.gain = static_cast<float>(gain);
    properties.pan = static_cast<float>(pan);
    bool muted = false;
    bool solo = false;
    if (!ReadRequiredBool(*args, "muted", "setAudioLayerProperties", &muted,
                          &parse_error) ||
        !ReadRequiredBool(*args, "solo", "setAudioLayerProperties", &solo,
                          &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }
    properties.muted = muted ? 1u : 0u;
    properties.solo = solo ? 1u : 0u;

    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, &status, &properties]() {
        status = engine_
                     ? engine_set_audio_layer_properties(engine_, &properties)
                     : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception &e) {
      result->Error("SET_AUDIO_LAYER_PROPERTIES_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "SET_AUDIO_LAYER_PROPERTIES_FAILED",
                              "engine_set_audio_layer_properties", status);
      return;
    }
    result->Success(
        flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK)));

  } else if (name == "getTransform") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "getTransform expects a map");
      return;
    }
    if (!engine_) {
      result->Error("GET_TRANSFORM_FAILED", "missing engine instance");
      return;
    }

    uint32_t composition_id = 0u;
    uint32_t layer_id = 0u;
    uint32_t target_kind = static_cast<uint32_t>(ENGINE_TRANSFORM_TARGET_LAYER);
    int64_t source_instance_id = 0;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "getTransform",
                            &composition_id, &parse_error) ||
        !ReadRequiredUint32(*args, "layerId", "getTransform", &layer_id,
                            &parse_error) ||
        !ReadRequiredUint32AllowZero(*args, "targetKind", "getTransform",
                                     &target_kind, &parse_error) ||
        !ReadRequiredInt64AllowZero(*args, "sourceInstanceId", "getTransform",
                                    &source_instance_id, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    EngineTransformOverride transform = engine_transform_override_defaults_v1();
    try {
      RunEngineTaskSync([this, &status, &transform, composition_id, layer_id,
                         target_kind, source_instance_id]() {
        status =
            engine_ ? engine_get_transform_override(
                          engine_, composition_id, layer_id, target_kind,
                          static_cast<uint64_t>(source_instance_id), &transform)
                    : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception &e) {
      result->Error("GET_TRANSFORM_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "GET_TRANSFORM_FAILED",
                              "engine_get_transform_override", status);
      return;
    }
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("transform"),
         flutter::EncodableValue(TransformOverrideMap(transform))},
    }));

  } else if (name == "setTransform") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "setTransform expects a map");
      return;
    }
    if (!engine_) {
      result->Error("SET_TRANSFORM_FAILED", "missing engine instance");
      return;
    }

    EngineTransformOverride transform = engine_transform_override_defaults_v1();
    std::string parse_error;
    if (!ParseTransformOverride(*args, "setTransform", &transform,
                                &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, &status, &transform]() {
        status = engine_ ? engine_set_transform_override(engine_, &transform)
                         : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception &e) {
      result->Error("SET_TRANSFORM_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "SET_TRANSFORM_FAILED",
                              "engine_set_transform_override", status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "resetTransform") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "resetTransform expects a map");
      return;
    }
    if (!engine_) {
      result->Error("RESET_TRANSFORM_FAILED", "missing engine instance");
      return;
    }

    uint32_t composition_id = 0u;
    uint32_t layer_id = 0u;
    uint32_t target_kind = static_cast<uint32_t>(ENGINE_TRANSFORM_TARGET_LAYER);
    int64_t source_instance_id = 0;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "resetTransform",
                            &composition_id, &parse_error) ||
        !ReadRequiredUint32(*args, "layerId", "resetTransform", &layer_id,
                            &parse_error) ||
        !ReadRequiredUint32AllowZero(*args, "targetKind", "resetTransform",
                                     &target_kind, &parse_error) ||
        !ReadRequiredInt64AllowZero(*args, "sourceInstanceId", "resetTransform",
                                    &source_instance_id, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, &status, composition_id, layer_id, target_kind,
                         source_instance_id]() {
        status = engine_ ? engine_reset_transform_override(
                               engine_, composition_id, layer_id, target_kind,
                               static_cast<uint64_t>(source_instance_id))
                         : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception &e) {
      result->Error("RESET_TRANSFORM_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "RESET_TRANSFORM_FAILED",
                              "engine_reset_transform_override", status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "pickViewportTransformTarget") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "pickViewportTransformTarget expects a map");
      return;
    }
    if (!engine_) {
      result->Error("PICK_VIEWPORT_TRANSFORM_FAILED",
                    "missing engine instance");
      return;
    }
    std::string parse_error;
    const auto read_finite_float = [&](const char *key,
                                       float *out_value) -> bool {
      const auto it = args->find(flutter::EncodableValue(key));
      if (it == args->end()) {
        parse_error =
            std::string("pickViewportTransformTarget missing field: ") + key;
        return false;
      }
      double value = 0.0;
      if (!ReadNumber(it->second, &value) || !std::isfinite(value) ||
          value < static_cast<double>((std::numeric_limits<float>::lowest)()) ||
          value > static_cast<double>((std::numeric_limits<float>::max)())) {
        parse_error =
            std::string(
                "pickViewportTransformTarget field must be finite number: ") +
            key;
        return false;
      }
      *out_value = static_cast<float>(value);
      return true;
    };
    float x = 0.0f;
    float y = 0.0f;
    if (!read_finite_float("x", &x) || !read_finite_float("y", &y)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    EngineViewportTransformPickResult pick =
        engine_viewport_transform_pick_result_defaults_v1();
    try {
      RunEngineTaskSync([this, &status, &pick, x, y]() {
        status = engine_ ? engine_pick_viewport_transform_target(
                               engine_,
                               x,
                               y,
                               &pick)
                         : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception &e) {
      result->Error("PICK_VIEWPORT_TRANSFORM_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "PICK_VIEWPORT_TRANSFORM_FAILED",
                              "engine_pick_viewport_transform_target", status);
      return;
    }
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("pick"),
         pick.hit != 0u
             ? flutter::EncodableValue(ViewportTransformPickResultMap(pick))
             : flutter::EncodableValue()},
    }));

  } else if (name == "precomposeLayers") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "precomposeLayers expects a map");
      return;
    }
    if (!engine_) {
      result->Error("PRECOMPOSE_LAYERS_FAILED", "missing engine instance");
      return;
    }

    uint32_t composition_id = 0u;
    std::vector<uint32_t> layer_ids;
    uint32_t label_slot = 0u;
    std::string composition_name;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "precomposeLayers",
                            &composition_id, &parse_error) ||
        !ReadRequiredUint32List(*args, "layerIds", "precomposeLayers",
                                &layer_ids, &parse_error) ||
        !ReadRequiredNonEmptyString(*args, "name", "precomposeLayers",
                                    &composition_name, &parse_error) ||
        !ReadRequiredUint32AllowZero(*args, "labelSlot", "precomposeLayers",
                                     &label_slot, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    uint32_t new_composition_id = 0u;
    uint32_t new_layer_id = 0u;
    EngineProjectSnapshot snapshot = engine_project_snapshot_defaults_v1();
    std::vector<EngineCompositionSummary> compositions;
    EngineImportedMediaBatch imported_media =
        engine_imported_media_batch_defaults_v1();
    EngineMissingMediaBatch missing_media =
        engine_missing_media_batch_defaults_v1();
    try {
      RunEngineTaskSync([this, composition_id, &layer_ids, &composition_name,
                         label_slot, &status, &new_composition_id,
                         &new_layer_id, &snapshot, &compositions,
                         &imported_media, &missing_media]() {
        if (!engine_) {
          status = ENGINE_STATUS_INVALID_HANDLE;
          return;
        }
        status = engine_precompose_layers(
            engine_, composition_id, layer_ids.data(),
            static_cast<uint32_t>(layer_ids.size()), composition_name.c_str(),
            label_slot, &new_composition_id, &new_layer_id);
        if (status != ENGINE_STATUS_OK) {
          return;
        }
        status = ReadProjectSnapshotFromEngine(
            engine_, &snapshot, &compositions, &imported_media, &missing_media);
      });
    } catch (const std::exception &e) {
      engine_release_imported_media_batch(&imported_media);
      engine_release_missing_media_batch(&missing_media);
      result->Error("PRECOMPOSE_LAYERS_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "PRECOMPOSE_LAYERS_FAILED",
                              "engine_precompose_layers", status);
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
         flutter::EncodableValue(ProjectSnapshotMap(
             snapshot, compositions, imported_media, missing_media))},
    }));
    engine_release_imported_media_batch(&imported_media);
    engine_release_missing_media_batch(&missing_media);

  } else if (name == "setActiveComposition") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "setActiveComposition expects a map");
      return;
    }
    if (!engine_) {
      result->Error("SET_ACTIVE_COMPOSITION_FAILED", "missing engine instance");
      return;
    }

    uint32_t composition_id = 0u;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "setActiveComposition",
                            &composition_id, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    EngineProjectSnapshot snapshot = engine_project_snapshot_defaults_v1();
    std::vector<EngineCompositionSummary> compositions;
    EngineImportedMediaBatch imported_media =
        engine_imported_media_batch_defaults_v1();
    EngineMissingMediaBatch missing_media =
        engine_missing_media_batch_defaults_v1();
    try {
      RunEngineTaskSync([this, composition_id, &status, &snapshot,
                         &compositions, &imported_media, &missing_media]() {
        if (!engine_) {
          status = ENGINE_STATUS_INVALID_HANDLE;
          return;
        }
        status = engine_set_active_composition(engine_, composition_id);
        if (status != ENGINE_STATUS_OK) {
          return;
        }
        status = ReadProjectSnapshotFromEngine(
            engine_, &snapshot, &compositions, &imported_media, &missing_media);
      });
    } catch (const std::exception &e) {
      engine_release_imported_media_batch(&imported_media);
      engine_release_missing_media_batch(&missing_media);
      result->Error("SET_ACTIVE_COMPOSITION_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "SET_ACTIVE_COMPOSITION_FAILED",
                              "engine_set_active_composition", status);
      return;
    }
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("projectSnapshot"),
         flutter::EncodableValue(ProjectSnapshotMap(
             snapshot, compositions, imported_media, missing_media))},
    }));
    engine_release_imported_media_batch(&imported_media);
    engine_release_missing_media_batch(&missing_media);

  } else if (name == "setActiveLayer") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "setActiveLayer expects a map");
      return;
    }
    if (!engine_) {
      result->Error("SET_ACTIVE_LAYER_FAILED", "missing engine instance");
      return;
    }

    uint32_t composition_id = 0u;
    uint32_t layer_id = 0u;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "setActiveLayer",
                            &composition_id, &parse_error) ||
        !ReadRequiredUint32AllowZero(*args, "layerId", "setActiveLayer",
                                     &layer_id, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, composition_id, layer_id, &status]() {
        status =
            engine_ ? engine_set_active_layer(engine_, composition_id, layer_id)
                    : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception &e) {
      result->Error("SET_ACTIVE_LAYER_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "SET_ACTIVE_LAYER_FAILED",
                              "engine_set_active_layer", status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "setActiveFrame") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "setActiveFrame expects a map");
      return;
    }
    if (!engine_) {
      result->Error("SET_ACTIVE_FRAME_FAILED", "missing engine instance");
      return;
    }

    uint32_t composition_id = 0u;
    int64_t frame_index = 0;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "setActiveFrame",
                            &composition_id, &parse_error) ||
        !ReadRequiredInt64AllowZero(*args, "frameIndex", "setActiveFrame",
                                    &frame_index, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, composition_id, frame_index, &status]() {
        status = engine_ ? engine_set_active_frame(engine_, composition_id,
                                                   frame_index)
                         : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception &e) {
      result->Error("SET_ACTIVE_FRAME_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "SET_ACTIVE_FRAME_FAILED",
                              "engine_set_active_frame", status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "requestPreviewFrame") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "requestPreviewFrame expects a map");
      return;
    }
    if (!engine_) {
      result->Error("REQUEST_PREVIEW_FRAME_FAILED", "missing engine instance");
      return;
    }

    uint32_t composition_id = 0u;
    int64_t frame_index = 0;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "requestPreviewFrame",
                            &composition_id, &parse_error) ||
        !ReadRequiredInt64AllowZero(*args, "frameIndex", "requestPreviewFrame",
                                    &frame_index, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }
    const auto generation_it =
        args->find(flutter::EncodableValue("generation"));
    double generation_number = 0.0;
    if (generation_it == args->end() ||
        !ReadNumber(generation_it->second, &generation_number) ||
        generation_number < 0.0 ||
        generation_number >
            static_cast<double>((std::numeric_limits<uint64_t>::max)()) ||
        std::floor(generation_number) != generation_number) {
      result->Error(
          "BAD_ARGS",
          "requestPreviewFrame field must be unsigned integer: generation");
      return;
    }

    EnqueuePreviewFrameRequest(composition_id, frame_index,
                               static_cast<uint64_t>(generation_number));
    result->Success(StatusOkValue());

  } else if (name == "setPreviewFrameDropPolicy") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "setPreviewFrameDropPolicy expects a map");
      return;
    }
    bool allow_frame_drop = true;
    std::string parse_error;
    if (!ReadRequiredBool(*args, "allowFrameDrop", "setPreviewFrameDropPolicy",
                          &allow_frame_drop, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }
    preview_frame_drop_allowed_.store(allow_frame_drop,
                                      std::memory_order_relaxed);
    task_cv_.notify_one();
    result->Success(StatusOkValue());

  } else if (name == "setPreviewPlaybackActive") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "setPreviewPlaybackActive expects a map");
      return;
    }
    if (!engine_) {
      result->Error("SET_PREVIEW_PLAYBACK_FAILED", "missing engine instance");
      return;
    }

    uint32_t composition_id = 0u;
    bool playing = false;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "setPreviewPlaybackActive",
                            &composition_id, &parse_error) ||
        !ReadRequiredBool(*args, "playing", "setPreviewPlaybackActive",
                          &playing, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    preview_playback_composition_id_.store(composition_id,
                                           std::memory_order_relaxed);
    preview_playback_active_.store(playing, std::memory_order_relaxed);
    if (!playing) {
      std::lock_guard<std::mutex> lock(preview_mutex_);
      uint64_t dropped = 0u;
      if (latest_preview_frame_.has_value()) {
        ++dropped;
        latest_preview_frame_.reset();
      }
      if (dropped > 0u) {
        preview_frame_dropped_window_.fetch_add(dropped,
                                                std::memory_order_relaxed);
      }
      preview_frame_queue_depth_.store(0u, std::memory_order_relaxed);
      PostEngineTaskNoWait([this]() {
        if (engine_) {
          (void)engine_stop_audio(engine_);
        }
      });
    }
    if (playing) {
      const uint32_t captured_composition_id = composition_id;
      PostEngineTaskNoWait([this, captured_composition_id]() {
        if (!engine_) {
          return;
        }
        const EngineStatus status =
            engine_set_active_composition(engine_, captured_composition_id);
        if (status != ENGINE_STATUS_OK) {
          HostEngineLog(1,
                        "[engine.setPreviewPlaybackActive] active composition "
                        "status=%d\n",
                        static_cast<int>(status));
        }
        int audio_started = 0;
        const EngineStatus audio_status =
            engine_start_preview_audio_if_audible(engine_, &audio_started);
        if (audio_status != ENGINE_STATUS_OK) {
          preview_playback_active_.store(false, std::memory_order_relaxed);
          HostEngineLog(1,
                        "[engine.setPreviewPlaybackActive] audio preview start "
                        "status=%d\n",
                        static_cast<int>(audio_status));
          HostTextureRecord::PresentationMetadata metadata{};
          metadata.composition_id = captured_composition_id;
          metadata.frame_index = 0;
          metadata.reason = "audio-preview-failed";
          EmitPresentationEvent(metadata);
          task_cv_.notify_one();
        }
      });
    }
    task_cv_.notify_one();

    result->Success(StatusOkValue());

  } else if (name == "initializeAudioPlayback") {
    if (!engine_) {
      result->Error("INITIALIZE_AUDIO_PLAYBACK_FAILED",
                    "missing engine instance");
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, &status]() {
        status = engine_ ? engine_initialize_audio_playback(engine_)
                         : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception &e) {
      result->Error("INITIALIZE_AUDIO_PLAYBACK_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "INITIALIZE_AUDIO_PLAYBACK_FAILED",
                              "engine_initialize_audio_playback", status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "shutdownAudioPlayback") {
    if (!engine_) {
      result->Error("SHUTDOWN_AUDIO_PLAYBACK_FAILED",
                    "missing engine instance");
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, &status]() {
        status = engine_ ? engine_shutdown_audio_playback(engine_)
                         : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception &e) {
      result->Error("SHUTDOWN_AUDIO_PLAYBACK_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "SHUTDOWN_AUDIO_PLAYBACK_FAILED",
                              "engine_shutdown_audio_playback", status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "playAudioFrom") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "playAudioFrom expects a map");
      return;
    }
    if (!engine_) {
      result->Error("PLAY_AUDIO_FROM_FAILED", "missing engine instance");
      return;
    }

    const auto it = args->find(flutter::EncodableValue("timelineSeconds"));
    double timeline_seconds = 0.0;
    if (it == args->end() || !ReadNumber(it->second, &timeline_seconds) ||
        !std::isfinite(timeline_seconds) || timeline_seconds < 0.0) {
      result->Error("BAD_ARGS", "playAudioFrom field must be finite "
                                "non-negative number: timelineSeconds");
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, timeline_seconds, &status]() {
        status = engine_ ? engine_play_audio_from(engine_, timeline_seconds)
                         : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception &e) {
      result->Error("PLAY_AUDIO_FROM_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "PLAY_AUDIO_FROM_FAILED",
                              "engine_play_audio_from", status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "pauseAudio") {
    if (!engine_) {
      result->Error("PAUSE_AUDIO_FAILED", "missing engine instance");
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, &status]() {
        status = engine_ ? engine_pause_audio(engine_)
                         : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception &e) {
      result->Error("PAUSE_AUDIO_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "PAUSE_AUDIO_FAILED",
                              "engine_pause_audio", status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "stopAudio") {
    if (!engine_) {
      result->Error("STOP_AUDIO_FAILED", "missing engine instance");
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, &status]() {
        status =
            engine_ ? engine_stop_audio(engine_) : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception &e) {
      result->Error("STOP_AUDIO_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "STOP_AUDIO_FAILED",
                              "engine_stop_audio", status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "seekAudio") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "seekAudio expects a map");
      return;
    }
    if (!engine_) {
      result->Error("SEEK_AUDIO_FAILED", "missing engine instance");
      return;
    }

    const auto it = args->find(flutter::EncodableValue("timelineSeconds"));
    double timeline_seconds = 0.0;
    if (it == args->end() || !ReadNumber(it->second, &timeline_seconds) ||
        !std::isfinite(timeline_seconds) || timeline_seconds < 0.0) {
      result->Error("BAD_ARGS", "seekAudio field must be finite non-negative "
                                "number: timelineSeconds");
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, timeline_seconds, &status]() {
        status = engine_ ? engine_seek_audio(engine_, timeline_seconds)
                         : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception &e) {
      result->Error("SEEK_AUDIO_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "SEEK_AUDIO_FAILED",
                              "engine_seek_audio", status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "getAudioPlaybackStatus") {
    if (!engine_) {
      result->Error("GET_AUDIO_PLAYBACK_STATUS_FAILED",
                    "missing engine instance");
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    EngineAudioPlaybackStatus playback_status =
        engine_audio_playback_status_defaults_v1();
    try {
      RunEngineTaskSync([this, &status, &playback_status]() {
        status = engine_ ? engine_query_audio_playback_status(engine_,
                                                              &playback_status)
                         : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception &e) {
      result->Error("GET_AUDIO_PLAYBACK_STATUS_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "GET_AUDIO_PLAYBACK_STATUS_FAILED",
                              "engine_query_audio_playback_status", status);
      return;
    }
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("deviceReady"),
         flutter::EncodableValue(playback_status.device_ready != 0u)},
        {flutter::EncodableValue("state"),
         flutter::EncodableValue(static_cast<int64_t>(playback_status.state))},
        {flutter::EncodableValue("timelineSampleCursor"),
         flutter::EncodableValue(
             static_cast<int64_t>(playback_status.timeline_sample_cursor))},
        {flutter::EncodableValue("timelineSeconds"),
         flutter::EncodableValue(playback_status.timeline_seconds)},
        {flutter::EncodableValue("underrunCount"),
         flutter::EncodableValue(
             static_cast<int64_t>(playback_status.underrun_count))},
    }));

  } else if (name == "getCompositionLayers") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "getCompositionLayers expects a map");
      return;
    }
    if (!engine_) {
      result->Error("COMPOSITION_LAYERS_FAILED", "missing engine instance");
      return;
    }

    uint32_t composition_id = 0u;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "getCompositionLayers",
                            &composition_id, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    EngineCompositionLayerList list =
        engine_composition_layer_list_defaults_v1();
    std::vector<EngineLayerSummary> layers;
    try {
      RunEngineTaskSync([this, composition_id, &status, &list, &layers]() {
        status = ReadCompositionLayersFromEngine(engine_, composition_id, &list,
                                                 &layers);
      });
    } catch (const std::exception &e) {
      result->Error("COMPOSITION_LAYERS_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "COMPOSITION_LAYERS_FAILED",
                              "engine_get_composition_layers", status);
      return;
    }
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("compositionLayerList"),
         flutter::EncodableValue(
             CompositionLayerListMap(engine_, list, layers))},
    }));

  } else if (name == "getCompositionTimeline") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "getCompositionTimeline expects a map");
      return;
    }
    if (!engine_) {
      result->Error("COMPOSITION_TIMELINE_FAILED",
                    "missing engine instance");
      return;
    }

    uint32_t composition_id = 0u;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "getCompositionTimeline",
                            &composition_id, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    EngineCompositionTimeline timeline =
        engine_composition_timeline_defaults_v1();
    std::vector<EngineRasterLayerTimeline> layers;
    std::vector<EngineExposureSpanSummary> exposures;
    std::vector<EngineAnimatedPropertyGroup> animated_groups;
    std::vector<EngineAnimatedPropertyChannel> animated_channels;
    std::vector<EngineAnimationKeyframeSummary> keyframes;
    try {
      RunEngineTaskSync([this, composition_id, &status, &timeline, &layers,
                         &exposures, &animated_groups, &animated_channels,
                         &keyframes]() {
        status = ReadCompositionTimelineFromEngine(
            engine_, composition_id, &timeline, &layers, &exposures,
            &animated_groups, &animated_channels, &keyframes);
      });
    } catch (const std::exception &e) {
      result->Error("COMPOSITION_TIMELINE_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "COMPOSITION_TIMELINE_FAILED",
                              "engine_get_composition_timeline", status);
      return;
    }
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("compositionTimeline"),
         flutter::EncodableValue(CompositionTimelineMap(
             timeline, layers, exposures, animated_groups, animated_channels,
             keyframes))},
    }));

  } else if (name == "getEffectPackageList") {
    if (!engine_) {
      result->Error("GET_EFFECT_PACKAGE_LIST_FAILED",
                    "missing engine instance");
      return;
    }
    std::string packages_json;
    try {
      RunEngineTaskSync([this, &packages_json]() {
        packages_json = ReadEffectPackageListJson(engine_);
      });
    } catch (const std::exception &e) {
      result->Error("GET_EFFECT_PACKAGE_LIST_FAILED", e.what());
      return;
    }
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("packagesJson"),
         flutter::EncodableValue(packages_json)},
    }));

  } else if (name == "getEffectDiagnostics") {
    if (!engine_) {
      result->Error("GET_EFFECT_DIAGNOSTICS_FAILED",
                    "missing engine instance");
      return;
    }
    std::string diagnostics_json;
    try {
      RunEngineTaskSync([this, &diagnostics_json]() {
        diagnostics_json = ReadEffectDiagnosticsJson(engine_);
      });
    } catch (const std::exception &e) {
      result->Error("GET_EFFECT_DIAGNOSTICS_FAILED", e.what());
      return;
    }
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("diagnosticsJson"),
         flutter::EncodableValue(diagnostics_json)},
    }));

  } else if (name == "addLayerEffect") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "addLayerEffect expects a map");
      return;
    }
    if (!engine_) {
      result->Error("ADD_LAYER_EFFECT_FAILED", "missing engine instance");
      return;
    }
    uint32_t composition_id = 0u;
    uint32_t layer_id = 0u;
    bool enabled = true;
    std::string package_id;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "addLayerEffect",
                            &composition_id, &parse_error) ||
        !ReadRequiredUint32(*args, "layerId", "addLayerEffect", &layer_id,
                            &parse_error) ||
        !ReadRequiredNonEmptyString(*args, "packageId", "addLayerEffect",
                                    &package_id, &parse_error) ||
        !ReadRequiredBool(*args, "enabled", "addLayerEffect", &enabled,
                          &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }
    const std::string version = GetArg<std::string>(*args, "version", "");
    const std::string parameters_json =
        GetArg<std::string>(*args, "parametersJson", "{}");

    EngineAddLayerEffectParams params =
        engine_add_layer_effect_params_defaults_v1();
    params.composition_id = composition_id;
    params.layer_id = layer_id;
    params.package_id = package_id.c_str();
    params.version_override = version.empty() ? nullptr : version.c_str();
    params.parameters_json = parameters_json.c_str();
    params.enabled = enabled ? 1u : 0u;
    EngineStatus status = ENGINE_STATUS_OK;
    uint64_t effect_instance_id = 0u;
    try {
      RunEngineTaskSync([this, &params, &status, &effect_instance_id]() {
        status = engine_ ? engine_add_layer_effect(engine_, &params,
                                                   &effect_instance_id)
                         : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception &e) {
      result->Error("ADD_LAYER_EFFECT_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "ADD_LAYER_EFFECT_FAILED",
                              "engine_add_layer_effect", status);
      return;
    }
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("effectInstanceId"),
         flutter::EncodableValue(static_cast<int64_t>(effect_instance_id))},
    }));

  } else if (name == "updateLayerEffect") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "updateLayerEffect expects a map");
      return;
    }
    if (!engine_) {
      result->Error("UPDATE_LAYER_EFFECT_FAILED", "missing engine instance");
      return;
    }
    uint32_t composition_id = 0u;
    uint32_t layer_id = 0u;
    uint64_t effect_instance_id = 0u;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "updateLayerEffect",
                            &composition_id, &parse_error) ||
        !ReadRequiredUint32(*args, "layerId", "updateLayerEffect", &layer_id,
                            &parse_error) ||
        !ReadRequiredUint64AllowZero(*args, "effectInstanceId",
                                     "updateLayerEffect", &effect_instance_id,
                                     &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }
    const std::string parameters_json =
        GetArg<std::string>(*args, "parametersJson", "{}");
    EngineUpdateLayerEffectParams params =
        engine_update_layer_effect_params_defaults_v1();
    params.composition_id = composition_id;
    params.layer_id = layer_id;
    params.effect_instance_id = effect_instance_id;
    params.parameters_json = parameters_json.c_str();
    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, &params, &status]() {
        status = engine_ ? engine_update_layer_effect(engine_, &params)
                         : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception &e) {
      result->Error("UPDATE_LAYER_EFFECT_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "UPDATE_LAYER_EFFECT_FAILED",
                              "engine_update_layer_effect", status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "removeLayerEffect") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "removeLayerEffect expects a map");
      return;
    }
    uint32_t composition_id = 0u;
    uint32_t layer_id = 0u;
    uint64_t effect_instance_id = 0u;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "removeLayerEffect",
                            &composition_id, &parse_error) ||
        !ReadRequiredUint32(*args, "layerId", "removeLayerEffect", &layer_id,
                            &parse_error) ||
        !ReadRequiredUint64AllowZero(*args, "effectInstanceId",
                                     "removeLayerEffect", &effect_instance_id,
                                     &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }
    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, &status, composition_id, layer_id,
                         effect_instance_id]() {
        status = engine_ ? engine_remove_layer_effect(
                               engine_, composition_id, layer_id,
                               effect_instance_id)
                         : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception &e) {
      result->Error("REMOVE_LAYER_EFFECT_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "REMOVE_LAYER_EFFECT_FAILED",
                              "engine_remove_layer_effect", status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "reorderLayerEffect") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "reorderLayerEffect expects a map");
      return;
    }
    uint32_t composition_id = 0u;
    uint32_t layer_id = 0u;
    uint64_t effect_instance_id = 0u;
    uint32_t to_effect_index = 0u;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "reorderLayerEffect",
                            &composition_id, &parse_error) ||
        !ReadRequiredUint32(*args, "layerId", "reorderLayerEffect", &layer_id,
                            &parse_error) ||
        !ReadRequiredUint64AllowZero(*args, "effectInstanceId",
                                     "reorderLayerEffect", &effect_instance_id,
                                     &parse_error) ||
        !ReadRequiredUint32AllowZero(*args, "toEffectIndex",
                                     "reorderLayerEffect", &to_effect_index,
                                     &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }
    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, &status, composition_id, layer_id, effect_instance_id,
                         to_effect_index]() {
        status = engine_ ? engine_reorder_layer_effect(
                               engine_, composition_id, layer_id, effect_instance_id,
                                to_effect_index)
                         : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception &e) {
      result->Error("REORDER_LAYER_EFFECT_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "REORDER_LAYER_EFFECT_FAILED",
                              "engine_reorder_layer_effect", status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "setLayerEffectEnabled") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "setLayerEffectEnabled expects a map");
      return;
    }
    uint32_t composition_id = 0u;
    uint32_t layer_id = 0u;
    uint64_t effect_instance_id = 0u;
    bool enabled = true;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "setLayerEffectEnabled",
                            &composition_id, &parse_error) ||
        !ReadRequiredUint32(*args, "layerId", "setLayerEffectEnabled",
                            &layer_id, &parse_error) ||
        !ReadRequiredUint64AllowZero(*args, "effectInstanceId",
                                     "setLayerEffectEnabled",
                                     &effect_instance_id,
                                     &parse_error) ||
        !ReadRequiredBool(*args, "enabled", "setLayerEffectEnabled", &enabled,
                          &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }
    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, &status, composition_id, layer_id, effect_instance_id,
                         enabled]() {
        status = engine_ ? engine_set_layer_effect_enabled(
                               engine_, composition_id, layer_id,
                               effect_instance_id,
                                enabled ? 1u : 0u)
                         : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception &e) {
      result->Error("SET_LAYER_EFFECT_ENABLED_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "SET_LAYER_EFFECT_ENABLED_FAILED",
                              "engine_set_layer_effect_enabled", status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "getLayerEffectStack") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "getLayerEffectStack expects a map");
      return;
    }
    uint32_t composition_id = 0u;
    uint32_t layer_id = 0u;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "getLayerEffectStack",
                            &composition_id, &parse_error) ||
        !ReadRequiredUint32(*args, "layerId", "getLayerEffectStack",
                            &layer_id, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }
    std::string stack_json;
    try {
      RunEngineTaskSync([this, &stack_json, composition_id, layer_id]() {
        stack_json = ReadLayerEffectStackJson(engine_, composition_id, layer_id);
      });
    } catch (const std::exception &e) {
      result->Error("GET_LAYER_EFFECT_STACK_FAILED", e.what());
      return;
    }
    if (stack_json.empty()) {
      const auto detail = ReadEngineLastError();
      result->Error("GET_LAYER_EFFECT_STACK_FAILED",
                    detail.empty() ? "failed to read layer effect stack"
                                   : detail);
      return;
    }
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("layerEffectStackJson"),
         flutter::EncodableValue(stack_json)},
    }));

  } else if (name == "getLayerMaskStack") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "getLayerMaskStack expects a map");
      return;
    }
    if (!engine_) {
      result->Error("LAYER_MASK_STACK_FAILED", "missing engine instance");
      return;
    }

    uint32_t composition_id = 0u;
    uint32_t layer_id = 0u;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "getLayerMaskStack",
                            &composition_id, &parse_error) ||
        !ReadRequiredUint32(*args, "layerId", "getLayerMaskStack", &layer_id,
                            &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineLayerMaskList list = engine_layer_mask_list_defaults_v1();
    std::vector<EngineLayerMaskSlotSummary> slots;
    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync(
          [this, composition_id, layer_id, &status, &list, &slots]() {
            status = engine_get_layer_mask_slots(engine_, composition_id,
                                                 layer_id, &list, nullptr, 0u);
            if (status != ENGINE_STATUS_OK) {
              return;
            }
            slots.assign(list.slot_count, engine_layer_mask_slot_defaults_v1());
            status = engine_get_layer_mask_slots(
                engine_, composition_id, layer_id, &list,
                slots.empty() ? nullptr : slots.data(),
                static_cast<uint32_t>(slots.size()));
          });
    } catch (const std::exception &e) {
      result->Error("LAYER_MASK_STACK_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "LAYER_MASK_STACK_FAILED",
                              "engine_get_layer_mask_slots", status);
      return;
    }
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("layerMaskStack"),
         flutter::EncodableValue(MaskSlotListMap(list, slots))},
    }));

  } else if (name == "assignLayerMask") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "assignLayerMask expects a map");
      return;
    }
    if (!engine_) {
      result->Error("ASSIGN_LAYER_MASK_FAILED", "missing engine instance");
      return;
    }

    uint32_t composition_id = 0u;
    uint32_t target_layer_id = 0u;
    uint32_t source_layer_id = 0u;
    uint64_t preferred_slot_id = 0u;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "assignLayerMask",
                            &composition_id, &parse_error) ||
        !ReadRequiredUint32(*args, "targetLayerId", "assignLayerMask",
                            &target_layer_id, &parse_error) ||
        !ReadRequiredUint32(*args, "sourceLayerId", "assignLayerMask",
                            &source_layer_id, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }
    if (args->find(flutter::EncodableValue("slotId")) != args->end() &&
        !ReadRequiredUint64AllowZero(*args, "slotId", "assignLayerMask",
                                     &preferred_slot_id, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, composition_id, target_layer_id, source_layer_id,
                         preferred_slot_id, &status]() {
        status = engine_ ? engine_assign_layer_mask(
                               engine_, composition_id, target_layer_id,
                               source_layer_id, preferred_slot_id)
                         : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception &e) {
      result->Error("ASSIGN_LAYER_MASK_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "ASSIGN_LAYER_MASK_FAILED",
                              "engine_assign_layer_mask", status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "removeLayerMask") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "removeLayerMask expects a map");
      return;
    }
    if (!engine_) {
      result->Error("REMOVE_LAYER_MASK_FAILED", "missing engine instance");
      return;
    }

    uint32_t composition_id = 0u;
    uint32_t target_layer_id = 0u;
    uint64_t slot_id = 0u;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "removeLayerMask",
                            &composition_id, &parse_error) ||
        !ReadRequiredUint32(*args, "targetLayerId", "removeLayerMask",
                            &target_layer_id, &parse_error) ||
        !ReadRequiredUint64AllowZero(*args, "slotId", "removeLayerMask",
                                     &slot_id, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, composition_id, target_layer_id, slot_id,
                         &status]() {
        status = engine_ ? engine_remove_layer_mask(engine_, composition_id,
                                                    target_layer_id, slot_id)
                         : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception &e) {
      result->Error("REMOVE_LAYER_MASK_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "REMOVE_LAYER_MASK_FAILED",
                              "engine_remove_layer_mask", status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "setLayerMaskEnabled") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "setLayerMaskEnabled expects a map");
      return;
    }
    if (!engine_) {
      result->Error("SET_LAYER_MASK_ENABLED_FAILED", "missing engine instance");
      return;
    }

    uint32_t composition_id = 0u;
    uint32_t target_layer_id = 0u;
    uint64_t slot_id = 0u;
    bool enabled = false;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "setLayerMaskEnabled",
                            &composition_id, &parse_error) ||
        !ReadRequiredUint32(*args, "targetLayerId", "setLayerMaskEnabled",
                            &target_layer_id, &parse_error) ||
        !ReadRequiredUint64AllowZero(*args, "slotId", "setLayerMaskEnabled",
                                     &slot_id, &parse_error) ||
        !ReadRequiredBool(*args, "enabled", "setLayerMaskEnabled", &enabled,
                          &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, composition_id, target_layer_id, slot_id,
                         enabled, &status]() {
        status = engine_
                     ? engine_set_layer_mask_enabled(engine_, composition_id,
                                                     target_layer_id, slot_id,
                                                     enabled ? 1u : 0u)
                     : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception &e) {
      result->Error("SET_LAYER_MASK_ENABLED_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "SET_LAYER_MASK_ENABLED_FAILED",
                              "engine_set_layer_mask_enabled", status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "setLayerMaskInverted") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "setLayerMaskInverted expects a map");
      return;
    }
    if (!engine_) {
      result->Error("SET_LAYER_MASK_INVERTED_FAILED",
                    "missing engine instance");
      return;
    }

    uint32_t composition_id = 0u;
    uint32_t target_layer_id = 0u;
    uint64_t slot_id = 0u;
    bool inverted = false;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "setLayerMaskInverted",
                            &composition_id, &parse_error) ||
        !ReadRequiredUint32(*args, "targetLayerId", "setLayerMaskInverted",
                            &target_layer_id, &parse_error) ||
        !ReadRequiredUint64AllowZero(*args, "slotId", "setLayerMaskInverted",
                                     &slot_id, &parse_error) ||
        !ReadRequiredBool(*args, "inverted", "setLayerMaskInverted", &inverted,
                          &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, composition_id, target_layer_id, slot_id,
                         inverted, &status]() {
        status = engine_
                     ? engine_set_layer_mask_inverted(engine_, composition_id,
                                                      target_layer_id, slot_id,
                                                      inverted ? 1u : 0u)
                     : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception &e) {
      result->Error("SET_LAYER_MASK_INVERTED_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "SET_LAYER_MASK_INVERTED_FAILED",
                              "engine_set_layer_mask_inverted", status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "setLayerMaskMode") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "setLayerMaskMode expects a map");
      return;
    }
    if (!engine_) {
      result->Error("SET_LAYER_MASK_MODE_FAILED", "missing engine instance");
      return;
    }

    uint32_t composition_id = 0u;
    uint32_t target_layer_id = 0u;
    uint64_t slot_id = 0u;
    uint32_t mode = 0u;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "setLayerMaskMode",
                            &composition_id, &parse_error) ||
        !ReadRequiredUint32(*args, "targetLayerId", "setLayerMaskMode",
                            &target_layer_id, &parse_error) ||
        !ReadRequiredUint64AllowZero(*args, "slotId", "setLayerMaskMode",
                                     &slot_id, &parse_error) ||
        !ReadRequiredUint32AllowZero(*args, "mode", "setLayerMaskMode", &mode,
                                     &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync(
          [this, composition_id, target_layer_id, slot_id, mode, &status]() {
            status = engine_
                         ? engine_set_layer_mask_mode(
                               engine_, composition_id, target_layer_id,
                               slot_id, mode)
                         : ENGINE_STATUS_INVALID_HANDLE;
          });
    } catch (const std::exception &e) {
      result->Error("SET_LAYER_MASK_MODE_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "SET_LAYER_MASK_MODE_FAILED",
                              "engine_set_layer_mask_mode", status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "setLayerMaskOpacity") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "setLayerMaskOpacity expects a map");
      return;
    }
    if (!engine_) {
      result->Error("SET_LAYER_MASK_OPACITY_FAILED", "missing engine instance");
      return;
    }

    uint32_t composition_id = 0u;
    uint32_t target_layer_id = 0u;
    uint64_t slot_id = 0u;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "setLayerMaskOpacity",
                            &composition_id, &parse_error) ||
        !ReadRequiredUint32(*args, "targetLayerId", "setLayerMaskOpacity",
                            &target_layer_id, &parse_error) ||
        !ReadRequiredUint64AllowZero(*args, "slotId", "setLayerMaskOpacity",
                                     &slot_id, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }
    const auto opacity_it = args->find(flutter::EncodableValue("opacity"));
    double opacity = 0.0;
    if (opacity_it == args->end() ||
        !ReadNumber(opacity_it->second, &opacity) || !std::isfinite(opacity)) {
      result->Error("BAD_ARGS",
                    "setLayerMaskOpacity opacity must be finite number");
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync(
          [this, composition_id, target_layer_id, slot_id, opacity, &status]() {
            status = engine_ ? engine_set_layer_mask_opacity(
                                   engine_, composition_id, target_layer_id,
                                   slot_id, static_cast<float>(opacity))
                             : ENGINE_STATUS_INVALID_HANDLE;
          });
    } catch (const std::exception &e) {
      result->Error("SET_LAYER_MASK_OPACITY_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "SET_LAYER_MASK_OPACITY_FAILED",
                              "engine_set_layer_mask_opacity", status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "setLayerMaskFeather") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "setLayerMaskFeather expects a map");
      return;
    }
    if (!engine_) {
      result->Error("SET_LAYER_MASK_FEATHER_FAILED", "missing engine instance");
      return;
    }

    uint32_t composition_id = 0u;
    uint32_t target_layer_id = 0u;
    uint64_t slot_id = 0u;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "setLayerMaskFeather",
                            &composition_id, &parse_error) ||
        !ReadRequiredUint32(*args, "targetLayerId", "setLayerMaskFeather",
                            &target_layer_id, &parse_error) ||
        !ReadRequiredUint64AllowZero(*args, "slotId", "setLayerMaskFeather",
                                     &slot_id, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }
    const auto feather_it =
        args->find(flutter::EncodableValue("featherRadius"));
    double feather_radius = 0.0;
    if (feather_it == args->end() ||
        !ReadNumber(feather_it->second, &feather_radius) ||
        !std::isfinite(feather_radius)) {
      result->Error("BAD_ARGS",
                    "setLayerMaskFeather featherRadius must be finite number");
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, composition_id, target_layer_id, slot_id,
                         feather_radius, &status]() {
        status = engine_ ? engine_set_layer_mask_feather(
                               engine_, composition_id, target_layer_id,
                               slot_id, static_cast<float>(feather_radius))
                         : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception &e) {
      result->Error("SET_LAYER_MASK_FEATHER_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "SET_LAYER_MASK_FEATHER_FAILED",
                              "engine_set_layer_mask_feather", status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "reorderLayerMask") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "reorderLayerMask expects a map");
      return;
    }
    if (!engine_) {
      result->Error("REORDER_LAYER_MASK_FAILED", "missing engine instance");
      return;
    }

    uint32_t composition_id = 0u;
    uint32_t target_layer_id = 0u;
    uint64_t slot_id = 0u;
    uint64_t before_slot_id = 0u;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "reorderLayerMask",
                            &composition_id, &parse_error) ||
        !ReadRequiredUint32(*args, "targetLayerId", "reorderLayerMask",
                            &target_layer_id, &parse_error) ||
        !ReadRequiredUint64AllowZero(*args, "slotId", "reorderLayerMask",
                                     &slot_id, &parse_error) ||
        !ReadRequiredUint64AllowZero(*args, "beforeSlotId", "reorderLayerMask",
                                     &before_slot_id, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, composition_id, target_layer_id, slot_id,
                         before_slot_id, &status]() {
        status = engine_ ? engine_reorder_layer_mask(engine_, composition_id,
                                                     target_layer_id, slot_id,
                                                     before_slot_id)
                         : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception &e) {
      result->Error("REORDER_LAYER_MASK_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "REORDER_LAYER_MASK_FAILED",
                              "engine_reorder_layer_mask", status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "getProjectSnapshot") {
    if (!engine_) {
      result->Error("PROJECT_SNAPSHOT_FAILED", "missing engine instance");
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    EngineProjectSnapshot snapshot = engine_project_snapshot_defaults_v1();
    std::vector<EngineCompositionSummary> compositions;
    EngineImportedMediaBatch imported_media =
        engine_imported_media_batch_defaults_v1();
    EngineMissingMediaBatch missing_media =
        engine_missing_media_batch_defaults_v1();
    try {
      RunEngineTaskSync([this, &status, &snapshot, &compositions,
                         &imported_media, &missing_media]() {
        status = ReadProjectSnapshotFromEngine(
            engine_, &snapshot, &compositions, &imported_media, &missing_media);
      });
    } catch (const std::exception &e) {
      engine_release_imported_media_batch(&imported_media);
      engine_release_missing_media_batch(&missing_media);
      result->Error("PROJECT_SNAPSHOT_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "PROJECT_SNAPSHOT_FAILED",
                              "engine_get_project_snapshot", status);
      return;
    }

    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("projectSnapshot"),
         flutter::EncodableValue(ProjectSnapshotMap(
             snapshot, compositions, imported_media, missing_media))},
    }));
    engine_release_imported_media_batch(&imported_media);
    engine_release_missing_media_batch(&missing_media);

  } else if (name == "hardwareCapsStartupProbe" ||
             name == "hardwareCapsReprobe") {
    if (!engine_) {
      result->Error("HARDWARE_CAPS_PROBE_FAILED", "missing engine instance");
      return;
    }

    const bool manual_reset = name == "hardwareCapsReprobe";
    HWND target = flutter_hwnd_ ? GetAncestor(flutter_hwnd_, GA_ROOT) : nullptr;
    if (!target) {
      target = flutter_hwnd_;
    }
    if (!target) {
      result->Error("HARDWARE_CAPS_PROBE_FAILED",
                    "missing Flutter window handle");
      return;
    }
    std::thread([this, manual_reset, target,
                 result = std::move(result)]() mutable {
      EngineHardwareCapsReprobeResult probe_result =
          engine_hardware_caps_reprobe_result_defaults_v1();
      const EngineStatus status =
          engine_
              ? (manual_reset
                     ? engine_hardware_caps_reprobe(engine_, &probe_result)
                     : engine_hardware_caps_initialize(engine_, &probe_result))
              : ENGINE_STATUS_INVALID_HANDLE;
      if (status != ENGINE_STATUS_OK && probe_result.reason[0] == '\0') {
        const std::string error = ReadEngineLastError();
        const std::size_t copy_len =
            (std::min)(error.size(),
                       static_cast<std::size_t>(
                           ENGINE_HARDWARE_CAPS_REPROBE_REASON_MAX - 1u));
        std::memcpy(probe_result.reason, error.data(), copy_len);
        probe_result.reason[copy_len] = '\0';
      }
      HardwareCapsProbeCompletion completion;
      completion.result = std::move(result);
      completion.status = status;
      completion.probe_result = probe_result;
      completion.capabilities_json = status == ENGINE_STATUS_OK
                                         ? ReadHardwareCapsJson(engine_)
                                         : std::string();
      {
        std::lock_guard<std::mutex> lock(hardware_caps_probe_result_mutex_);
        pending_hardware_caps_probe_results_.push_back(std::move(completion));
      }
      PostMessage(target, kPresentationEventMessage, 0, 0);
    }).detach();
    return;

  } else if (name == "pollHardwareCapsProgress") {
    if (!engine_) {
      result->Error("HARDWARE_CAPS_PROGRESS_FAILED", "missing engine instance");
      return;
    }

    EngineHardwareCapsProgress progress =
        engine_hardware_caps_progress_defaults_v1();
    const EngineStatus status =
        engine_poll_hardware_caps_progress(engine_, &progress);
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "HARDWARE_CAPS_PROGRESS_FAILED",
                              "engine_poll_hardware_caps_progress", status);
      return;
    }
    result->Success(HardwareCapsProgressValue(progress));
    return;

  } else if (name == "getMediaExportCapabilities") {
    if (!engine_) {
      result->Error("MEDIA_EXPORT_CAPABILITIES_FAILED",
                    "missing engine instance");
      return;
    }
    EngineMediaExportCapabilities capabilities =
        engine_media_export_capabilities_defaults_v1();
    std::vector<EngineMediaExportCapability> entries;
    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, &capabilities, &entries, &status]() {
        status = engine_ ? engine_get_media_export_capabilities(
                               engine_, &capabilities, nullptr, 0u)
                         : ENGINE_STATUS_INVALID_HANDLE;
        if (status != ENGINE_STATUS_OK) {
          return;
        }
        entries.resize(capabilities.capability_count);
        for (EngineMediaExportCapability &entry : entries) {
          entry = engine_media_export_capability_defaults_v1();
        }
        if (!entries.empty()) {
          status = engine_get_media_export_capabilities(
              engine_, &capabilities, entries.data(),
              static_cast<uint32_t>(entries.size()));
        }
      });
    } catch (const std::exception &e) {
      result->Error("MEDIA_EXPORT_CAPABILITIES_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "MEDIA_EXPORT_CAPABILITIES_FAILED",
                              "engine_get_media_export_capabilities", status);
      return;
    }
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("capabilities"),
         flutter::EncodableValue(MediaExportCapabilitiesValue(entries))},
    }));

  } else if (name == "startMediaExport") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "startMediaExport expects a map");
      return;
    }
    if (!engine_) {
      result->Error("START_MEDIA_EXPORT_FAILED", "missing engine instance");
      return;
    }

    ParsedMediaExportRequest request{};
    std::string parse_error;
    if (!ParseMediaExportRequest(*args, "startMediaExport", &request,
                                 &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    {
      std::lock_guard<std::mutex> lock(export_job_mutex_);
      if (export_job_state_.active) {
        result->Error("MEDIA_EXPORT_BUSY",
                      "Another media export is already active.");
        return;
      }
    }

    EngineMediaExportRequest native_request =
        engine_media_export_request_defaults_v1();
    native_request.composition_id = request.composition_id;
    native_request.container = MediaExportContainerValue(request.container_id);
    native_request.codec = MediaExportCodecValue(request.codec_id);
    native_request.encoder_mode =
        MediaExportEncoderModeValue(request.encoder_mode_id);
    native_request.rate_control =
        MediaExportRateControlValue(request.rate_control_id);
    native_request.bitrate_mbps = static_cast<float>(request.bitrate_mbps);
    native_request.include_audio = request.include_audio ? 1u : 0u;
    if (native_request.container == 0u || native_request.codec == 0u ||
        native_request.encoder_mode == 0u ||
        native_request.rate_control == 0u) {
      result->Error("BAD_ARGS",
                    "startMediaExport request contains unknown ids");
      return;
    }

    {
      std::lock_guard<std::mutex> lock(export_job_mutex_);
      if (export_job_state_.active) {
        result->Error("MEDIA_EXPORT_BUSY",
                      "Another media export is already active.");
        return;
      }
      export_job_state_.active = true;
      export_job_state_.composition_id = request.composition_id;
      export_job_state_.output_path = request.output_path;
    }

    const uint32_t accepted_composition_id = request.composition_id;
    const std::string accepted_output_path = request.output_path;
    PostEngineTaskNoWait([this, accepted_composition_id, accepted_output_path,
                          native_request]() mutable {
      EngineMediaExportRequest queued_request = native_request;
      queued_request.output_path = accepted_output_path.c_str();
      EngineStatus status =
          engine_ ? engine_start_media_export(engine_, &queued_request)
                  : ENGINE_STATUS_INVALID_HANDLE;
      if (status != ENGINE_STATUS_OK) {
        const std::string error = ReadEngineLastError();
        EmitExportEvent(ExportEventMetadata{
            "failed",
            accepted_composition_id,
            accepted_output_path,
            0.0,
            error.empty() ? EngineStatusMessage(status) : error,
        });
        std::lock_guard<std::mutex> lock(export_job_mutex_);
        if (export_job_state_.active &&
            export_job_state_.composition_id == accepted_composition_id &&
            export_job_state_.output_path == accepted_output_path) {
          export_job_state_ = ExportJobState{};
        }
        return;
      }

      bool sent_started = false;
      while (true) {
        EngineMediaExportProgress progress =
            engine_media_export_progress_defaults_v1();
        status = engine_ ? engine_poll_media_export(engine_, &progress)
                         : ENGINE_STATUS_INVALID_HANDLE;
        if (status != ENGINE_STATUS_OK) {
          const std::string error = ReadEngineLastError();
          EmitExportEvent(ExportEventMetadata{
              "failed",
              accepted_composition_id,
              accepted_output_path,
              0.0,
              error.empty() ? EngineStatusMessage(status) : error,
          });
          break;
        }

        std::string event_type;
        if (progress.state ==
            static_cast<uint32_t>(ENGINE_MEDIA_EXPORT_STATE_ACTIVE)) {
          event_type = sent_started ? "progress" : "started";
          sent_started = true;
        } else if (progress.state ==
                   static_cast<uint32_t>(ENGINE_MEDIA_EXPORT_STATE_COMPLETED)) {
          event_type = sent_started ? "completed" : "started";
          sent_started = true;
        } else if (progress.state ==
                   static_cast<uint32_t>(ENGINE_MEDIA_EXPORT_STATE_FAILED)) {
          event_type = "failed";
        } else {
          event_type = "progress";
        }

        EmitExportEvent(ExportEventMetadata{
            event_type,
            progress.composition_id != 0u ? progress.composition_id
                                          : accepted_composition_id,
            progress.output_path[0] != '\0' ? std::string(progress.output_path)
                                            : accepted_output_path,
            NormalizeExportProgress(progress),
            std::string(progress.error_text),
        });

        if (progress.state !=
            static_cast<uint32_t>(ENGINE_MEDIA_EXPORT_STATE_ACTIVE)) {
          if (progress.state ==
                  static_cast<uint32_t>(ENGINE_MEDIA_EXPORT_STATE_COMPLETED) &&
              event_type == "started") {
            EmitExportEvent(ExportEventMetadata{
                "completed",
                progress.composition_id != 0u ? progress.composition_id
                                              : accepted_composition_id,
                progress.output_path[0] != '\0'
                    ? std::string(progress.output_path)
                    : accepted_output_path,
                1.0,
                std::string(),
            });
          }
          break;
        }
      }

      std::lock_guard<std::mutex> lock(export_job_mutex_);
      if (export_job_state_.active &&
          export_job_state_.composition_id == accepted_composition_id &&
          export_job_state_.output_path == accepted_output_path) {
        export_job_state_ = ExportJobState{};
      }
    });
    result->Success(StatusOkValue());

  } else if (name == "dispose") {
    Shutdown();
    result->Success();
  } else if (name == "save") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "save expects a map");
      return;
    }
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
          status = engine_save_project(engine_, path.c_str());
        } else {
          status = ENGINE_STATUS_INVALID_HANDLE;
        }
      });
    } catch (const std::exception &e) {
      result->Error("SAVE_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "SAVE_FAILED", "engine_save",
                              status);
      return;
    }
    result->Success(StatusOkValue());

  } else if (name == "load") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "load expects a map");
      return;
    }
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
    EngineImportedMediaBatch imported_media =
        engine_imported_media_batch_defaults_v1();
    EngineMissingMediaBatch missing_media =
        engine_missing_media_batch_defaults_v1();
    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, path, &status, &snapshot, &compositions,
                         &imported_media, &missing_media]() {
        if (engine_) {
          status = engine_load_project(engine_, path.c_str());
          if (status == ENGINE_STATUS_OK) {
            status =
                ReadProjectSnapshotFromEngine(engine_, &snapshot, &compositions,
                                              &imported_media, &missing_media);
          }
        } else {
          status = ENGINE_STATUS_INVALID_HANDLE;
        }
      });
    } catch (const std::exception &e) {
      engine_release_imported_media_batch(&imported_media);
      engine_release_missing_media_batch(&missing_media);
      result->Error("LOAD_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      FinishEngineStatusError(result.get(), "LOAD_FAILED", "engine_load",
                              status);
      return;
    }
    ClearThumbnailTextures();
    result->Success(flutter::EncodableValue(LifecycleProjectResult(
        snapshot, compositions, imported_media, missing_media)));
    engine_release_imported_media_batch(&imported_media);
    engine_release_missing_media_batch(&missing_media);

  } else if (name == "requestRasterPayloadThumbnail") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "requestRasterPayloadThumbnail expects a map");
      return;
    }
    std::string error;
    const int64_t texture_id = RequestRasterPayloadThumbnail(*args, &error);
    if (texture_id == -1) {
      result->Error("THUMBNAIL_FAILED",
                    error.empty() ? "raster payload thumbnail request failed"
                                  : error);
      return;
    }
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("textureId"),
         flutter::EncodableValue(texture_id)},
        {flutter::EncodableValue("width"),
         flutter::EncodableValue(GetArg<int>(*args, "outputSize", 128))},
        {flutter::EncodableValue("height"),
         flutter::EncodableValue(GetArg<int>(*args, "outputSize", 128))},
    }));

  } else if (name == "releaseRasterPayloadThumbnail") {
    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "releaseRasterPayloadThumbnail expects a map");
      return;
    }
    const int64_t texture_id = GetArg<int64_t>(*args, "textureId", -1);
    if (texture_id == -1) {
      result->Error("BAD_ARGS",
                    "releaseRasterPayloadThumbnail missing textureId");
      return;
    }
    ReleaseRasterPayloadThumbnail(texture_id);
    result->Success(StatusOkValue());

  } else if (name == "engineCommand") {

    const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) {
      result->Error("BAD_ARGS", "engineCommand expects a map");
      return;
    }

    int type = GetArg<int>(*args, "type", -1);
    std::vector<uint8_t> payload =
        GetArg<std::vector<uint8_t>>(*args, "payload", {});
    state_command_request_bytes_window_.fetch_add(payload.size(),
                                                  std::memory_order_relaxed);

    if (type != -1 && engine_) {
      const bool is_undo_command = IsUndoCommandType(type);
      const auto started_at = std::chrono::steady_clock::now();
      EngineResponse resp{};
      if (BridgeTransportDebugEnabled()) {
        ENGINE_LOG_BRIDGE(
            "engineCommand begin type=%d payload_bytes=%llu undo=%d", type,
            static_cast<unsigned long long>(payload.size()),
            is_undo_command ? 1 : 0);
      }
      try {
        RunEngineTaskSync([this, &resp, type, &payload]() {
          if (!engine_) {
            resp.statusCode = -1;
            return;
          }
          resp = engine_post_command(
              engine_, static_cast<EngineCommandType>(type),
              payload.empty() ? nullptr : payload.data(), payload.size());
        });
      } catch (const std::exception &e) {
        result->Error("ENGINE_COMMAND_FAILED", e.what());
        return;
      }

      std::vector<uint8_t> payload_bytes;
      if (resp.payload != nullptr && resp.payload_size > 0) {
        payload_bytes.assign(resp.payload, resp.payload + resp.payload_size);
      }
      engine_release_command_response_payload();
      state_command_response_bytes_window_.fetch_add(payload_bytes.size(),
                                                     std::memory_order_relaxed);
      if (is_undo_command) {
        const auto elapsed_us =
            std::chrono::duration_cast<std::chrono::microseconds>(
                std::chrono::steady_clock::now() - started_at)
                .count();
        undo_command_count_window_.fetch_add(1, std::memory_order_relaxed);
        undo_command_request_bytes_window_.fetch_add(payload.size(),
                                                     std::memory_order_relaxed);
        undo_command_response_bytes_window_.fetch_add(
            payload_bytes.size(), std::memory_order_relaxed);
        undo_command_time_us_window_.fetch_add(
            static_cast<uint64_t>(elapsed_us), std::memory_order_relaxed);
      }

      flutter::EncodableMap resp_map{
          {flutter::EncodableValue("statusCode"),
           flutter::EncodableValue(resp.statusCode)},
          {flutter::EncodableValue("payload"),
           flutter::EncodableValue(payload_bytes)},
          {flutter::EncodableValue("payloadSize"),
           flutter::EncodableValue(static_cast<int64_t>(payload_bytes.size()))},
      };
      const char *command_error = engine_last_error();
      if (command_error && command_error[0] != '\0') {
        resp_map[flutter::EncodableValue("errorMessage")] =
            flutter::EncodableValue(std::string(command_error));
      }
      const auto elapsed_us =
          std::chrono::duration_cast<std::chrono::microseconds>(
              std::chrono::steady_clock::now() - started_at)
              .count();
      if (BridgeTransportDebugEnabled()) {
        ENGINE_LOG_BRIDGE(
            "engineCommand end type=%d status=%d payload_bytes=%llu "
            "response_bytes=%llu elapsed_us=%lld error=%s",
            type, resp.statusCode,
            static_cast<unsigned long long>(payload.size()),
            static_cast<unsigned long long>(payload_bytes.size()),
            static_cast<long long>(elapsed_us),
            (command_error && command_error[0] != '\0') ? command_error
                                                        : "<none>");
      }
      result->Success(flutter::EncodableValue(resp_map));

    } else {
      if (BridgeTransportDebugEnabled()) {
        ENGINE_LOG_BRIDGE(
            "engineCommand rejected type=%d engine=%p payload_bytes=%llu", type,
            static_cast<void *>(engine_),
            static_cast<unsigned long long>(payload.size()));
      }
      result->Error("BAD_ARGS",
                    "Invalid command type or missing engine instance");
    }
  } else {
    result->NotImplemented();
  }
}

// ---------------------------------------------------------------------------
// Method channel — input
// ---------------------------------------------------------------------------

void EnginePlugin::HandleInputCall(
    const flutter::MethodCall<flutter::EncodableValue> &call,
    std::unique_ptr<flutter::MethodResult<flutter::EncodableValue>> result) {
  const std::string &method_name = call.method_name();
  const bool sync_terminal = method_name == "pointerBatchSync";
  if ((method_name != "pointerBatch" && !sync_terminal) || !engine_) {
    result->NotImplemented();
    return;
  }

  const auto *payload = std::get_if<std::vector<uint8_t>>(call.arguments());
  if (!payload) {
    result->Error("BAD_ARGS", "pointerBatch expects Uint8List payload");
    return;
  }

  EngineInputBatchViewV2 view{};
  const EngineStatus decode_status = engine_decode_input_batch_v2(
      payload->empty() ? nullptr : payload->data(), payload->size(), &view);
  if (decode_status != ENGINE_STATUS_OK) {
    const auto detail = ReadEngineLastError();
    result->Error("BAD_INPUT_BATCH",
                  detail.empty() ? "input batch decode failed" : detail);
    return;
  }

  const std::size_t event_size =
      static_cast<std::size_t>(view.header.event_size);
  std::vector<EnginePointerEvent> events;
  events.reserve(view.header.event_count);
  for (std::size_t index = 0; index < view.header.event_count; ++index) {
    EnginePointerEvent event{};
    std::memcpy(&event, view.events_bytes + index * event_size, sizeof(event));
    events.push_back(event);
  }

  if (RenderDebugEnabled()) {
    for (const EnginePointerEvent &event : events) {
      if (event.phase == ENGINE_POINTER_DOWN) {
        HostRenderDebugLog(
            "bucket.fill.bridge receive pointer-down sync=%d kind=%u "
            "coord_space=%u x=%.2f y=%.2f pressure=%.3f buttons=%u",
            sync_terminal ? 1 : 0,
            static_cast<unsigned>(event.kind),
            static_cast<unsigned>(event.coordinate_space),
            static_cast<double>(event.x),
            static_cast<double>(event.y),
            static_cast<double>(event.pressure),
            static_cast<unsigned>(event.buttons));
      }
    }
  }

  if (!sync_terminal) {
    for (const EnginePointerEvent &event : events) {
      EnqueueInputEvent(event);
    }
    result->Success();
    return;
  }

  EngineStatus status = ENGINE_STATUS_OK;
  std::string detail;
  try {
    RunEngineTaskSync([this, &events, &status, &detail]() {
      DrainInputEvents();
      for (const EnginePointerEvent &event : events) {
        if (!engine_) {
          status = ENGINE_STATUS_INVALID_HANDLE;
          detail = "engine is not initialized";
          return;
        }
        status = engine_post_movement(engine_, &event);
        if (status != ENGINE_STATUS_OK) {
          detail = ReadEngineLastError();
          return;
        }
      }
    });
  } catch (const std::exception &e) {
    result->Error("ENGINE_POINTER_SYNC_FAILED", e.what());
    return;
  }
  if (status != ENGINE_STATUS_OK) {
    result->Error("ENGINE_POINTER_SYNC_STATUS",
                  detail.empty() ? "synchronous pointer processing failed"
                                 : detail);
    return;
  }
  result->Success();
}
