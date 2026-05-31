#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <flutter/encodable_value.h>
#include <flutter/method_channel.h>
#include <flutter/plugin_registrar_windows.h>

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

class GlobalColorPickerPlugin : public flutter::Plugin {
 public:
  static void RegisterWithRegistrar(flutter::PluginRegistrarWindows* registrar);

  explicit GlobalColorPickerPlugin(
      flutter::PluginRegistrarWindows* registrar);
  ~GlobalColorPickerPlugin() override;

  GlobalColorPickerPlugin(const GlobalColorPickerPlugin&) = delete;
  GlobalColorPickerPlugin& operator=(const GlobalColorPickerPlugin&) = delete;

 private:
  enum class CompletionKind {
    none,
    success,
    cancelled,
    error,
  };

  static constexpr UINT kCompleteMessage = WM_APP + 0x375;

  void HandleMethodCall(
      const flutter::MethodCall<flutter::EncodableValue>& call,
      std::unique_ptr<flutter::MethodResult<flutter::EncodableValue>> result);
  std::optional<LRESULT> HandleWindowProc(
      HWND hwnd,
      UINT message,
      WPARAM wparam,
      LPARAM lparam);

  void StartPicker();
  void PickerThreadMain();
  void StopPickerThread();
  bool IsPickerActive();
  bool CancelPicker();
  void CompleteFromWorker(CompletionKind kind,
                          int64_t argb,
                          std::string error_code,
                          std::string error_message);
  void CompletePendingResult();
  int64_t SampleScreenArgb(POINT point) const;

  static LRESULT CALLBACK MouseHookProc(int code, WPARAM wparam, LPARAM lparam);
  static LRESULT CALLBACK KeyboardHookProc(int code,
                                           WPARAM wparam,
                                           LPARAM lparam);
  static GlobalColorPickerPlugin* ActivePlugin();
  static void SetActivePlugin(GlobalColorPickerPlugin* plugin);

  flutter::PluginRegistrarWindows* registrar_ = nullptr;
  std::unique_ptr<flutter::MethodChannel<flutter::EncodableValue>> channel_;
  int window_proc_id_ = -1;
  HWND completion_hwnd_ = nullptr;

  std::mutex state_mutex_;
  bool picker_active_ = false;
  bool completion_ready_ = false;
  CompletionKind completion_kind_ = CompletionKind::none;
  int64_t completion_argb_ = 0;
  std::string completion_error_code_;
  std::string completion_error_message_;
  std::unique_ptr<flutter::MethodResult<flutter::EncodableValue>>
      pending_result_;

  std::thread picker_thread_;
  std::atomic<DWORD> picker_thread_id_{0};
};
