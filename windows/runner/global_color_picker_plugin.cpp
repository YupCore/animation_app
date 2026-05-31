#include "global_color_picker_plugin.h"

#include <flutter/method_result_functions.h>
#include <flutter/standard_method_codec.h>

#include <cstdarg>
#include <cstdio>
#include <cstdlib>

#include "platform/log.h"

namespace {

bool EnvEnabled(const char* name) {
  char* env_value = nullptr;
  size_t env_len = 0;
  const errno_t status = _dupenv_s(&env_value, &env_len, name);
  if (status != 0 || env_value == nullptr) {
    return false;
  }
  const bool enabled = AnimationAPP::envTruthy(env_value);
  std::free(env_value);
  return enabled;
}

bool ColorPickerDebugEnabled() {
  static const bool enabled =
      EnvEnabled("ANIMATIONAPP_INPUT_DEBUG") ||
      EnvEnabled("ANIMATIONAPP_UNDO_DEBUG");
  return enabled;
}

void ColorPickerDebugLog(const char* fmt, ...) {
  if (!ColorPickerDebugEnabled()) {
    return;
  }

  char message[2048];
  va_list args;
  va_start(args, fmt);
  vsnprintf(message, sizeof(message), fmt, args);
  va_end(args);

  ENGINE_LOG_BRIDGE("[global_color_picker.native] %s", message);
}

}  // namespace

void GlobalColorPickerPlugin::RegisterWithRegistrar(
    flutter::PluginRegistrarWindows* registrar) {
  auto plugin = std::make_unique<GlobalColorPickerPlugin>(registrar);
  registrar->AddPlugin(std::move(plugin));
}

const char* GlobalColorPickerPlugin::CompletionKindName(CompletionKind kind) {
  switch (kind) {
    case CompletionKind::none:
      return "none";
    case CompletionKind::success:
      return "success";
    case CompletionKind::cancelled:
      return "cancelled";
    case CompletionKind::error:
      return "error";
  }
  return "unknown";
}

GlobalColorPickerPlugin::GlobalColorPickerPlugin(
    flutter::PluginRegistrarWindows* registrar)
    : registrar_(registrar) {
  RefreshCompletionWindow();
  ColorPickerDebugLog(
      "constructed flutter_view_hwnd=%p completion_hwnd=%p registrar=%p",
      reinterpret_cast<void*>(flutter_view_hwnd_),
      reinterpret_cast<void*>(completion_hwnd_),
      reinterpret_cast<void*>(registrar_));

  window_proc_id_ = registrar_->RegisterTopLevelWindowProcDelegate(
      [this](HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
        return HandleWindowProc(hwnd, message, wparam, lparam);
      });

  channel_ = std::make_unique<flutter::MethodChannel<flutter::EncodableValue>>(
      registrar_->messenger(),
      "platform/color_picker",
      &flutter::StandardMethodCodec::GetInstance());
  channel_->SetMethodCallHandler(
      [this](const flutter::MethodCall<flutter::EncodableValue>& call,
             std::unique_ptr<flutter::MethodResult<flutter::EncodableValue>>
                 result) {
        HandleMethodCall(call, std::move(result));
      });
}

GlobalColorPickerPlugin::~GlobalColorPickerPlugin() {
  ColorPickerDebugLog("destructor begin active=%d thread_id=%lu",
                      IsPickerActive() ? 1 : 0,
                      picker_thread_id_.load());
  StopPickerThread();
  if (registrar_ && window_proc_id_ != -1) {
    registrar_->UnregisterTopLevelWindowProcDelegate(window_proc_id_);
  }
  channel_ = nullptr;
  ColorPickerDebugLog("destructor complete");
}

void GlobalColorPickerPlugin::HandleMethodCall(
    const flutter::MethodCall<flutter::EncodableValue>& call,
    std::unique_ptr<flutter::MethodResult<flutter::EncodableValue>> result) {
  ColorPickerDebugLog("method call name=%s", call.method_name().c_str());
  RefreshCompletionWindow();
  if (call.method_name() == "isGlobalColorPickerActive") {
    const bool active = IsPickerActive();
    ColorPickerDebugLog("status active=%d", active ? 1 : 0);
    result->Success(flutter::EncodableValue(active));
    return;
  }

  if (call.method_name() == "cancelGlobalColorPick") {
    const bool cancelled = CancelPicker();
    ColorPickerDebugLog("cancel method result=%d", cancelled ? 1 : 0);
    result->Success(flutter::EncodableValue(cancelled));
    return;
  }

  if (call.method_name() != "pickGlobalColor") {
    result->NotImplemented();
    return;
  }

  {
    std::lock_guard<std::mutex> lock(state_mutex_);
    if (picker_active_ || pending_result_) {
      ColorPickerDebugLog(
          "pick rejected busy picker_active=%d pending_result=%d",
          picker_active_ ? 1 : 0,
          pending_result_ ? 1 : 0);
      result->Error("PICKER_BUSY", "A global color picker is already active.");
      return;
    }
    if (!completion_hwnd_ || !IsWindow(completion_hwnd_)) {
      ColorPickerDebugLog("pick rejected unavailable no completion_hwnd");
      result->Error(
          "PICKER_UNAVAILABLE",
          "Global color picker could not find the Flutter host window.");
      return;
    }
    picker_active_ = true;
    completion_ready_ = false;
    completion_kind_ = CompletionKind::none;
    completion_argb_ = 0;
    completion_error_code_.clear();
    completion_error_message_.clear();
    pending_result_ = std::move(result);
  }

  ColorPickerDebugLog("pick accepted; starting picker thread hwnd=%p",
                      reinterpret_cast<void*>(completion_hwnd_));
  StartPicker();
}

std::optional<LRESULT> GlobalColorPickerPlugin::HandleWindowProc(
    HWND hwnd,
    UINT message,
    WPARAM wparam,
    LPARAM lparam) {
  if (message != kCompleteMessage) {
    return std::nullopt;
  }
  ColorPickerDebugLog(
      "window proc complete message hwnd=%p wparam=%llu lparam=%lld",
      reinterpret_cast<void*>(hwnd),
      static_cast<unsigned long long>(wparam),
      static_cast<long long>(lparam));
  CompletePendingResult();
  return 0;
}

void GlobalColorPickerPlugin::StartPicker() {
  picker_cancel_requested_.store(false);
  ColorPickerDebugLog("StartPicker creating worker thread");
  picker_thread_ = std::thread([this]() { PickerThreadMain(); });
}

void GlobalColorPickerPlugin::PickerThreadMain() {
  picker_thread_id_ = GetCurrentThreadId();
  ColorPickerDebugLog("worker start thread_id=%lu", picker_thread_id_.load());

  ColorPickerDebugLog("worker waiting for initiating mouse buttons to release");
  while (!picker_cancel_requested_.load()) {
    const SHORT left_state = GetAsyncKeyState(VK_LBUTTON);
    const SHORT right_state = GetAsyncKeyState(VK_RBUTTON);
    if ((left_state & 0x8000) == 0 && (right_state & 0x8000) == 0) {
      ColorPickerDebugLog(
          "worker armed left_state=0x%x right_state=0x%x",
          static_cast<unsigned int>(left_state),
          static_cast<unsigned int>(right_state));
      break;
    }
    Sleep(8);
  }

  ColorPickerDebugLog("worker polling for pick/cancel");
  while (!picker_cancel_requested_.load()) {
    if ((GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0 ||
        (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0) {
      ColorPickerDebugLog("worker detected cancel key/button");
      CompleteFromWorker(CompletionKind::cancelled, 0, "", "");
      break;
    }

    if ((GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0) {
      POINT point{};
      if (!GetCursorPos(&point)) {
        ColorPickerDebugLog("worker GetCursorPos failed error=%lu",
                            GetLastError());
        CompleteFromWorker(
            CompletionKind::error,
            0,
            "PICKER_FAILED",
            "Global color picker failed to read the cursor position.");
        break;
      }

      const int64_t argb = SampleScreenArgb(point);
      ColorPickerDebugLog(
          "worker left click point=(%ld,%ld) sample_argb=0x%08llx",
          point.x,
          point.y,
          static_cast<unsigned long long>(argb));
      if (argb < 0) {
        CompleteFromWorker(
            CompletionKind::error,
            0,
            "PICKER_FAILED",
            "Global color picker failed to read the selected screen pixel.");
      } else {
        CompleteFromWorker(CompletionKind::success, argb, "", "");
      }
      break;
    }

    Sleep(8);
  }

  bool needs_unexpected_completion = false;
  {
    std::lock_guard<std::mutex> lock(state_mutex_);
    needs_unexpected_completion =
        picker_active_ && pending_result_ && !completion_ready_;
    ColorPickerDebugLog(
        "worker exit state picker_active=%d pending_result=%d completion_ready=%d cancel_requested=%d",
        picker_active_ ? 1 : 0,
        pending_result_ ? 1 : 0,
        completion_ready_ ? 1 : 0,
        picker_cancel_requested_.load() ? 1 : 0);
  }
  if (needs_unexpected_completion) {
    ColorPickerDebugLog("worker completing unexpected exit as error");
    CompleteFromWorker(
        CompletionKind::error,
        0,
        "PICKER_FAILED",
        "Global color picker thread ended before a color was selected.");
  }

  picker_thread_id_ = 0;
  ColorPickerDebugLog("worker end");
}

void GlobalColorPickerPlugin::StopPickerThread() {
  picker_cancel_requested_.store(true);
  const DWORD thread_id = picker_thread_id_.load();
  ColorPickerDebugLog("StopPickerThread thread_id=%lu joinable=%d",
                      thread_id,
                      picker_thread_.joinable() ? 1 : 0);
  if (thread_id != 0) {
    PostThreadMessageW(thread_id, WM_QUIT, 0, 0);
  }
  if (picker_thread_.joinable()) {
    picker_thread_.join();
  }
}

HWND GlobalColorPickerPlugin::RefreshCompletionWindow() {
  HWND view_hwnd = nullptr;
  if (registrar_) {
    if (flutter::FlutterView* view = registrar_->GetView()) {
      view_hwnd = view->GetNativeWindow();
    }
  }

  flutter_view_hwnd_ = view_hwnd;
  completion_hwnd_ = ResolvePostTarget();
  ColorPickerDebugLog(
      "RefreshCompletionWindow view_hwnd=%p completion_hwnd=%p",
      reinterpret_cast<void*>(flutter_view_hwnd_),
      reinterpret_cast<void*>(completion_hwnd_));
  return completion_hwnd_;
}

HWND GlobalColorPickerPlugin::ResolvePostTarget() const {
  HWND candidate = flutter_view_hwnd_ ? flutter_view_hwnd_ : completion_hwnd_;
  if (!candidate || !IsWindow(candidate)) {
    return nullptr;
  }

  HWND root = GetAncestor(candidate, GA_ROOT);
  if (root && IsWindow(root)) {
    return root;
  }
  return candidate;
}

bool GlobalColorPickerPlugin::PostCompletionMessage(const char* reason) {
  HWND target = ResolvePostTarget();
  if (!target) {
    ColorPickerDebugLog("PostCompletionMessage reason=%s no valid target",
                        reason ? reason : "<null>");
    return false;
  }

  const BOOL posted = PostMessageW(target, kCompleteMessage, 0, 0);
  ColorPickerDebugLog(
      "PostCompletionMessage reason=%s target=%p posted=%d error=%lu view=%p cached_completion=%p",
      reason ? reason : "<null>",
      reinterpret_cast<void*>(target),
      posted ? 1 : 0,
      posted ? 0 : GetLastError(),
      reinterpret_cast<void*>(flutter_view_hwnd_),
      reinterpret_cast<void*>(completion_hwnd_));
  return posted != 0;
}

bool GlobalColorPickerPlugin::IsPickerActive() {
  std::lock_guard<std::mutex> lock(state_mutex_);
  return picker_active_ || pending_result_ != nullptr;
}

bool GlobalColorPickerPlugin::CancelPicker() {
  bool should_post = false;
  {
    std::lock_guard<std::mutex> lock(state_mutex_);
    if (!picker_active_ || !pending_result_) {
      ColorPickerDebugLog(
          "CancelPicker ignored picker_active=%d pending_result=%d",
          picker_active_ ? 1 : 0,
          pending_result_ ? 1 : 0);
      return false;
    }
    if (!completion_ready_) {
      completion_kind_ = CompletionKind::cancelled;
      completion_argb_ = 0;
      completion_error_code_.clear();
      completion_error_message_.clear();
      completion_ready_ = true;
      should_post = true;
    } else {
      should_post = true;
    }
    ColorPickerDebugLog("CancelPicker marked completion should_post=%d",
                        should_post ? 1 : 0);
  }

  const DWORD thread_id = picker_thread_id_.load();
  picker_cancel_requested_.store(true);
  if (thread_id != 0) {
    PostThreadMessageW(thread_id, WM_QUIT, 0, 0);
  }
  if (should_post) {
    PostCompletionMessage("cancel");
  }
  return true;
}

void GlobalColorPickerPlugin::CompleteFromWorker(
    CompletionKind kind,
    int64_t argb,
    std::string error_code,
    std::string error_message) {
  bool should_post = false;
  {
    std::lock_guard<std::mutex> lock(state_mutex_);
    ColorPickerDebugLog(
        "CompleteFromWorker request kind=%s argb=0x%08llx completion_ready=%d pending_result=%d",
        CompletionKindName(kind),
        static_cast<unsigned long long>(argb),
        completion_ready_ ? 1 : 0,
        pending_result_ ? 1 : 0);
    if (!completion_ready_) {
      completion_kind_ = kind;
      completion_argb_ = argb;
      completion_error_code_ = std::move(error_code);
      completion_error_message_ = std::move(error_message);
      completion_ready_ = true;
      should_post = true;
    }
  }

  if (should_post) {
    PostCompletionMessage("worker");
  } else {
    ColorPickerDebugLog(
        "CompleteFromWorker did not post should_post=%d hwnd=%p",
        should_post ? 1 : 0,
        reinterpret_cast<void*>(completion_hwnd_));
  }

  picker_cancel_requested_.store(true);
}

void GlobalColorPickerPlugin::CompletePendingResult() {
  std::unique_ptr<flutter::MethodResult<flutter::EncodableValue>> result;
  CompletionKind kind = CompletionKind::none;
  int64_t argb = 0;
  std::string error_code;
  std::string error_message;
  {
    std::lock_guard<std::mutex> lock(state_mutex_);
    if (!completion_ready_) {
      ColorPickerDebugLog("CompletePendingResult ignored completion not ready");
      return;
    }
    result = std::move(pending_result_);
    kind = completion_kind_;
    argb = completion_argb_;
    error_code = completion_error_code_;
    error_message = completion_error_message_;
    completion_ready_ = false;
    completion_kind_ = CompletionKind::none;
    picker_active_ = false;
    ColorPickerDebugLog(
        "CompletePendingResult moved result kind=%s argb=0x%08llx pending_after=%d",
        CompletionKindName(kind),
        static_cast<unsigned long long>(argb),
        pending_result_ ? 1 : 0);
  }

  StopPickerThread();

  if (!result) {
    ColorPickerDebugLog("CompletePendingResult no pending MethodResult");
    return;
  }

  switch (kind) {
    case CompletionKind::success:
      ColorPickerDebugLog("CompletePendingResult success returned to Dart");
      result->Success(flutter::EncodableValue(argb));
      return;
    case CompletionKind::cancelled:
      ColorPickerDebugLog("CompletePendingResult cancel returned to Dart");
      result->Success(flutter::EncodableValue());
      return;
    case CompletionKind::error:
      ColorPickerDebugLog("CompletePendingResult error returned to Dart code=%s message=%s",
                          error_code.c_str(),
                          error_message.c_str());
      result->Error(error_code, error_message);
      return;
    case CompletionKind::none:
      ColorPickerDebugLog("CompletePendingResult none returned as failure");
      result->Error("PICKER_FAILED", "Global color picker ended unexpectedly.");
      return;
  }
}

int64_t GlobalColorPickerPlugin::SampleScreenArgb(POINT point) const {
  HDC screen_dc = GetDC(nullptr);
  if (!screen_dc) {
    ColorPickerDebugLog("SampleScreenArgb GetDC failed point=(%ld,%ld)",
                        point.x,
                        point.y);
    return -1;
  }
  const COLORREF color = GetPixel(screen_dc, point.x, point.y);
  ReleaseDC(nullptr, screen_dc);
  if (color == CLR_INVALID) {
    ColorPickerDebugLog("SampleScreenArgb GetPixel failed point=(%ld,%ld)",
                        point.x,
                        point.y);
    return -1;
  }
  const int64_t red = GetRValue(color);
  const int64_t green = GetGValue(color);
  const int64_t blue = GetBValue(color);
  const int64_t argb = 0xFF000000ll | (red << 16) | (green << 8) | blue;
  ColorPickerDebugLog(
      "SampleScreenArgb point=(%ld,%ld) colorref=0x%08lx argb=0x%08llx",
      point.x,
      point.y,
      static_cast<unsigned long>(color),
      static_cast<unsigned long long>(argb));
  return argb;
}
