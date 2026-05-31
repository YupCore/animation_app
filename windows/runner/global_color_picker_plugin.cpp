#include "global_color_picker_plugin.h"

#include <flutter/method_result_functions.h>
#include <flutter/standard_method_codec.h>

namespace {

std::mutex g_active_plugin_mutex;
GlobalColorPickerPlugin* g_active_plugin = nullptr;

bool IsPickerCancelKey(DWORD vk_code) {
  return vk_code == VK_ESCAPE;
}

}  // namespace

void GlobalColorPickerPlugin::RegisterWithRegistrar(
    flutter::PluginRegistrarWindows* registrar) {
  auto plugin = std::make_unique<GlobalColorPickerPlugin>(registrar);
  registrar->AddPlugin(std::move(plugin));
}

GlobalColorPickerPlugin::GlobalColorPickerPlugin(
    flutter::PluginRegistrarWindows* registrar)
    : registrar_(registrar) {
  if (flutter::FlutterView* view = registrar->GetView()) {
    completion_hwnd_ = GetAncestor(view->GetNativeWindow(), GA_ROOT);
    if (!completion_hwnd_) {
      completion_hwnd_ = view->GetNativeWindow();
    }
  }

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
  StopPickerThread();
  SetActivePlugin(nullptr);
  if (registrar_ && window_proc_id_ != -1) {
    registrar_->UnregisterTopLevelWindowProcDelegate(window_proc_id_);
  }
  channel_ = nullptr;
}

void GlobalColorPickerPlugin::HandleMethodCall(
    const flutter::MethodCall<flutter::EncodableValue>& call,
    std::unique_ptr<flutter::MethodResult<flutter::EncodableValue>> result) {
  if (call.method_name() == "isGlobalColorPickerActive") {
    result->Success(flutter::EncodableValue(IsPickerActive()));
    return;
  }

  if (call.method_name() == "cancelGlobalColorPick") {
    result->Success(flutter::EncodableValue(CancelPicker()));
    return;
  }

  if (call.method_name() != "pickGlobalColor") {
    result->NotImplemented();
    return;
  }

  {
    std::lock_guard<std::mutex> lock(state_mutex_);
    if (picker_active_ || pending_result_) {
      result->Error("PICKER_BUSY", "A global color picker is already active.");
      return;
    }
    if (!completion_hwnd_) {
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
  CompletePendingResult();
  return 0;
}

void GlobalColorPickerPlugin::StartPicker() {
  picker_thread_ = std::thread([this]() { PickerThreadMain(); });
}

void GlobalColorPickerPlugin::PickerThreadMain() {
  picker_thread_id_ = GetCurrentThreadId();
  SetActivePlugin(this);
  MSG bootstrap_message;
  PeekMessageW(&bootstrap_message, nullptr, WM_USER, WM_USER, PM_NOREMOVE);

  HHOOK mouse_hook = SetWindowsHookExW(
      WH_MOUSE_LL,
      &GlobalColorPickerPlugin::MouseHookProc,
      GetModuleHandleW(nullptr),
      0);
  HHOOK keyboard_hook = SetWindowsHookExW(
      WH_KEYBOARD_LL,
      &GlobalColorPickerPlugin::KeyboardHookProc,
      GetModuleHandleW(nullptr),
      0);

  if (!mouse_hook || !keyboard_hook) {
    if (mouse_hook) {
      UnhookWindowsHookEx(mouse_hook);
    }
    if (keyboard_hook) {
      UnhookWindowsHookEx(keyboard_hook);
    }
    CompleteFromWorker(
        CompletionKind::error,
        0,
        "PICKER_FAILED",
        "Global color picker failed to install Win32 hooks.");
    SetActivePlugin(nullptr);
    picker_thread_id_ = 0;
    return;
  }

  MSG message;
  while (GetMessageW(&message, nullptr, 0, 0) > 0) {
    TranslateMessage(&message);
    DispatchMessageW(&message);
  }

  UnhookWindowsHookEx(mouse_hook);
  UnhookWindowsHookEx(keyboard_hook);

  bool needs_unexpected_completion = false;
  {
    std::lock_guard<std::mutex> lock(state_mutex_);
    needs_unexpected_completion =
        picker_active_ && pending_result_ && !completion_ready_;
  }
  if (needs_unexpected_completion) {
    CompleteFromWorker(
        CompletionKind::error,
        0,
        "PICKER_FAILED",
        "Global color picker thread ended before a color was selected.");
  }

  SetActivePlugin(nullptr);
  picker_thread_id_ = 0;
}

void GlobalColorPickerPlugin::StopPickerThread() {
  const DWORD thread_id = picker_thread_id_.load();
  if (thread_id != 0) {
    PostThreadMessageW(thread_id, WM_QUIT, 0, 0);
  }
  if (picker_thread_.joinable()) {
    picker_thread_.join();
  }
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
      return false;
    }
    if (!completion_ready_) {
      completion_kind_ = CompletionKind::cancelled;
      completion_argb_ = 0;
      completion_error_code_.clear();
      completion_error_message_.clear();
      completion_ready_ = true;
      should_post = true;
    }
  }

  const DWORD thread_id = picker_thread_id_.load();
  if (thread_id != 0) {
    PostThreadMessageW(thread_id, WM_QUIT, 0, 0);
  }
  if (should_post && completion_hwnd_) {
    PostMessageW(completion_hwnd_, kCompleteMessage, 0, 0);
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
    if (!completion_ready_) {
      completion_kind_ = kind;
      completion_argb_ = argb;
      completion_error_code_ = std::move(error_code);
      completion_error_message_ = std::move(error_message);
      completion_ready_ = true;
      should_post = true;
    }
  }

  if (should_post && completion_hwnd_) {
    PostMessageW(completion_hwnd_, kCompleteMessage, 0, 0);
  }

  const DWORD thread_id = picker_thread_id_.load();
  if (thread_id != 0) {
    PostThreadMessageW(thread_id, WM_QUIT, 0, 0);
  }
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
  }

  StopPickerThread();

  if (!result) {
    return;
  }

  switch (kind) {
    case CompletionKind::success:
      result->Success(flutter::EncodableValue(argb));
      return;
    case CompletionKind::cancelled:
      result->Success(flutter::EncodableValue());
      return;
    case CompletionKind::error:
      result->Error(error_code, error_message);
      return;
    case CompletionKind::none:
      result->Error("PICKER_FAILED", "Global color picker ended unexpectedly.");
      return;
  }
}

int64_t GlobalColorPickerPlugin::SampleScreenArgb(POINT point) const {
  HDC screen_dc = GetDC(nullptr);
  if (!screen_dc) {
    return -1;
  }
  const COLORREF color = GetPixel(screen_dc, point.x, point.y);
  ReleaseDC(nullptr, screen_dc);
  if (color == CLR_INVALID) {
    return -1;
  }
  const int64_t red = GetRValue(color);
  const int64_t green = GetGValue(color);
  const int64_t blue = GetBValue(color);
  return 0xFF000000ll | (red << 16) | (green << 8) | blue;
}

LRESULT CALLBACK GlobalColorPickerPlugin::MouseHookProc(
    int code,
    WPARAM wparam,
    LPARAM lparam) {
  if (code == HC_ACTION &&
      (wparam == WM_LBUTTONDOWN || wparam == WM_RBUTTONDOWN)) {
    GlobalColorPickerPlugin* plugin = ActivePlugin();
    if (!plugin) {
      return CallNextHookEx(nullptr, code, wparam, lparam);
    }

    if (wparam == WM_RBUTTONDOWN) {
      plugin->CompleteFromWorker(CompletionKind::cancelled, 0, "", "");
      return 1;
    }

    const auto* event =
        reinterpret_cast<const MSLLHOOKSTRUCT*>(lparam);
    const int64_t argb = plugin->SampleScreenArgb(event->pt);
    if (argb < 0) {
      plugin->CompleteFromWorker(
          CompletionKind::error,
          0,
          "PICKER_FAILED",
          "Global color picker failed to read the selected screen pixel.");
    } else {
      plugin->CompleteFromWorker(CompletionKind::success, argb, "", "");
    }
    return 1;
  }
  return CallNextHookEx(nullptr, code, wparam, lparam);
}

LRESULT CALLBACK GlobalColorPickerPlugin::KeyboardHookProc(
    int code,
    WPARAM wparam,
    LPARAM lparam) {
  if (code == HC_ACTION &&
      (wparam == WM_KEYDOWN || wparam == WM_SYSKEYDOWN)) {
    const auto* event =
        reinterpret_cast<const KBDLLHOOKSTRUCT*>(lparam);
    if (IsPickerCancelKey(event->vkCode)) {
      GlobalColorPickerPlugin* plugin = ActivePlugin();
      if (plugin) {
        plugin->CompleteFromWorker(CompletionKind::cancelled, 0, "", "");
        return 1;
      }
    }
  }
  return CallNextHookEx(nullptr, code, wparam, lparam);
}

GlobalColorPickerPlugin* GlobalColorPickerPlugin::ActivePlugin() {
  std::lock_guard<std::mutex> lock(g_active_plugin_mutex);
  return g_active_plugin;
}

void GlobalColorPickerPlugin::SetActivePlugin(
    GlobalColorPickerPlugin* plugin) {
  std::lock_guard<std::mutex> lock(g_active_plugin_mutex);
  g_active_plugin = plugin;
}
