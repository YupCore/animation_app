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
#include <vector>

class GlobalColorPickerPlugin : public flutter::Plugin {
public:
  static void RegisterWithRegistrar(flutter::PluginRegistrarWindows *registrar);

  explicit GlobalColorPickerPlugin(flutter::PluginRegistrarWindows *registrar);
  ~GlobalColorPickerPlugin() override;

  GlobalColorPickerPlugin(const GlobalColorPickerPlugin &) = delete;
  GlobalColorPickerPlugin &operator=(const GlobalColorPickerPlugin &) = delete;

private:
  enum class CompletionKind {
    none,
    success,
    cancelled,
    error,
  };
  struct ScreenSamplePatch {
    int width = 0;
    int height = 0;
    std::vector<uint32_t> bgra_top_down;
    uint32_t center_argb = 0;
  };
  struct PickerOverlayState {
    HWND hwnd = nullptr;
    SIZE size_px{};
    bool visible = false;
    HDC text_dc = nullptr;
    HFONT text_font = nullptr;
    HGDIOBJ previous_text_font = nullptr;
  };

  static constexpr UINT kCompleteMessage = WM_APP + 0x375;

  void HandleMethodCall(
      const flutter::MethodCall<flutter::EncodableValue> &call,
      std::unique_ptr<flutter::MethodResult<flutter::EncodableValue>> result);
  std::optional<LRESULT> HandleWindowProc(HWND hwnd, UINT message,
                                          WPARAM wparam, LPARAM lparam);

  void StartPicker();
  void PickerThreadMain();
  void StopPickerThread();
  void WakePickerThread();
  void WaitForPickerInterval(DWORD timeout_ms) const;
  void MarkPickerProgress();
  void HideOverlayWindowFromHostIfStalled(const char *reason, bool force);
  bool CreateOverlayWindow();
  void DestroyOverlayWindow();
  void HideOverlayWindow();
  bool UpdateOverlayAtCursor(POINT cursor_screen_px);
  std::optional<ScreenSamplePatch> CaptureSamplePatch(
      POINT center_screen_px) const;
  POINT ChooseOverlayTopLeft(POINT cursor_screen_px,
                             SIZE overlay_size_px) const;
  bool RenderOverlayBitmap(const ScreenSamplePatch &patch,
                           HBITMAP *bitmap_out) const;
  bool PresentOverlayBitmap(HBITMAP bitmap, POINT top_left, SIZE size);
  HWND RefreshCompletionWindow();
  HWND ResolvePostTarget() const;
  bool PostCompletionMessage(const char *reason);
  bool IsPickerActive();
  bool CancelPicker();
  void CompleteFromWorker(CompletionKind kind, int64_t argb,
                          std::string error_code, std::string error_message);
  void CompletePendingResult();
  int64_t SampleScreenArgb(POINT point) const;

  flutter::PluginRegistrarWindows *registrar_ = nullptr;
  std::unique_ptr<flutter::MethodChannel<flutter::EncodableValue>> channel_;
  int window_proc_id_ = -1;
  HWND completion_hwnd_ = nullptr;
  HWND flutter_view_hwnd_ = nullptr;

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
  std::atomic<bool> picker_cancel_requested_{false};
  HANDLE picker_wake_event_ = nullptr;
  std::atomic<ULONGLONG> picker_last_progress_tick_{0};
  std::atomic<HWND> overlay_hwnd_atomic_{nullptr};
  std::atomic<bool> overlay_visible_atomic_{false};
  PickerOverlayState overlay_state_;
};
