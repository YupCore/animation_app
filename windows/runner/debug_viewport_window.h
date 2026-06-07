#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <functional>

#include "engine_api.h"

class DebugViewportWindow {
 public:
  struct Callbacks {
    std::function<void(int width, int height, double device_pixel_ratio)>
        on_resize;
    std::function<void(bool focused)> on_focus_changed;
    std::function<void()> on_closed;
    std::function<void(const EnginePointerEvent& event)> on_pointer;
    std::function<void(float output_dx, float output_dy)> on_pan;
    std::function<void(
        float anchor_output_x,
        float anchor_output_y,
        float zoom_factor)> on_zoom;
  };

  DebugViewportWindow();
  ~DebugViewportWindow();

  DebugViewportWindow(const DebugViewportWindow&) = delete;
  DebugViewportWindow& operator=(const DebugViewportWindow&) = delete;

  bool Create(
      HINSTANCE instance,
      const wchar_t* title,
      int width,
      int height,
      const Callbacks& callbacks);
  void Destroy();

  HWND hwnd() const { return hwnd_; }
  HDC hdc() const { return hdc_; }
  bool active() const { return hwnd_ != nullptr && !destroyed_; }
  bool focused() const { return focused_; }
  int client_width() const { return client_width_; }
  int client_height() const { return client_height_; }
  double device_pixel_ratio() const { return device_pixel_ratio_; }

 private:
  static LRESULT CALLBACK WndProc(
      HWND hwnd,
      UINT message,
      WPARAM wparam,
      LPARAM lparam);
  LRESULT HandleMessage(UINT message, WPARAM wparam, LPARAM lparam);

  bool ConfigurePixelFormat();
  void UpdateClientMetrics();
  void NotifyResize();
  bool IsMiddleButtonMessage(UINT message) const;
  bool IsLeftButtonMessage(UINT message) const;
  void EndGesture(bool cancelled);
  void HandleMousePointer(
      UINT message,
      WPARAM wparam,
      LPARAM lparam,
      EnginePointerEventType phase);
  bool HandlePenOrTouchPointer(
      UINT message,
      WPARAM wparam,
      LPARAM lparam,
      EnginePointerEventType phase);
  EnginePointerEvent BuildMouseEvent(
      EnginePointerEventType phase,
      POINT client_point,
      WPARAM buttons) const;
  static uint32_t ButtonMaskFromMouseWparam(WPARAM wparam);
  static uint32_t ModifiersFromKeyboard();
  static double ZoomFactorFromWheelDelta(double wheel_delta);

  HWND hwnd_ = nullptr;
  HDC hdc_ = nullptr;
  bool destroyed_ = false;
  bool focused_ = false;
  bool space_held_ = false;
  bool panning_ = false;
  bool stroke_active_ = false;
  bool suppress_capture_changed_cancel_ = false;
  int64_t stroke_pointer_id_ = 0;
  POINT last_pan_point_{};
  int client_width_ = 0;
  int client_height_ = 0;
  double device_pixel_ratio_ = 1.0;
  Callbacks callbacks_;
};
