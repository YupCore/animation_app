#include "engine_plugin.h"

#include <GL/gl.h>  // WGL declarations (wglCreateContext, wglMakeCurrent, etc.)

#include <flutter/method_result_functions.h>
#include <flutter/standard_method_codec.h>

#include <cassert>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <future>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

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

static bool ReadRequiredInt64(const flutter::EncodableMap& map,
                              const char* key,
                              const char* context,
                              int64_t* out,
                              std::string* error) {
  const auto it = map.find(flutter::EncodableValue(key));
  if (it == map.end()) {
    *error = std::string(context) + " missing field: " + key;
    return false;
  }

  if (const auto* value = std::get_if<int32_t>(&it->second)) {
    *out = static_cast<int64_t>(*value);
    return true;
  }
  if (const auto* value = std::get_if<int64_t>(&it->second)) {
    *out = *value;
    return true;
  }

  *error = std::string(context) + " field must be integer: " + key;
  return false;
}

static bool ReadOptionalInt64AllowZero(const flutter::EncodableMap& map,
                                       const char* key,
                                       const char* context,
                                       int64_t default_value,
                                       int64_t* out,
                                       std::string* error) {
  const auto it = map.find(flutter::EncodableValue(key));
  if (it == map.end()) {
    *out = default_value;
    return true;
  }

  int64_t value = 0;
  if (!ReadRequiredInt64(map, key, context, &value, error) || value < 0) {
    *error = std::string(context) + " field must be non-negative integer: " + key;
    return false;
  }

  *out = value;
  return true;
}

static bool ParseProjectCreateParams(const flutter::EncodableMap& map,
                                     const char* context,
                                     EngineProjectCreateParams* out_params,
                                     std::string* error) {
  EngineProjectCreateParams params =
      engine_project_create_params_defaults_v1();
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

static bool ParseCompositionCreateParams(
    const flutter::EncodableMap& map,
    const char* context,
    EngineCompositionCreateParams* out_params,
    std::string* error) {
  EngineCompositionCreateParams params =
      engine_composition_create_params_defaults_v1();
  if (!ReadRequiredUint32(map, "width", context, &params.width, error) ||
      !ReadRequiredUint32(map, "height", context, &params.height, error) ||
      !ReadRequiredUint32(map, "durationFrames", context, &params.duration_frames, error)) {
    return false;
  }

  *out_params = params;
  return true;
}

static bool ParseCompositionSettingsParams(
    const flutter::EncodableMap& map,
    const char* context,
    EngineCompositionSettingsParams* out_params,
    std::string* error) {
  EngineCompositionSettingsParams params =
      engine_composition_settings_params_defaults_v1();
  if (!ReadRequiredUint32(map, "compositionId", context, &params.composition_id, error) ||
      !ReadRequiredUint32(map, "width", context, &params.width, error) ||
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
          "exposureMode",
          context,
          &params.exposure_mode,
          error)) {
    return false;
  }

  *out_params = params;
  return true;
}

static flutter::EncodableMap ProjectSettingsMap(
    const EngineProjectCreateParams& settings) {
  flutter::EncodableList background{
      flutter::EncodableValue(static_cast<double>(settings.background_rgba[0])),
      flutter::EncodableValue(static_cast<double>(settings.background_rgba[1])),
      flutter::EncodableValue(static_cast<double>(settings.background_rgba[2])),
      flutter::EncodableValue(static_cast<double>(settings.background_rgba[3])),
  };
  return flutter::EncodableMap{
      {flutter::EncodableValue("width"),
       flutter::EncodableValue(static_cast<int64_t>(settings.width))},
      {flutter::EncodableValue("height"),
       flutter::EncodableValue(static_cast<int64_t>(settings.height))},
      {flutter::EncodableValue("fpsNumerator"),
       flutter::EncodableValue(static_cast<int64_t>(settings.fps_numerator))},
      {flutter::EncodableValue("fpsDenominator"),
       flutter::EncodableValue(static_cast<int64_t>(settings.fps_denominator))},
      {flutter::EncodableValue("durationFrames"),
       flutter::EncodableValue(static_cast<int64_t>(settings.duration_frames))},
      {flutter::EncodableValue("backgroundRgba"), flutter::EncodableValue(background)},
  };
}

static flutter::EncodableMap LifecycleProjectResult(
    const EngineProjectCreateParams& settings) {
  return flutter::EncodableMap{
      {flutter::EncodableValue("statusCode"),
       flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
      {flutter::EncodableValue("settings"),
       flutter::EncodableValue(ProjectSettingsMap(settings))},
  };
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

static flutter::EncodableMap CompositionSummaryMap(
    const EngineCompositionSummary& summary) {
  flutter::EncodableList background{
      flutter::EncodableValue(static_cast<double>(summary.background_rgba[0])),
      flutter::EncodableValue(static_cast<double>(summary.background_rgba[1])),
      flutter::EncodableValue(static_cast<double>(summary.background_rgba[2])),
      flutter::EncodableValue(static_cast<double>(summary.background_rgba[3])),
  };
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
      {flutter::EncodableValue("backgroundRgba"), flutter::EncodableValue(background)},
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

static flutter::EncodableMap LifecycleProjectResult(
    const EngineProjectCreateParams& settings,
    const EngineProjectSnapshot& snapshot,
    const std::vector<EngineCompositionSummary>& compositions) {
  flutter::EncodableMap result = LifecycleProjectResult(settings);
  result[flutter::EncodableValue("projectSnapshot")] =
      flutter::EncodableValue(ProjectSnapshotMap(snapshot, compositions));
  return result;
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
    record.buf_ready = false;
  } else if (record.pres_buf.empty()) {
    record.pres_buf.assign(bytes, 0);
  }
  record.dirty = true;
}

EnginePlugin::HostTextureRecord*
EnginePlugin::FindTextureRecordByTextureIdLocked(int64_t texture_id) {
  for (HostTextureRecord& record : texture_records_) {
    if (record.texture_id == texture_id) {
      return &record;
    }
  }
  return nullptr;
}

EnginePlugin::HostTextureRecord*
EnginePlugin::FindTextureRecordByViewportIdLocked(uint32_t viewport_id) {
  for (HostTextureRecord& record : texture_records_) {
    if (record.viewport_id == viewport_id) {
      return &record;
    }
  }
  return nullptr;
}

bool EnginePlugin::AllPresentationReadersReleasedLocked() const {
  for (const HostTextureRecord& record : texture_records_) {
    if (record.pres_buf_readers > 0) {
      return false;
    }
  }
  return true;
}

void EnginePlugin::BeginTextureRecordMutationLocked(
    std::unique_lock<std::mutex>& lock) {
  buffer_cv_.wait(lock, [this] {
    return (!texture_records_rendering_ && !texture_records_mutating_) ||
           !running_.load();
  });
  texture_records_mutating_ = true;
}

void EnginePlugin::EndTextureRecordMutationLocked() {
  texture_records_mutating_ = false;
  buffer_cv_.notify_all();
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
  std::lock_guard<std::mutex> lock(metrics_mutex_);
  const auto now = std::chrono::steady_clock::now();
  const auto elapsed_ms =
      std::chrono::duration_cast<std::chrono::milliseconds>(
          now - metrics_window_start_)
          .count();
  if (elapsed_ms < 1000) {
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

  uint32_t default_viewport_id = 0u;
  EngineStatus status =
      engine_create_viewport(engine_, 1u, width, height, &default_viewport_id);
  if (status != ENGINE_STATUS_OK || default_viewport_id == 0u) {
    const auto detail = ReadEngineLastError();
    std::fprintf(
        stderr,
        "[engine.viewport] create default failed status=%d detail=%s\n",
        static_cast<int>(status),
        detail.empty() ? "<none>" : detail.c_str());
    engine_destroy(engine_);
    engine_ = nullptr;
    wglMakeCurrent(nullptr, nullptr);
    DestroyGLContext();
    return -1;
  }

  // Release context — render thread will own it from now on.
  wglMakeCurrent(nullptr, nullptr);

  HostTextureRecord record;
  record.owner = this;
  record.viewport_id = default_viewport_id;
  record.composition_id = 1u;
  record.timeline_frame = 0;
  AllocateBuffers(record, width, height, /*reset_presentation=*/true);

  record.texture_variant = std::make_unique<flutter::TextureVariant>(
      flutter::PixelBufferTexture(
          [this, default_viewport_id](
              size_t w,
              size_t h) -> const FlutterDesktopPixelBuffer* {
            return CopyPixelBufferForViewport(default_viewport_id, w, h);
          }));
  record.texture_id =
      texture_registrar_->RegisterTexture(record.texture_variant.get());
  if (record.texture_id == -1) {
    wglMakeCurrent(gl_hdc_, gl_ctx_);
    engine_destroy_viewport(engine_, default_viewport_id);
    engine_destroy(engine_);
    engine_ = nullptr;
    wglMakeCurrent(nullptr, nullptr);
    DestroyGLContext();
    return -1;
  }
  default_texture_id_ = record.texture_id;
  texture_records_.push_back(std::move(record));

  // Start render thread.
  running_.store(true);
  render_thread_ = std::thread([this] { RenderLoop(); });

  return default_texture_id_;
}

void EnginePlugin::Resize(int width, int height) {
  if (!engine_) return;
  ResizeViewportTexture(default_texture_id_, width, height);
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
  for (HostTextureRecord& record : texture_records_) {
    if (record.texture_id != -1) {
      texture_registrar_->UnregisterTexture(record.texture_id);
      record.texture_id = -1;
    }
    record.texture_variant.reset();
  }
  texture_records_.clear();
  default_texture_id_ = -1;

  DestroyGLContext();
}

int64_t EnginePlugin::CreateViewportTexture(
    int width,
    int height,
    uint32_t composition_id,
    int64_t timeline_frame,
    uint32_t* out_viewport_id) {
  if (!engine_ || composition_id == 0u || width <= 0 || height <= 0) {
    return -1;
  }

  const PresentationSize presentation_size =
      ClampPresentationSize(width, height);
  width = presentation_size.width;
  height = presentation_size.height;

  uint32_t viewport_id = 0u;
  EngineStatus status = ENGINE_STATUS_OK;
  try {
    RunEngineTaskSync([this, composition_id, width, height, &viewport_id, &status]() {
      status = engine_
          ? engine_create_viewport(
                engine_,
                composition_id,
                width,
                height,
                &viewport_id)
          : ENGINE_STATUS_INVALID_HANDLE;
    });
  } catch (...) {
    return -1;
  }
  if (status != ENGINE_STATUS_OK || viewport_id == 0u) {
    return -1;
  }

  HostTextureRecord record;
  record.owner = this;
  record.viewport_id = viewport_id;
  record.composition_id = composition_id;
  record.timeline_frame = timeline_frame;
  AllocateBuffers(record, width, height, /*reset_presentation=*/true);
  record.texture_variant = std::make_unique<flutter::TextureVariant>(
      flutter::PixelBufferTexture(
          [this, viewport_id](
              size_t w,
              size_t h) -> const FlutterDesktopPixelBuffer* {
            return CopyPixelBufferForViewport(viewport_id, w, h);
          }));
  record.texture_id =
      texture_registrar_->RegisterTexture(record.texture_variant.get());
  if (record.texture_id == -1) {
    RunEngineTaskSync([this, viewport_id]() {
      if (engine_) {
        engine_destroy_viewport(engine_, viewport_id);
      }
    });
    return -1;
  }

  const int64_t texture_id = record.texture_id;
  {
    std::unique_lock<std::mutex> lock(buffer_mutex_);
    BeginTextureRecordMutationLocked(lock);
    buffer_cv_.wait(lock, [this] {
      return AllPresentationReadersReleasedLocked();
    });
    texture_records_.push_back(std::move(record));
    EndTextureRecordMutationLocked();
  }

  if (out_viewport_id) {
    *out_viewport_id = viewport_id;
  }
  task_cv_.notify_one();
  return texture_id;
}

bool EnginePlugin::ResizeViewportTexture(int64_t texture_id, int width, int height) {
  if (!engine_ || texture_id == -1 || width <= 0 || height <= 0) {
    return false;
  }

  const PresentationSize presentation_size =
      ClampPresentationSize(width, height);
  width = presentation_size.width;
  height = presentation_size.height;

  uint32_t viewport_id = 0u;
  bool is_default_texture = false;
  {
    std::lock_guard<std::mutex> lock(buffer_mutex_);
    HostTextureRecord* record = FindTextureRecordByTextureIdLocked(texture_id);
    if (!record || !record->active) {
      return false;
    }
    viewport_id = record->viewport_id;
    is_default_texture = texture_id == default_texture_id_;
  }

  EngineStatus status = ENGINE_STATUS_OK;
  try {
    RunEngineTaskSync([this, is_default_texture, viewport_id, width, height, &status]() {
      status = engine_
          ? engine_resize_viewport(engine_, viewport_id, width, height)
          : ENGINE_STATUS_INVALID_HANDLE;
      if (status == ENGINE_STATUS_OK && is_default_texture) {
        engine_resize(engine_, width, height);
      }
    });
  } catch (...) {
    return false;
  }
  if (status != ENGINE_STATUS_OK) {
    return false;
  }

  {
    std::unique_lock<std::mutex> lock(buffer_mutex_);
    BeginTextureRecordMutationLocked(lock);
    buffer_cv_.wait(lock, [this, texture_id] {
      const HostTextureRecord* record = nullptr;
      for (const HostTextureRecord& candidate : texture_records_) {
        if (candidate.texture_id == texture_id) {
          record = &candidate;
          break;
        }
      }
      return !record || record->pres_buf_readers == 0;
    });
    HostTextureRecord* record = FindTextureRecordByTextureIdLocked(texture_id);
    if (record && record->active) {
      AllocateBuffers(*record, width, height, /*reset_presentation=*/false);
    }
    EndTextureRecordMutationLocked();
  }
  task_cv_.notify_one();
  return true;
}

bool EnginePlugin::SetViewportComposition(
    uint32_t viewport_id,
    uint32_t composition_id,
    int64_t timeline_frame) {
  if (!engine_ || viewport_id == 0u || composition_id == 0u || timeline_frame < 0) {
    return false;
  }

  {
    std::lock_guard<std::mutex> lock(buffer_mutex_);
    HostTextureRecord* record = FindTextureRecordByViewportIdLocked(viewport_id);
    if (!record || !record->active) {
      return false;
    }
  }

  EngineStatus status = ENGINE_STATUS_OK;
  try {
    RunEngineTaskSync([this, viewport_id, composition_id, &status]() {
      status = engine_
          ? engine_set_viewport_composition(engine_, viewport_id, composition_id)
          : ENGINE_STATUS_INVALID_HANDLE;
    });
  } catch (...) {
    return false;
  }
  if (status != ENGINE_STATUS_OK) {
    return false;
  }

  {
    std::lock_guard<std::mutex> lock(buffer_mutex_);
    HostTextureRecord* record = FindTextureRecordByViewportIdLocked(viewport_id);
    if (record && record->active) {
      record->composition_id = composition_id;
      record->timeline_frame = timeline_frame;
      record->dirty = true;
    }
  }
  task_cv_.notify_one();
  return true;
}

bool EnginePlugin::DestroyViewportTexture(int64_t texture_id) {
  if (!engine_ || texture_id == -1) {
    return false;
  }

  uint32_t viewport_id = 0u;
  {
    std::unique_lock<std::mutex> lock(buffer_mutex_);
    BeginTextureRecordMutationLocked(lock);
    HostTextureRecord* record = FindTextureRecordByTextureIdLocked(texture_id);
    if (!record || !record->active) {
      EndTextureRecordMutationLocked();
      return false;
    }
    record->active = false;
    viewport_id = record->viewport_id;
    EndTextureRecordMutationLocked();
  }

  texture_registrar_->UnregisterTexture(texture_id);

  try {
    RunEngineTaskSync([this, viewport_id]() {
      if (engine_) {
        engine_destroy_viewport(engine_, viewport_id);
      }
    });
  } catch (...) {
    return false;
  }

  {
    std::unique_lock<std::mutex> lock(buffer_mutex_);
    BeginTextureRecordMutationLocked(lock);
    buffer_cv_.wait(lock, [this] {
      return AllPresentationReadersReleasedLocked();
    });
    for (auto it = texture_records_.begin(); it != texture_records_.end(); ++it) {
      if (it->texture_id == texture_id) {
        if (default_texture_id_ == texture_id) {
          default_texture_id_ = -1;
        }
        texture_records_.erase(it);
        break;
      }
    }
    EndTextureRecordMutationLocked();
  }
  return true;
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

    std::vector<int64_t> textures_to_mark;
    {
      std::unique_lock<std::mutex> lock(buffer_mutex_);
      buffer_cv_.wait(lock, [this] {
        return !texture_records_mutating_ || !running_.load();
      });
      if (!running_.load()) {
        break;
      }
      texture_records_rendering_ = true;

      for (HostTextureRecord& record : texture_records_) {
        if (!record.active || record.viewport_id == 0u ||
            record.back_buf.empty()) {
          continue;
        }

        EngineViewportRenderParams params =
            engine_viewport_render_params_defaults_v1();
        params.viewport_id = record.viewport_id;
        params.timeline_frame = record.timeline_frame;
        params.render_tick = record.dirty ? 0u : frame_id_;

        EngineFrameInfo frame = engine_render_viewport_frame_v2(
            engine_,
            &params,
            record.back_buf.data(),
            0);
        if (!frame.rendered) {
          continue;
        }

        readback_time_us_window_.fetch_add(
            frame.readback_time_us,
            std::memory_order_relaxed);
        readback_samples_window_.fetch_add(1, std::memory_order_relaxed);

        buffer_cv_.wait(lock, [&record, this] {
          return record.pres_buf_readers == 0 || !running_.load();
        });
        if (!running_.load()) {
          break;
        }

        if (record.pres_buf.size() != record.back_buf.size()) {
          record.pres_buf.resize(record.back_buf.size());
        }

        const auto copy_start = std::chrono::steady_clock::now();
        std::memcpy(
            record.pres_buf.data(),
            record.back_buf.data(),
            record.back_buf.size());
        const auto copy_end = std::chrono::steady_clock::now();
        buffer_copy_bytes_window_.fetch_add(
            record.back_buf.size(),
            std::memory_order_relaxed);
        buffer_copy_time_us_window_.fetch_add(
            static_cast<uint64_t>(
                std::chrono::duration_cast<std::chrono::microseconds>(
                    copy_end - copy_start)
                    .count()),
            std::memory_order_relaxed);
        buffer_copy_samples_window_.fetch_add(1, std::memory_order_relaxed);
        record.buf_ready = true;
        record.dirty = false;
        textures_to_mark.push_back(record.texture_id);
      }

      texture_records_rendering_ = false;
      lock.unlock();
      buffer_cv_.notify_all();
    }
    ++frame_id_;

    for (int64_t texture_id : textures_to_mark) {
      if (texture_id != -1) {
        texture_registrar_->MarkTextureFrameAvailable(texture_id);
      }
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
    size_t /*width*/, size_t /*height*/) {
  return CopyPixelBufferForViewport(1u, 0u, 0u);
}

const FlutterDesktopPixelBuffer* EnginePlugin::CopyPixelBufferForViewport(
    uint32_t viewport_id,
    size_t /*width*/,
    size_t /*height*/) {
  std::lock_guard<std::mutex> lock(buffer_mutex_);
  if (texture_records_mutating_) {
    return nullptr;
  }

  HostTextureRecord* record = FindTextureRecordByViewportIdLocked(viewport_id);
  if (!record || !record->active || !record->buf_ready ||
      record->pres_buf.empty()) {
    return nullptr;
  }

  ++record->pres_buf_readers;
  record->desktop_pixel_buffer.buffer = record->pres_buf.data();
  record->desktop_pixel_buffer.width  = static_cast<size_t>(record->width);
  record->desktop_pixel_buffer.height = static_cast<size_t>(record->height);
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

  } 
  else if (name == "resize") {
    const auto* args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) { result->Error("BAD_ARGS", "resize expects a map"); return; }
    if (!engine_) { result->Error("RESIZE_FAILED", "missing engine instance"); return; }
    const int width = GetArg<int>(*args, "width", 0);
    const int height = GetArg<int>(*args, "height", 0);
    if (!ResizeViewportTexture(default_texture_id_, width, height)) {
      const auto detail = ReadEngineLastError();
      result->Error(
          "RESIZE_FAILED",
          detail.empty() ? "resize failed" : detail);
      return;
    }
    result->Success(flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK)));

  } else if (name == "createViewportTexture") {
    const auto* args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) { result->Error("BAD_ARGS", "createViewportTexture expects a map"); return; }
    if (!engine_) { result->Error("CREATE_VIEWPORT_TEXTURE_FAILED", "missing engine instance"); return; }

    uint32_t composition_id = 0u;
    int64_t timeline_frame = 0;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "createViewportTexture", &composition_id, &parse_error) ||
        !ReadOptionalInt64AllowZero(*args, "timelineFrame", "createViewportTexture", 0, &timeline_frame, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    uint32_t viewport_id = 0u;
    const int64_t texture_id = CreateViewportTexture(
        GetArg<int>(*args, "width", 0),
        GetArg<int>(*args, "height", 0),
        composition_id,
        timeline_frame,
        &viewport_id);
    if (texture_id == -1 || viewport_id == 0u) {
      const auto detail = ReadEngineLastError();
      result->Error(
          "CREATE_VIEWPORT_TEXTURE_FAILED",
          detail.empty() ? "create viewport texture failed" : detail);
      return;
    }
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("textureId"),
         flutter::EncodableValue(texture_id)},
        {flutter::EncodableValue("viewportId"),
         flutter::EncodableValue(static_cast<int64_t>(viewport_id))},
    }));

  } else if (name == "resizeViewportTexture") {
    const auto* args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) { result->Error("BAD_ARGS", "resizeViewportTexture expects a map"); return; }
    if (!engine_) { result->Error("RESIZE_VIEWPORT_TEXTURE_FAILED", "missing engine instance"); return; }

    int64_t texture_id = -1;
    std::string parse_error;
    if (!ReadRequiredInt64(*args, "textureId", "resizeViewportTexture", &texture_id, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }
    if (!ResizeViewportTexture(
            texture_id,
            GetArg<int>(*args, "width", 0),
            GetArg<int>(*args, "height", 0))) {
      const auto detail = ReadEngineLastError();
      result->Error(
          "RESIZE_VIEWPORT_TEXTURE_FAILED",
          detail.empty() ? "resize viewport texture failed" : detail);
      return;
    }
    result->Success(flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK)));

  } else if (name == "setViewportComposition") {
    const auto* args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) { result->Error("BAD_ARGS", "setViewportComposition expects a map"); return; }
    if (!engine_) { result->Error("SET_VIEWPORT_COMPOSITION_FAILED", "missing engine instance"); return; }

    uint32_t viewport_id = 0u;
    uint32_t composition_id = 0u;
    int64_t timeline_frame = 0;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "viewportId", "setViewportComposition", &viewport_id, &parse_error) ||
        !ReadRequiredUint32(*args, "compositionId", "setViewportComposition", &composition_id, &parse_error) ||
        !ReadOptionalInt64AllowZero(*args, "timelineFrame", "setViewportComposition", 0, &timeline_frame, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }
    if (!SetViewportComposition(viewport_id, composition_id, timeline_frame)) {
      const auto detail = ReadEngineLastError();
      result->Error(
          "SET_VIEWPORT_COMPOSITION_FAILED",
          detail.empty() ? "set viewport composition failed" : detail);
      return;
    }
    result->Success(flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK)));

  } else if (name == "destroyViewportTexture") {
    const auto* args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) { result->Error("BAD_ARGS", "destroyViewportTexture expects a map"); return; }
    if (!engine_) { result->Error("DESTROY_VIEWPORT_TEXTURE_FAILED", "missing engine instance"); return; }

    int64_t texture_id = -1;
    std::string parse_error;
    if (!ReadRequiredInt64(*args, "textureId", "destroyViewportTexture", &texture_id, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }
    if (!DestroyViewportTexture(texture_id)) {
      const auto detail = ReadEngineLastError();
      result->Error(
          "DESTROY_VIEWPORT_TEXTURE_FAILED",
          detail.empty() ? "destroy viewport texture failed" : detail);
      return;
    }
    result->Success(flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK)));

  } else if (name == "createProject") {
    const auto* args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) { result->Error("BAD_ARGS", "createProject expects a map"); return; }
    if (!engine_) { result->Error("CREATE_PROJECT_FAILED", "missing engine instance"); return; }

    EngineProjectCreateParams params{};
    std::string parse_error;
    if (!ParseProjectCreateParams(*args, "createProject", &params, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    EngineProjectCreateParams settings = engine_project_create_params_defaults_v1();
    EngineProjectSnapshot snapshot = engine_project_snapshot_defaults_v1();
    std::vector<EngineCompositionSummary> compositions;
    try {
      RunEngineTaskSync([this, &params, &status, &settings, &snapshot, &compositions]() {
        if (!engine_) {
          status = ENGINE_STATUS_INVALID_HANDLE;
          return;
        }
        status = engine_create_project(engine_, &params);
        if (status == ENGINE_STATUS_OK) {
          settings = engine_project_create_params_defaults_v1();
          status = engine_get_project_settings(engine_, &settings);
        }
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
      const auto detail = ReadEngineLastError();
      const auto fallback =
          std::string("engine_create_project failed: ") +
          EngineStatusMessage(status);
      result->Error(
          "CREATE_PROJECT_FAILED",
          detail.empty() ? fallback : detail);
      return;
    }

    result->Success(flutter::EncodableValue(
        LifecycleProjectResult(settings, snapshot, compositions)));

  } else if (name == "updateProjectSettings") {
    const auto* args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) { result->Error("BAD_ARGS", "updateProjectSettings expects a map"); return; }
    if (!engine_) { result->Error("UPDATE_PROJECT_SETTINGS_FAILED", "missing engine instance"); return; }

    EngineProjectCreateParams params{};
    std::string parse_error;
    if (!ParseProjectCreateParams(*args, "updateProjectSettings", &params, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    EngineProjectCreateParams settings = engine_project_create_params_defaults_v1();
    try {
      RunEngineTaskSync([this, &params, &status, &settings]() {
        if (!engine_) {
          status = ENGINE_STATUS_INVALID_HANDLE;
          return;
        }
        status = engine_update_project_settings(engine_, &params);
        if (status == ENGINE_STATUS_OK) {
          settings = engine_project_create_params_defaults_v1();
          status = engine_get_project_settings(engine_, &settings);
        }
      });
    } catch (const std::exception& e) {
      result->Error("UPDATE_PROJECT_SETTINGS_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      const auto detail = ReadEngineLastError();
      const auto fallback =
          std::string("engine_update_project_settings failed: ") +
          EngineStatusMessage(status);
      result->Error(
          "UPDATE_PROJECT_SETTINGS_FAILED",
          detail.empty() ? fallback : detail);
      return;
    }

    result->Success(flutter::EncodableValue(LifecycleProjectResult(settings)));

  } else if (name == "createComposition") {
    const auto* args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) { result->Error("BAD_ARGS", "createComposition expects a map"); return; }
    if (!engine_) { result->Error("CREATE_COMPOSITION_FAILED", "missing engine instance"); return; }

    EngineCompositionCreateParams params{};
    std::string parse_error;
    if (!ParseCompositionCreateParams(*args, "createComposition", &params, &parse_error)) {
      result->Error("BAD_ARGS", parse_error);
      return;
    }

    EngineStatus status = ENGINE_STATUS_OK;
    uint32_t composition_id = 0u;
    try {
      RunEngineTaskSync([this, &params, &status, &composition_id]() {
        status = engine_
            ? engine_create_composition(engine_, &params, &composition_id)
            : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception& e) {
      result->Error("CREATE_COMPOSITION_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      const auto detail = ReadEngineLastError();
      const auto fallback =
          std::string("engine_create_composition failed: ") +
          EngineStatusMessage(status);
      result->Error(
          "CREATE_COMPOSITION_FAILED",
          detail.empty() ? fallback : detail);
      return;
    }
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("compositionId"),
         flutter::EncodableValue(static_cast<int64_t>(composition_id))},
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
      const auto detail = ReadEngineLastError();
      const auto fallback =
          std::string("engine_update_composition_settings failed: ") +
          EngineStatusMessage(status);
      result->Error(
          "UPDATE_COMPOSITION_SETTINGS_FAILED",
          detail.empty() ? fallback : detail);
      return;
    }
    result->Success(flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK)));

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
    try {
      RunEngineTaskSync([this, composition_id, &status]() {
        status = engine_
            ? engine_set_default_composition(engine_, composition_id)
            : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception& e) {
      result->Error("SET_DEFAULT_COMPOSITION_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      const auto detail = ReadEngineLastError();
      const auto fallback =
          std::string("engine_set_default_composition failed: ") +
          EngineStatusMessage(status);
      result->Error(
          "SET_DEFAULT_COMPOSITION_FAILED",
          detail.empty() ? fallback : detail);
      return;
    }
    result->Success(flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK)));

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
      const auto detail = ReadEngineLastError();
      const auto fallback =
          std::string("engine_create_raster_layer failed: ") +
          EngineStatusMessage(status);
      result->Error(
          "CREATE_RASTER_LAYER_FAILED",
          detail.empty() ? fallback : detail);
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
      const auto detail = ReadEngineLastError();
      const auto fallback =
          std::string("engine_create_composition_layer failed: ") +
          EngineStatusMessage(status);
      result->Error(
          "CREATE_COMPOSITION_LAYER_FAILED",
          detail.empty() ? fallback : detail);
      return;
    }
    result->Success(flutter::EncodableValue(flutter::EncodableMap{
        {flutter::EncodableValue("statusCode"),
         flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK))},
        {flutter::EncodableValue("layerId"),
         flutter::EncodableValue(static_cast<int64_t>(layer_id))},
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
    try {
      RunEngineTaskSync([this, composition_id, &status]() {
        status = engine_
            ? engine_set_active_composition(engine_, composition_id)
            : ENGINE_STATUS_INVALID_HANDLE;
      });
    } catch (const std::exception& e) {
      result->Error("SET_ACTIVE_COMPOSITION_FAILED", e.what());
      return;
    }
    if (status != ENGINE_STATUS_OK) {
      const auto detail = ReadEngineLastError();
      const auto fallback =
          std::string("engine_set_active_composition failed: ") +
          EngineStatusMessage(status);
      result->Error(
          "SET_ACTIVE_COMPOSITION_FAILED",
          detail.empty() ? fallback : detail);
      return;
    }
    result->Success(flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK)));

  } else if (name == "setActiveLayer") {
    const auto* args = std::get_if<flutter::EncodableMap>(call.arguments());
    if (!args) { result->Error("BAD_ARGS", "setActiveLayer expects a map"); return; }
    if (!engine_) { result->Error("SET_ACTIVE_LAYER_FAILED", "missing engine instance"); return; }

    uint32_t composition_id = 0u;
    uint32_t layer_id = 0u;
    std::string parse_error;
    if (!ReadRequiredUint32(*args, "compositionId", "setActiveLayer", &composition_id, &parse_error) ||
        !ReadRequiredUint32(*args, "layerId", "setActiveLayer", &layer_id, &parse_error)) {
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
      const auto detail = ReadEngineLastError();
      const auto fallback =
          std::string("engine_set_active_layer failed: ") +
          EngineStatusMessage(status);
      result->Error(
          "SET_ACTIVE_LAYER_FAILED",
          detail.empty() ? fallback : detail);
      return;
    }
    result->Success(flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK)));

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
      const auto detail = ReadEngineLastError();
      const auto fallback =
          std::string("engine_get_project_snapshot failed: ") +
          EngineStatusMessage(status);
      result->Error(
          "PROJECT_SNAPSHOT_FAILED",
          detail.empty() ? fallback : detail);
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
      const auto detail = ReadEngineLastError();
      const auto fallback =
          std::string("engine_save failed: ") + EngineStatusMessage(status);
      result->Error(
          "SAVE_FAILED",
          detail.empty() ? fallback : detail);
      return;
    }
    result->Success(flutter::EncodableValue(static_cast<int>(ENGINE_STATUS_OK)));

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

    EngineProjectCreateParams settings = engine_project_create_params_defaults_v1();
    EngineProjectSnapshot snapshot = engine_project_snapshot_defaults_v1();
    std::vector<EngineCompositionSummary> compositions;
    EngineStatus status = ENGINE_STATUS_OK;
    try {
      RunEngineTaskSync([this, path, &status, &settings, &snapshot, &compositions]() {
        if (engine_) {
          status = engine_load(engine_, path.c_str());
          if (status == ENGINE_STATUS_OK) {
            settings = engine_project_create_params_defaults_v1();
            status = engine_get_project_settings(engine_, &settings);
          }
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
      const auto detail = ReadEngineLastError();
      const auto fallback =
          std::string("engine_load failed: ") + EngineStatusMessage(status);
      result->Error(
          "LOAD_FAILED",
          detail.empty() ? fallback : detail);
      return;
    }
    result->Success(flutter::EncodableValue(
        LifecycleProjectResult(settings, snapshot, compositions)));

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
