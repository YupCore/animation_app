#include "global_color_picker_plugin.h"

#include <flutter/method_result_functions.h>
#include <flutter/standard_method_codec.h>

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cwchar>

#include "platform/log.h"

namespace {

constexpr const wchar_t kOverlayClassName[] =
    L"ANIMATIONAPP_GLOBAL_COLOR_PICKER_OVERLAY";
constexpr int kOverlayGapPx = 18;
constexpr int kOverlayWidthPx = 132;
constexpr int kOverlayHeightPx = 156;
constexpr int kOverlayCircleDiameterPx = 108;
constexpr int kOverlayCircleRadiusPx = kOverlayCircleDiameterPx / 2;
constexpr int kOverlayCircleLeftPx =
    (kOverlayWidthPx - kOverlayCircleDiameterPx) / 2;
constexpr int kOverlayCircleTopPx = 10;
constexpr int kOverlayCircleCellSizePx = 6;
constexpr int kOverlayCircleGridThicknessPx = 1;
constexpr int kOverlaySwatchTopPx = 126;
constexpr int kOverlaySwatchHeightPx = 22;
constexpr int kOverlaySwatchLeftPx = 16;
constexpr int kOverlaySwatchWidthPx = 28;
constexpr int kOverlayLabelLeftPx = 50;
constexpr int kOverlayLabelWidthPx = 74;
constexpr int kSamplePatchSizePx = 17;
constexpr DWORD kPickerPollIntervalMs = 8;
constexpr ULONGLONG kOverlayFrameIntervalMs = 16;
constexpr ULONGLONG kPickerStallHideThresholdMs = 250;
constexpr uint32_t kOverlayShadowArgb = 0x46101010u;
constexpr uint32_t kOverlayRimOuterArgb = 0xFFF6F1E8u;
constexpr uint32_t kOverlayRimInnerArgb = 0xFF232323u;
constexpr uint32_t kOverlayGridArgb = 0x36111111u;
constexpr uint32_t kOverlayCenterMarkerArgb = 0xFFF8F4EEu;
constexpr uint32_t kOverlayCenterAccentArgb = 0xFFFF6A57u;
constexpr uint32_t kOverlaySwatchBorderArgb = 0xFFD9D4CBu;
constexpr uint32_t kOverlayLabelBackgroundArgb = 0xF1181818u;
constexpr uint32_t kOverlayLabelShadowArgb = 0xCC050505u;
constexpr uint32_t kOverlayLabelLightArgb = 0xFFF5F2EBu;

LRESULT CALLBACK OverlayWindowProc(HWND hwnd, UINT message, WPARAM wparam,
                                   LPARAM lparam) {
  return DefWindowProcW(hwnd, message, wparam, lparam);
}

bool EnsureOverlayWindowClassRegistered() {
  static std::once_flag once;
  static bool registered = false;
  std::call_once(once, []() {
    WNDCLASSW window_class{};
    window_class.hCursor = LoadCursor(nullptr, IDC_CROSS);
    window_class.hInstance = GetModuleHandleW(nullptr);
    window_class.lpszClassName = kOverlayClassName;
    window_class.lpfnWndProc = OverlayWindowProc;
    registered = RegisterClassW(&window_class) != 0 ||
                 GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
  });
  return registered;
}

uint32_t PremultiplyArgb(uint32_t argb) {
  const uint32_t alpha = (argb >> 24) & 0xFFu;
  const uint32_t red = (argb >> 16) & 0xFFu;
  const uint32_t green = (argb >> 8) & 0xFFu;
  const uint32_t blue = argb & 0xFFu;
  const uint32_t premultiplied_red = (red * alpha + 127u) / 255u;
  const uint32_t premultiplied_green = (green * alpha + 127u) / 255u;
  const uint32_t premultiplied_blue = (blue * alpha + 127u) / 255u;
  return (alpha << 24) | (premultiplied_red << 16) |
         (premultiplied_green << 8) | premultiplied_blue;
}

uint8_t GetAlpha(uint32_t argb) {
  return static_cast<uint8_t>((argb >> 24) & 0xFFu);
}

uint8_t GetRed(uint32_t argb) {
  return static_cast<uint8_t>((argb >> 16) & 0xFFu);
}

uint8_t GetGreen(uint32_t argb) {
  return static_cast<uint8_t>((argb >> 8) & 0xFFu);
}

uint8_t GetBlue(uint32_t argb) {
  return static_cast<uint8_t>(argb & 0xFFu);
}

void BlendPixelArgb(uint32_t *pixel, uint32_t src_argb) {
  if (!pixel) {
    return;
  }

  const uint32_t src_alpha = GetAlpha(src_argb);
  if (src_alpha == 0) {
    return;
  }
  if (src_alpha == 255) {
    *pixel = PremultiplyArgb(src_argb);
    return;
  }

  const uint32_t src_premult = PremultiplyArgb(src_argb);
  const uint32_t dst = *pixel;
  const uint32_t dst_alpha = (dst >> 24) & 0xFFu;
  const uint32_t inv_alpha = 255u - src_alpha;

  const uint32_t out_alpha = src_alpha + (dst_alpha * inv_alpha + 127u) / 255u;
  const uint32_t out_red =
      ((src_premult >> 16) & 0xFFu) +
      ((((dst >> 16) & 0xFFu) * inv_alpha) + 127u) / 255u;
  const uint32_t out_green =
      ((src_premult >> 8) & 0xFFu) +
      ((((dst >> 8) & 0xFFu) * inv_alpha) + 127u) / 255u;
  const uint32_t out_blue =
      (src_premult & 0xFFu) + (((dst & 0xFFu) * inv_alpha) + 127u) / 255u;
  *pixel = (std::min(out_alpha, 255u) << 24) |
           (std::min(out_red, 255u) << 16) |
           (std::min(out_green, 255u) << 8) | std::min(out_blue, 255u);
}

void BlendRectArgb(uint32_t *pixels, int width, int height, int left, int top,
                   int rect_width, int rect_height, uint32_t argb) {
  if (!pixels || width <= 0 || height <= 0 || rect_width <= 0 ||
      rect_height <= 0) {
    return;
  }
  const int clipped_left = std::max(0, left);
  const int clipped_top = std::max(0, top);
  const int clipped_right = std::min(width, left + rect_width);
  const int clipped_bottom = std::min(height, top + rect_height);
  if (clipped_left >= clipped_right || clipped_top >= clipped_bottom) {
    return;
  }

  for (int y = clipped_top; y < clipped_bottom; ++y) {
    uint32_t *row = pixels + static_cast<size_t>(y) * width;
    for (int x = clipped_left; x < clipped_right; ++x) {
      BlendPixelArgb(row + x, argb);
    }
  }
}

int ClampInt(int value, int min_value, int max_value) {
  if (min_value > max_value) {
    return value;
  }
  return std::max(min_value, std::min(value, max_value));
}

uint32_t OpaqueArgbFromBgra(uint32_t bgra) {
  return 0xFF000000u | (bgra & 0x00FFFFFFu);
}

std::wstring FormatColorHex(uint32_t argb) {
  wchar_t buffer[8];
  swprintf(buffer, std::size(buffer), L"#%02X%02X%02X", GetRed(argb),
           GetGreen(argb), GetBlue(argb));
  return std::wstring(buffer);
}

void DrawTextLabel(HBITMAP bitmap, const std::wstring &label,
                   uint32_t text_argb, HDC text_dc) {
  if (!bitmap || !text_dc) {
    return;
  }
  HGDIOBJ previous_bitmap = SelectObject(text_dc, bitmap);
  SetBkMode(text_dc, TRANSPARENT);

  RECT text_rect{kOverlayLabelLeftPx + 4, kOverlaySwatchTopPx + 1,
                 kOverlayLabelLeftPx + kOverlayLabelWidthPx - 4,
                 kOverlaySwatchTopPx + kOverlaySwatchHeightPx};
  RECT shadow_rect = text_rect;
  OffsetRect(&shadow_rect, 1, 1);
  SetTextColor(text_dc, RGB(GetRed(kOverlayLabelShadowArgb),
                            GetGreen(kOverlayLabelShadowArgb),
                            GetBlue(kOverlayLabelShadowArgb)));
  DrawTextW(text_dc, label.c_str(), -1, &shadow_rect,
            DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

  SetTextColor(text_dc,
               RGB(GetRed(text_argb), GetGreen(text_argb), GetBlue(text_argb)));
  DrawTextW(text_dc, label.c_str(), -1, &text_rect,
            DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

  SelectObject(text_dc, previous_bitmap);
}

bool EnvEnabled(const char *name) {
  char *env_value = nullptr;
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
  static const bool enabled = EnvEnabled("ANIMATIONAPP_INPUT_DEBUG") ||
                              EnvEnabled("ANIMATIONAPP_UNDO_DEBUG");
  return enabled;
}

void ColorPickerDebugLog(const char *fmt, ...) {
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

} // namespace

void GlobalColorPickerPlugin::RegisterWithRegistrar(
    flutter::PluginRegistrarWindows *registrar) {
  auto plugin = std::make_unique<GlobalColorPickerPlugin>(registrar);
  registrar->AddPlugin(std::move(plugin));
}

GlobalColorPickerPlugin::GlobalColorPickerPlugin(
    flutter::PluginRegistrarWindows *registrar)
    : registrar_(registrar) {
  picker_wake_event_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
  if (!picker_wake_event_) {
    ColorPickerDebugLog("CreateEventW failed error=%lu", GetLastError());
  }
  RefreshCompletionWindow();
  MarkPickerProgress();

  window_proc_id_ = registrar_->RegisterTopLevelWindowProcDelegate(
      [this](HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
        return HandleWindowProc(hwnd, message, wparam, lparam);
      });

  channel_ = std::make_unique<flutter::MethodChannel<flutter::EncodableValue>>(
      registrar_->messenger(), "platform/color_picker",
      &flutter::StandardMethodCodec::GetInstance());
  channel_->SetMethodCallHandler(
      [this](const flutter::MethodCall<flutter::EncodableValue> &call,
             std::unique_ptr<flutter::MethodResult<flutter::EncodableValue>>
                 result) { HandleMethodCall(call, std::move(result)); });
}

GlobalColorPickerPlugin::~GlobalColorPickerPlugin() {
  StopPickerThread();
  if (picker_wake_event_) {
    CloseHandle(picker_wake_event_);
    picker_wake_event_ = nullptr;
  }
  if (registrar_ && window_proc_id_ != -1) {
    registrar_->UnregisterTopLevelWindowProcDelegate(window_proc_id_);
  }
  channel_ = nullptr;
  ColorPickerDebugLog("destructor complete");
}

void GlobalColorPickerPlugin::HandleMethodCall(
    const flutter::MethodCall<flutter::EncodableValue> &call,
    std::unique_ptr<flutter::MethodResult<flutter::EncodableValue>> result) {
  RefreshCompletionWindow();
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
      ColorPickerDebugLog(
          "pick rejected busy picker_active=%d pending_result=%d",
          picker_active_ ? 1 : 0, pending_result_ ? 1 : 0);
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

  StartPicker();
}

std::optional<LRESULT>
GlobalColorPickerPlugin::HandleWindowProc(HWND hwnd, UINT message,
                                          WPARAM wparam, LPARAM lparam) {
  if (message != kCompleteMessage) {
    return std::nullopt;
  }
  ColorPickerDebugLog(
      "window proc complete message hwnd=%p wparam=%llu lparam=%lld",
      reinterpret_cast<void *>(hwnd), static_cast<unsigned long long>(wparam),
      static_cast<long long>(lparam));
  CompletePendingResult();
  return 0;
}

void GlobalColorPickerPlugin::StartPicker() {
  picker_cancel_requested_.store(false);
  MarkPickerProgress();
  if (picker_wake_event_ && !ResetEvent(picker_wake_event_)) {
    ColorPickerDebugLog("ResetEvent failed error=%lu", GetLastError());
  }
  picker_thread_ = std::thread([this]() { PickerThreadMain(); });
}

void GlobalColorPickerPlugin::PickerThreadMain() {
  MarkPickerProgress();
  const bool overlay_available = CreateOverlayWindow();
  if (!overlay_available) {
    ColorPickerDebugLog(
        "worker overlay unavailable; continuing without overlay");
  }

  POINT last_overlay_cursor{};
  bool has_last_overlay_cursor = false;
  ULONGLONG last_overlay_tick = 0;

  auto maybe_update_overlay = [&]() {
    if (!overlay_available) {
      return;
    }
    POINT cursor{};
    if (!GetCursorPos(&cursor)) {
      ColorPickerDebugLog("worker overlay cursor read failed error=%lu",
                          GetLastError());
      HideOverlayWindow();
      return;
    }
    const ULONGLONG now = GetTickCount64();
    const bool cursor_changed = !has_last_overlay_cursor ||
                                cursor.x != last_overlay_cursor.x ||
                                cursor.y != last_overlay_cursor.y;
    if (!cursor_changed && now - last_overlay_tick < kOverlayFrameIntervalMs) {
      return;
    }
    if (UpdateOverlayAtCursor(cursor)) {
      MarkPickerProgress();
      last_overlay_cursor = cursor;
      has_last_overlay_cursor = true;
      last_overlay_tick = now;
    } else {
      HideOverlayWindow();
    }
  };

  while (!picker_cancel_requested_.load()) {
    maybe_update_overlay();
    const SHORT left_state = GetAsyncKeyState(VK_LBUTTON);
    const SHORT right_state = GetAsyncKeyState(VK_RBUTTON);
    if ((left_state & 0x8000) == 0 && (right_state & 0x8000) == 0) {
      break;
    }
    WaitForPickerInterval(kPickerPollIntervalMs);
  }

  while (!picker_cancel_requested_.load()) {
    maybe_update_overlay();

    if ((GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0 ||
        (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0) {
      DestroyOverlayWindow();
      CompleteFromWorker(CompletionKind::cancelled, 0, "", "");
      break;
    }

    if ((GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0) {
      POINT point{};
      if (!GetCursorPos(&point)) {
        ColorPickerDebugLog("worker GetCursorPos failed error=%lu",
                            GetLastError());
        DestroyOverlayWindow();
        CompleteFromWorker(
            CompletionKind::error, 0, "PICKER_FAILED",
            "Global color picker failed to read the cursor position.");
        break;
      }

      HideOverlayWindow();
      const int64_t argb = SampleScreenArgb(point);
      if (argb < 0) {
        DestroyOverlayWindow();
        CompleteFromWorker(
            CompletionKind::error, 0, "PICKER_FAILED",
            "Global color picker failed to read the selected screen pixel.");
      } else {
        DestroyOverlayWindow();
        CompleteFromWorker(CompletionKind::success, argb, "", "");
      }
      break;
    }

    WaitForPickerInterval(kPickerPollIntervalMs);
  }

  DestroyOverlayWindow();

  bool needs_unexpected_completion = false;
  {
    std::lock_guard<std::mutex> lock(state_mutex_);
    needs_unexpected_completion =
        picker_active_ && pending_result_ && !completion_ready_;
  }
  if (needs_unexpected_completion) {
    ColorPickerDebugLog("worker completing unexpected exit as error");
    CompleteFromWorker(
        CompletionKind::error, 0, "PICKER_FAILED",
        "Global color picker thread ended before a color was selected.");
  }
}

void GlobalColorPickerPlugin::StopPickerThread() {
  picker_cancel_requested_.store(true);
  WakePickerThread();
  HideOverlayWindowFromHostIfStalled("stop", true);
  if (picker_thread_.joinable()) {
    picker_thread_.join();
  }
}

void GlobalColorPickerPlugin::WakePickerThread() {
  if (picker_wake_event_ && !SetEvent(picker_wake_event_)) {
    ColorPickerDebugLog("SetEvent failed error=%lu", GetLastError());
  }
}

void GlobalColorPickerPlugin::WaitForPickerInterval(DWORD timeout_ms) const {
  if (!picker_wake_event_) {
    Sleep(timeout_ms);
    return;
  }

  const DWORD wait_result = WaitForSingleObject(picker_wake_event_, timeout_ms);
  if (wait_result == WAIT_OBJECT_0) {
    if (!ResetEvent(picker_wake_event_)) {
      ColorPickerDebugLog("ResetEvent after wait failed error=%lu",
                          GetLastError());
    }
  } else if (wait_result == WAIT_FAILED) {
    ColorPickerDebugLog("WaitForSingleObject failed error=%lu",
                        GetLastError());
  }
}

void GlobalColorPickerPlugin::MarkPickerProgress() {
  picker_last_progress_tick_.store(GetTickCount64());
}

void GlobalColorPickerPlugin::HideOverlayWindowFromHostIfStalled(
    const char *reason, bool force) {
  const HWND overlay_hwnd = overlay_hwnd_atomic_.load();
  if (!overlay_hwnd || !overlay_visible_atomic_.load()) {
    return;
  }

  const ULONGLONG last_progress = picker_last_progress_tick_.load();
  const ULONGLONG now = GetTickCount64();
  if (!force && last_progress != 0 &&
      now - last_progress < kPickerStallHideThresholdMs) {
    return;
  }

  if (!ShowWindowAsync(overlay_hwnd, SW_HIDE)) {
    ColorPickerDebugLog("ShowWindowAsync hide failed reason=%s hwnd=%p error=%lu",
                        reason ? reason : "<null>",
                        reinterpret_cast<void *>(overlay_hwnd), GetLastError());
    return;
  }

  overlay_visible_atomic_.store(false);
  ColorPickerDebugLog("host hid stale overlay reason=%s hwnd=%p last_progress_ms=%llu",
                      reason ? reason : "<null>",
                      reinterpret_cast<void *>(overlay_hwnd),
                      static_cast<unsigned long long>(
                          now - last_progress));
}

bool GlobalColorPickerPlugin::CreateOverlayWindow() {
  if (overlay_state_.hwnd && IsWindow(overlay_state_.hwnd)) {
    return true;
  }
  if (!EnsureOverlayWindowClassRegistered()) {
    ColorPickerDebugLog(
        "CreateOverlayWindow failed to register class error=%lu",
        GetLastError());
    return false;
  }

  overlay_state_.size_px.cx = kOverlayWidthPx;
  overlay_state_.size_px.cy = kOverlayHeightPx;
  overlay_state_.visible = false;
  overlay_state_.hwnd = CreateWindowExW(
      WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
      kOverlayClassName, L"", WS_POPUP, 0, 0, overlay_state_.size_px.cx,
      overlay_state_.size_px.cy, nullptr, nullptr, GetModuleHandleW(nullptr),
      nullptr);
  if (!overlay_state_.hwnd) {
    ColorPickerDebugLog("CreateOverlayWindow CreateWindowExW failed error=%lu",
                        GetLastError());
    overlay_state_ = PickerOverlayState{};
    return false;
  }
  overlay_hwnd_atomic_.store(overlay_state_.hwnd);
  overlay_visible_atomic_.store(false);

  overlay_state_.text_dc = CreateCompatibleDC(nullptr);
  if (!overlay_state_.text_dc) {
    ColorPickerDebugLog("CreateOverlayWindow CreateCompatibleDC failed error=%lu",
                        GetLastError());
    DestroyOverlayWindow();
    return false;
  }
  overlay_state_.text_font = CreateFontW(
      -13, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
      OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
      DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
  if (!overlay_state_.text_font) {
    ColorPickerDebugLog("CreateOverlayWindow CreateFontW failed error=%lu",
                        GetLastError());
    DestroyOverlayWindow();
    return false;
  }
  overlay_state_.previous_text_font =
      SelectObject(overlay_state_.text_dc, overlay_state_.text_font);

  ColorPickerDebugLog("CreateOverlayWindow hwnd=%p size=(%ld,%ld)",
                      reinterpret_cast<void *>(overlay_state_.hwnd),
                      static_cast<long>(overlay_state_.size_px.cx),
                      static_cast<long>(overlay_state_.size_px.cy));
  return true;
}

void GlobalColorPickerPlugin::DestroyOverlayWindow() {
  if (!overlay_state_.hwnd) {
    return;
  }
  ColorPickerDebugLog("DestroyOverlayWindow hwnd=%p visible=%d",
                      reinterpret_cast<void *>(overlay_state_.hwnd),
                      overlay_state_.visible ? 1 : 0);
  if (overlay_state_.text_dc) {
    if (overlay_state_.previous_text_font) {
      SelectObject(overlay_state_.text_dc, overlay_state_.previous_text_font);
    }
    DeleteDC(overlay_state_.text_dc);
  }
  if (overlay_state_.text_font) {
    DeleteObject(overlay_state_.text_font);
  }
  if (IsWindow(overlay_state_.hwnd)) {
    DestroyWindow(overlay_state_.hwnd);
  }
  overlay_hwnd_atomic_.store(nullptr);
  overlay_visible_atomic_.store(false);
  overlay_state_ = PickerOverlayState{};
}

void GlobalColorPickerPlugin::HideOverlayWindow() {
  if (!overlay_state_.hwnd || !IsWindow(overlay_state_.hwnd) ||
      !overlay_state_.visible) {
    return;
  }
  ShowWindow(overlay_state_.hwnd, SW_HIDE);
  overlay_state_.visible = false;
  overlay_visible_atomic_.store(false);
}

bool GlobalColorPickerPlugin::UpdateOverlayAtCursor(POINT cursor_screen_px) {
  if (!overlay_state_.hwnd || !IsWindow(overlay_state_.hwnd)) {
    return false;
  }

  const auto patch = CaptureSamplePatch(cursor_screen_px);
  if (!patch.has_value()) {
    return false;
  }

  HBITMAP bitmap = nullptr;
  if (!RenderOverlayBitmap(*patch, &bitmap)) {
    return false;
  }

  const POINT top_left =
      ChooseOverlayTopLeft(cursor_screen_px, overlay_state_.size_px);
  const bool presented =
      PresentOverlayBitmap(bitmap, top_left, overlay_state_.size_px);
  DeleteObject(bitmap);
  return presented;
}

std::optional<GlobalColorPickerPlugin::ScreenSamplePatch>
GlobalColorPickerPlugin::CaptureSamplePatch(POINT center_screen_px) const {
  const int virtual_left = GetSystemMetrics(SM_XVIRTUALSCREEN);
  const int virtual_top = GetSystemMetrics(SM_YVIRTUALSCREEN);
  const int virtual_width = GetSystemMetrics(SM_CXVIRTUALSCREEN);
  const int virtual_height = GetSystemMetrics(SM_CYVIRTUALSCREEN);
  if (virtual_width <= 0 || virtual_height <= 0) {
    ColorPickerDebugLog("CaptureSamplePatch invalid virtual desktop size=(%d,%d)",
                        virtual_width, virtual_height);
    return std::nullopt;
  }

  const int virtual_right = virtual_left + virtual_width;
  const int virtual_bottom = virtual_top + virtual_height;
  const int half_patch = kSamplePatchSizePx / 2;
  const int desired_left = center_screen_px.x - half_patch;
  const int desired_top = center_screen_px.y - half_patch;
  const int desired_right = desired_left + kSamplePatchSizePx;
  const int desired_bottom = desired_top + kSamplePatchSizePx;

  const int capture_left = std::max(desired_left, virtual_left);
  const int capture_top = std::max(desired_top, virtual_top);
  const int capture_right = std::min(desired_right, virtual_right);
  const int capture_bottom = std::min(desired_bottom, virtual_bottom);
  const int capture_width = capture_right - capture_left;
  const int capture_height = capture_bottom - capture_top;
  if (capture_width <= 0 || capture_height <= 0) {
    ColorPickerDebugLog("CaptureSamplePatch no desktop overlap point=(%ld,%ld)",
                        center_screen_px.x, center_screen_px.y);
    return std::nullopt;
  }

  HDC screen_dc = GetDC(nullptr);
  if (!screen_dc) {
    ColorPickerDebugLog("CaptureSamplePatch GetDC failed point=(%ld,%ld) error=%lu",
                        center_screen_px.x, center_screen_px.y,
                        GetLastError());
    return std::nullopt;
  }

  HDC capture_dc = CreateCompatibleDC(screen_dc);
  if (!capture_dc) {
    ColorPickerDebugLog(
        "CaptureSamplePatch CreateCompatibleDC failed point=(%ld,%ld) error=%lu",
        center_screen_px.x, center_screen_px.y, GetLastError());
    ReleaseDC(nullptr, screen_dc);
    return std::nullopt;
  }

  BITMAPINFO bitmap_info{};
  bitmap_info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
  bitmap_info.bmiHeader.biWidth = capture_width;
  bitmap_info.bmiHeader.biHeight = -capture_height;
  bitmap_info.bmiHeader.biPlanes = 1;
  bitmap_info.bmiHeader.biBitCount = 32;
  bitmap_info.bmiHeader.biCompression = BI_RGB;

  void *capture_bits = nullptr;
  HBITMAP capture_bitmap =
      CreateDIBSection(screen_dc, &bitmap_info, DIB_RGB_COLORS, &capture_bits,
                       nullptr, 0);
  if (!capture_bitmap || !capture_bits) {
    if (capture_bitmap) {
      DeleteObject(capture_bitmap);
    }
    ColorPickerDebugLog(
        "CaptureSamplePatch CreateDIBSection failed point=(%ld,%ld) error=%lu",
        center_screen_px.x, center_screen_px.y, GetLastError());
    DeleteDC(capture_dc);
    ReleaseDC(nullptr, screen_dc);
    return std::nullopt;
  }

  HGDIOBJ previous_bitmap = SelectObject(capture_dc, capture_bitmap);
  const BOOL copied =
      BitBlt(capture_dc, 0, 0, capture_width, capture_height, screen_dc,
             capture_left, capture_top, SRCCOPY);

  SelectObject(capture_dc, previous_bitmap);
  if (!copied) {
    ColorPickerDebugLog(
        "CaptureSamplePatch BitBlt failed point=(%ld,%ld) source=(%d,%d) size=(%d,%d) error=%lu",
        center_screen_px.x, center_screen_px.y, capture_left, capture_top,
        capture_width, capture_height, GetLastError());
    DeleteObject(capture_bitmap);
    DeleteDC(capture_dc);
    ReleaseDC(nullptr, screen_dc);
    return std::nullopt;
  }

  const auto *captured_pixels = static_cast<const uint32_t *>(capture_bits);
  ScreenSamplePatch patch{};
  patch.width = kSamplePatchSizePx;
  patch.height = kSamplePatchSizePx;
  patch.bgra_top_down.resize(static_cast<size_t>(patch.width) * patch.height);
  for (int y = 0; y < patch.height; ++y) {
    const int desired_y = desired_top + y;
    const int source_y =
        ClampInt(desired_y, capture_top, capture_bottom - 1) - capture_top;
    for (int x = 0; x < patch.width; ++x) {
      const int desired_x = desired_left + x;
      const int source_x =
          ClampInt(desired_x, capture_left, capture_right - 1) - capture_left;
      const uint32_t pixel =
          captured_pixels[static_cast<size_t>(source_y) * capture_width +
                          source_x];
      patch.bgra_top_down[static_cast<size_t>(y) * patch.width + x] =
          OpaqueArgbFromBgra(pixel);
    }
  }

  const size_t center_index =
      static_cast<size_t>(half_patch) * patch.width + half_patch;
  patch.center_argb = patch.bgra_top_down[center_index];

  DeleteObject(capture_bitmap);
  DeleteDC(capture_dc);
  ReleaseDC(nullptr, screen_dc);
  return patch;
}

POINT GlobalColorPickerPlugin::ChooseOverlayTopLeft(
    POINT cursor_screen_px, SIZE overlay_size_px) const {
  const int virtual_left = GetSystemMetrics(SM_XVIRTUALSCREEN);
  const int virtual_top = GetSystemMetrics(SM_YVIRTUALSCREEN);
  const int virtual_width = GetSystemMetrics(SM_CXVIRTUALSCREEN);
  const int virtual_height = GetSystemMetrics(SM_CYVIRTUALSCREEN);
  const int virtual_right = virtual_left + virtual_width;
  const int virtual_bottom = virtual_top + virtual_height;

  int x = cursor_screen_px.x + kOverlayGapPx;
  int y = cursor_screen_px.y + kOverlayGapPx;
  if (x + overlay_size_px.cx > virtual_right) {
    x = cursor_screen_px.x - kOverlayGapPx - overlay_size_px.cx;
  }
  if (y + overlay_size_px.cy > virtual_bottom) {
    y = cursor_screen_px.y - kOverlayGapPx - overlay_size_px.cy;
  }

  if (virtual_width > 0) {
    x = ClampInt(x, virtual_left, virtual_right - overlay_size_px.cx);
  }
  if (virtual_height > 0) {
    y = ClampInt(y, virtual_top, virtual_bottom - overlay_size_px.cy);
  }
  return POINT{static_cast<LONG>(x), static_cast<LONG>(y)};
}

bool GlobalColorPickerPlugin::RenderOverlayBitmap(
    const ScreenSamplePatch &patch, HBITMAP *bitmap_out) const {
  if (!bitmap_out) {
    return false;
  }
  *bitmap_out = nullptr;

  BITMAPINFO bitmap_info{};
  bitmap_info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
  bitmap_info.bmiHeader.biWidth = overlay_state_.size_px.cx;
  bitmap_info.bmiHeader.biHeight = -overlay_state_.size_px.cy;
  bitmap_info.bmiHeader.biPlanes = 1;
  bitmap_info.bmiHeader.biBitCount = 32;
  bitmap_info.bmiHeader.biCompression = BI_RGB;

  void *bits = nullptr;
  HBITMAP bitmap = CreateDIBSection(nullptr, &bitmap_info, DIB_RGB_COLORS,
                                    &bits, nullptr, 0);
  if (!bitmap || !bits) {
    if (bitmap) {
      DeleteObject(bitmap);
    }
    ColorPickerDebugLog("RenderOverlayBitmap CreateDIBSection failed error=%lu",
                        GetLastError());
    return false;
  }

  const int width = overlay_state_.size_px.cx;
  const int height = overlay_state_.size_px.cy;
  auto *pixels = static_cast<uint32_t *>(bits);
  const size_t pixel_count = static_cast<size_t>(width) * height;
  std::fill(pixels, pixels + pixel_count, 0u);

  const int center_x = kOverlayCircleLeftPx + kOverlayCircleRadiusPx;
  const int center_y = kOverlayCircleTopPx + kOverlayCircleRadiusPx;

  const int shadow_radius = kOverlayCircleRadiusPx + 6;
  const int rim_outer_radius = kOverlayCircleRadiusPx;
  const int rim_inner_radius = kOverlayCircleRadiusPx - 2;
  const int content_radius = kOverlayCircleRadiusPx - 4;
  const int content_diameter = patch.width * kOverlayCircleCellSizePx;
  const int content_left = center_x - content_diameter / 2;
  const int content_top = center_y - content_diameter / 2;

  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      const int dx = x - center_x;
      const int dy = y - center_y;
      const int distance_sq = dx * dx + dy * dy;

      if (distance_sq <= shadow_radius * shadow_radius &&
          distance_sq > rim_outer_radius * rim_outer_radius) {
        BlendPixelArgb(pixels + static_cast<size_t>(y) * width + x,
                       kOverlayShadowArgb);
      }

      if (distance_sq > rim_outer_radius * rim_outer_radius) {
        continue;
      }
      if (distance_sq >= rim_inner_radius * rim_inner_radius) {
        BlendPixelArgb(pixels + static_cast<size_t>(y) * width + x,
                       kOverlayRimOuterArgb);
        continue;
      }
      if (distance_sq >= content_radius * content_radius) {
        BlendPixelArgb(pixels + static_cast<size_t>(y) * width + x,
                       kOverlayRimInnerArgb);
        continue;
      }

      const int content_x = x - content_left;
      const int content_y = y - content_top;
      const int patch_x =
          ClampInt(content_x / kOverlayCircleCellSizePx, 0, patch.width - 1);
      const int patch_y =
          ClampInt(content_y / kOverlayCircleCellSizePx, 0, patch.height - 1);
      uint32_t color =
          patch.bgra_top_down[static_cast<size_t>(patch_y) * patch.width +
                              static_cast<size_t>(patch_x)];
      if ((content_x % kOverlayCircleCellSizePx) < kOverlayCircleGridThicknessPx ||
          (content_y % kOverlayCircleCellSizePx) <
              kOverlayCircleGridThicknessPx) {
        BlendPixelArgb(pixels + static_cast<size_t>(y) * width + x, color);
        BlendPixelArgb(pixels + static_cast<size_t>(y) * width + x,
                       kOverlayGridArgb);
      } else {
        BlendPixelArgb(pixels + static_cast<size_t>(y) * width + x, color);
      }
    }
  }

  BlendRectArgb(pixels, width, height, center_x - 9, center_y - 1, 19, 3,
                kOverlayCenterMarkerArgb);
  BlendRectArgb(pixels, width, height, center_x - 1, center_y - 9, 3, 19,
                kOverlayCenterMarkerArgb);
  BlendRectArgb(pixels, width, height, center_x - 4, center_y - 4, 9, 9,
                kOverlayCenterAccentArgb);
  BlendRectArgb(pixels, width, height, center_x - 2, center_y - 2, 5, 5,
                patch.center_argb);

  BlendRectArgb(pixels, width, height, kOverlaySwatchLeftPx, kOverlaySwatchTopPx,
                kOverlaySwatchWidthPx, kOverlaySwatchHeightPx,
                kOverlaySwatchBorderArgb);
  BlendRectArgb(pixels, width, height, kOverlaySwatchLeftPx + 2,
                kOverlaySwatchTopPx + 2, kOverlaySwatchWidthPx - 4,
                kOverlaySwatchHeightPx - 4, patch.center_argb);

  BlendRectArgb(pixels, width, height, kOverlayLabelLeftPx, kOverlaySwatchTopPx,
                kOverlayLabelWidthPx, kOverlaySwatchHeightPx,
                kOverlayLabelBackgroundArgb);
  BlendRectArgb(pixels, width, height, kOverlayLabelLeftPx,
                kOverlaySwatchTopPx + kOverlaySwatchHeightPx - 1,
                kOverlayLabelWidthPx, 1, 0x66FFFFFFu);

  const std::wstring label = FormatColorHex(patch.center_argb);
  DrawTextLabel(bitmap, label, kOverlayLabelLightArgb, overlay_state_.text_dc);

  *bitmap_out = bitmap;
  return true;
}

bool GlobalColorPickerPlugin::PresentOverlayBitmap(HBITMAP bitmap,
                                                   POINT top_left, SIZE size) {
  if (!overlay_state_.hwnd || !bitmap || size.cx <= 0 || size.cy <= 0) {
    return false;
  }

  HDC screen_dc = GetDC(nullptr);
  if (!screen_dc) {
    ColorPickerDebugLog("PresentOverlayBitmap GetDC failed error=%lu",
                        GetLastError());
    return false;
  }

  HDC memory_dc = CreateCompatibleDC(screen_dc);
  if (!memory_dc) {
    ColorPickerDebugLog(
        "PresentOverlayBitmap CreateCompatibleDC failed error=%lu",
        GetLastError());
    ReleaseDC(nullptr, screen_dc);
    return false;
  }

  HGDIOBJ previous_bitmap = SelectObject(memory_dc, bitmap);
  POINT source_point{};
  BLENDFUNCTION blend{};
  blend.BlendOp = AC_SRC_OVER;
  blend.SourceConstantAlpha = 255;
  blend.AlphaFormat = AC_SRC_ALPHA;
  const BOOL updated =
      UpdateLayeredWindow(overlay_state_.hwnd, screen_dc, &top_left, &size,
                          memory_dc, &source_point, 0, &blend, ULW_ALPHA);
  SelectObject(memory_dc, previous_bitmap);
  DeleteDC(memory_dc);
  ReleaseDC(nullptr, screen_dc);

  if (!updated) {
    ColorPickerDebugLog(
        "PresentOverlayBitmap UpdateLayeredWindow failed error=%lu",
        GetLastError());
    return false;
  }

  if (!overlay_state_.visible) {
    ShowWindow(overlay_state_.hwnd, SW_SHOWNOACTIVATE);
    overlay_state_.visible = true;
  }
  overlay_visible_atomic_.store(true);
  return true;
}

HWND GlobalColorPickerPlugin::RefreshCompletionWindow() {
  HWND view_hwnd = nullptr;
  if (registrar_) {
    if (flutter::FlutterView *view = registrar_->GetView()) {
      view_hwnd = view->GetNativeWindow();
    }
  }

  flutter_view_hwnd_ = view_hwnd;
  completion_hwnd_ = ResolvePostTarget();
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

bool GlobalColorPickerPlugin::PostCompletionMessage(const char *reason) {
  HWND target = ResolvePostTarget();
  if (!target) {
    ColorPickerDebugLog("PostCompletionMessage reason=%s no valid target",
                        reason ? reason : "<null>");
    return false;
  }

  const BOOL posted = PostMessageW(target, kCompleteMessage, 0, 0);
  ColorPickerDebugLog("PostCompletionMessage reason=%s target=%p posted=%d "
                      "error=%lu view=%p cached_completion=%p",
                      reason ? reason : "<null>",
                      reinterpret_cast<void *>(target), posted ? 1 : 0,
                      posted ? 0 : GetLastError(),
                      reinterpret_cast<void *>(flutter_view_hwnd_),
                      reinterpret_cast<void *>(completion_hwnd_));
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
          picker_active_ ? 1 : 0, pending_result_ ? 1 : 0);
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
  }

  picker_cancel_requested_.store(true);
  WakePickerThread();
  HideOverlayWindowFromHostIfStalled("cancel", true);
  if (should_post) {
    PostCompletionMessage("cancel");
  }
  return true;
}

void GlobalColorPickerPlugin::CompleteFromWorker(CompletionKind kind,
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

  if (should_post) {
    PostCompletionMessage("worker");
  }

  picker_cancel_requested_.store(true);
  WakePickerThread();
  HideOverlayWindowFromHostIfStalled("worker", false);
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
  }

  StopPickerThread();

  if (!result) {
    ColorPickerDebugLog("CompletePendingResult no pending MethodResult");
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
    ColorPickerDebugLog(
        "CompletePendingResult error returned to Dart code=%s message=%s",
        error_code.c_str(), error_message.c_str());
    result->Error(error_code, error_message);
    return;
  case CompletionKind::none:
    ColorPickerDebugLog("CompletePendingResult none returned as failure");
    result->Error("PICKER_FAILED", "Global color picker ended unexpectedly.");
    return;
  }
}

int64_t GlobalColorPickerPlugin::SampleScreenArgb(POINT point) const {
  const auto patch = CaptureSamplePatch(point);
  if (!patch.has_value()) {
    ColorPickerDebugLog("SampleScreenArgb capture failed point=(%ld,%ld)",
                        point.x, point.y);
    return -1;
  }
  return static_cast<int64_t>(patch->center_argb);
}
