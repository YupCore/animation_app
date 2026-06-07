#include "debug_viewport_window.h"

#include <cmath>
#include <windowsx.h>

namespace {

constexpr wchar_t kDebugViewportWindowClass[] = L"AnimationAppDebugViewport";

double PointerTimestampSeconds() {
  return static_cast<double>(GetMessageTime()) / 1000.0;
}

}  // namespace

DebugViewportWindow::DebugViewportWindow() = default;

DebugViewportWindow::~DebugViewportWindow() {
  Destroy();
}

bool DebugViewportWindow::Create(
    HINSTANCE instance,
    const wchar_t* title,
    int width,
    int height,
    const Callbacks& callbacks) {
  callbacks_ = callbacks;
  destroyed_ = false;

  WNDCLASSW window_class{};
  window_class.lpfnWndProc = DebugViewportWindow::WndProc;
  window_class.hInstance = instance;
  window_class.lpszClassName = kDebugViewportWindowClass;
  window_class.hCursor = LoadCursor(nullptr, IDC_ARROW);
  window_class.style = CS_HREDRAW | CS_VREDRAW | CS_OWNDC;
  RegisterClassW(&window_class);

  RECT frame{0, 0, width, height};
  AdjustWindowRect(&frame, WS_OVERLAPPEDWINDOW, FALSE);
  hwnd_ = CreateWindowExW(
      0,
      kDebugViewportWindowClass,
      title,
      WS_OVERLAPPEDWINDOW | WS_VISIBLE,
      CW_USEDEFAULT,
      CW_USEDEFAULT,
      frame.right - frame.left,
      frame.bottom - frame.top,
      nullptr,
      nullptr,
      instance,
      this);
  if (!hwnd_) {
    return false;
  }

  hdc_ = GetDC(hwnd_);
  if (!hdc_ || !ConfigurePixelFormat()) {
    Destroy();
    return false;
  }

  UpdateClientMetrics();
  ShowWindow(hwnd_, SW_SHOW);
  UpdateWindow(hwnd_);
  NotifyResize();
  return true;
}

void DebugViewportWindow::Destroy() {
  destroyed_ = true;
  if (hdc_ && hwnd_) {
    ReleaseDC(hwnd_, hdc_);
    hdc_ = nullptr;
  }
  if (hwnd_) {
    DestroyWindow(hwnd_);
    hwnd_ = nullptr;
  }
}

LRESULT CALLBACK DebugViewportWindow::WndProc(
    HWND hwnd,
    UINT message,
    WPARAM wparam,
    LPARAM lparam) {
  if (message == WM_NCCREATE) {
    auto* create = reinterpret_cast<CREATESTRUCTW*>(lparam);
    auto* self = static_cast<DebugViewportWindow*>(create->lpCreateParams);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    return DefWindowProcW(hwnd, message, wparam, lparam);
  }
  auto* self = reinterpret_cast<DebugViewportWindow*>(
      GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  if (!self) {
    return DefWindowProcW(hwnd, message, wparam, lparam);
  }
  return self->HandleMessage(message, wparam, lparam);
}

LRESULT DebugViewportWindow::HandleMessage(
    UINT message,
    WPARAM wparam,
    LPARAM lparam) {
  switch (message) {
    case WM_SETFOCUS:
      focused_ = true;
      if (callbacks_.on_focus_changed) {
        callbacks_.on_focus_changed(true);
      }
      return 0;
    case WM_KILLFOCUS:
      focused_ = false;
      EndGesture(true);
      if (callbacks_.on_focus_changed) {
        callbacks_.on_focus_changed(false);
      }
      return 0;
    case WM_SIZE:
      UpdateClientMetrics();
      NotifyResize();
      return 0;
    case WM_CLOSE:
      if (callbacks_.on_closed) {
        callbacks_.on_closed();
      }
      Destroy();
      return 0;
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
      if (wparam == VK_SPACE) {
        space_held_ = true;
        return 0;
      }
      return DefWindowProcW(hwnd_, message, wparam, lparam);
    case WM_KEYUP:
    case WM_SYSKEYUP:
      if (wparam == VK_SPACE) {
        space_held_ = false;
        if (panning_) {
          suppress_capture_changed_cancel_ = true;
          ReleaseCapture();
          panning_ = false;
        }
        return 0;
      }
      return DefWindowProcW(hwnd_, message, wparam, lparam);
    case WM_MOUSEWHEEL: {
      if (!callbacks_.on_zoom) {
        return 0;
      }
      POINT screen_point{
          GET_X_LPARAM(lparam),
          GET_Y_LPARAM(lparam),
      };
      ScreenToClient(hwnd_, &screen_point);
      callbacks_.on_zoom(
          static_cast<float>(screen_point.x),
          static_cast<float>(screen_point.y),
          static_cast<float>(
              ZoomFactorFromWheelDelta(
                  static_cast<double>(GET_WHEEL_DELTA_WPARAM(wparam)))));
      return 0;
    }
    case WM_POINTERDOWN:
      if (HandlePenOrTouchPointer(
              message,
              wparam,
              lparam,
              ENGINE_POINTER_DOWN)) {
        return 0;
      }
      break;
    case WM_POINTERUPDATE:
      if (HandlePenOrTouchPointer(
              message,
              wparam,
              lparam,
              ENGINE_POINTER_MOVE)) {
        return 0;
      }
      break;
    case WM_POINTERUP:
      if (HandlePenOrTouchPointer(
              message,
              wparam,
              lparam,
              ENGINE_POINTER_UP)) {
        return 0;
      }
      break;
    case WM_POINTERLEAVE:
      if (HandlePenOrTouchPointer(
              message,
              wparam,
              lparam,
              ENGINE_POINTER_HOVER)) {
        return 0;
      }
      break;
    case WM_POINTERCAPTURECHANGED:
    case WM_CAPTURECHANGED:
      if (suppress_capture_changed_cancel_) {
        suppress_capture_changed_cancel_ = false;
        return 0;
      }
      EndGesture(true);
      return 0;
    case WM_MBUTTONDOWN:
    case WM_LBUTTONDOWN:
      HandleMousePointer(message, wparam, lparam, ENGINE_POINTER_DOWN);
      return 0;
    case WM_MOUSEMOVE:
      HandleMousePointer(
          message,
          wparam,
          lparam,
          stroke_active_
              ? ENGINE_POINTER_MOVE
              : ENGINE_POINTER_HOVER);
      return 0;
    case WM_MBUTTONUP:
    case WM_LBUTTONUP:
      HandleMousePointer(message, wparam, lparam, ENGINE_POINTER_UP);
      return 0;
    case WM_RBUTTONDOWN:
    case WM_RBUTTONUP:
      return 0;
  }
  return DefWindowProcW(hwnd_, message, wparam, lparam);
}

bool DebugViewportWindow::ConfigurePixelFormat() {
  PIXELFORMATDESCRIPTOR pfd{};
  pfd.nSize = sizeof(PIXELFORMATDESCRIPTOR);
  pfd.nVersion = 1;
  pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
  pfd.iPixelType = PFD_TYPE_RGBA;
  pfd.cColorBits = 32;
  pfd.cDepthBits = 24;
  pfd.cStencilBits = 8;
  pfd.iLayerType = PFD_MAIN_PLANE;
  const int pixel_format = ChoosePixelFormat(hdc_, &pfd);
  return pixel_format != 0 && SetPixelFormat(hdc_, pixel_format, &pfd) != 0;
}

void DebugViewportWindow::UpdateClientMetrics() {
  RECT client{};
  GetClientRect(hwnd_, &client);
  client_width_ = client.right - client.left;
  client_height_ = client.bottom - client.top;
  const UINT dpi = GetDpiForWindow(hwnd_);
  device_pixel_ratio_ = static_cast<double>(dpi) / 96.0;
}

void DebugViewportWindow::NotifyResize() {
  if (callbacks_.on_resize) {
    callbacks_.on_resize(client_width_, client_height_, device_pixel_ratio_);
  }
}

bool DebugViewportWindow::IsMiddleButtonMessage(UINT message) const {
  return message == WM_MBUTTONDOWN || message == WM_MBUTTONUP;
}

bool DebugViewportWindow::IsLeftButtonMessage(UINT message) const {
  return message == WM_LBUTTONDOWN || message == WM_LBUTTONUP;
}

void DebugViewportWindow::EndGesture(bool cancelled) {
  if (panning_) {
    suppress_capture_changed_cancel_ = true;
    ReleaseCapture();
    panning_ = false;
  }
  if (stroke_active_ && callbacks_.on_pointer) {
    EnginePointerEvent event = engine_pointer_event_v2_defaults();
    event.coordinate_space =
        static_cast<uint16_t>(ENGINE_POINTER_SPACE_ENGINE_OUTPUT_PIXELS);
    event.phase = static_cast<uint16_t>(
        cancelled ? ENGINE_POINTER_CANCEL : ENGINE_POINTER_UP);
    event.kind = static_cast<uint16_t>(ENGINE_POINTER_KIND_MOUSE);
    event.pointer_id = stroke_pointer_id_;
    event.timestamp_seconds = PointerTimestampSeconds();
    event.buttons = 0;
    callbacks_.on_pointer(event);
  }
  stroke_active_ = false;
  stroke_pointer_id_ = 0;
}

void DebugViewportWindow::HandleMousePointer(
    UINT message,
    WPARAM wparam,
    LPARAM lparam,
    EnginePointerEventType phase) {
  POINT client_point{GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};

  if ((message == WM_LBUTTONDOWN && space_held_) ||
      message == WM_MBUTTONDOWN) {
    panning_ = true;
    last_pan_point_ = client_point;
    SetCapture(hwnd_);
    return;
  }
  if (panning_) {
    if (message == WM_MOUSEMOVE && callbacks_.on_pan) {
      callbacks_.on_pan(
          static_cast<float>(client_point.x - last_pan_point_.x),
          static_cast<float>(client_point.y - last_pan_point_.y));
      last_pan_point_ = client_point;
    } else if (IsLeftButtonMessage(message) || IsMiddleButtonMessage(message)) {
      suppress_capture_changed_cancel_ = true;
      ReleaseCapture();
      panning_ = false;
    }
    return;
  }

  const bool stroke_move = message == WM_MOUSEMOVE && stroke_active_;
  const bool hover_move = message == WM_MOUSEMOVE && phase == ENGINE_POINTER_HOVER;
  if (!callbacks_.on_pointer ||
      (!IsLeftButtonMessage(message) && !stroke_move && !hover_move)) {
    return;
  }
  if (phase == ENGINE_POINTER_DOWN) {
    stroke_active_ = true;
    stroke_pointer_id_ = 1;
    SetCapture(hwnd_);
  } else if (
      phase == ENGINE_POINTER_UP || phase == ENGINE_POINTER_CANCEL) {
    suppress_capture_changed_cancel_ = true;
    ReleaseCapture();
  } else if (phase == ENGINE_POINTER_MOVE && !stroke_active_) {
    return;
  }

  EnginePointerEvent event = BuildMouseEvent(phase, client_point, wparam);
  callbacks_.on_pointer(event);
  if (phase == ENGINE_POINTER_UP || phase == ENGINE_POINTER_CANCEL) {
    stroke_active_ = false;
    stroke_pointer_id_ = 0;
  }
}

bool DebugViewportWindow::HandlePenOrTouchPointer(
    UINT message,
    WPARAM wparam,
    LPARAM lparam,
    EnginePointerEventType phase) {
  UINT32 pointer_id = GET_POINTERID_WPARAM(wparam);
  POINTER_INPUT_TYPE pointer_type = PT_POINTER;
  if (!GetPointerType(pointer_id, &pointer_type) ||
      pointer_type == PT_MOUSE) {
    return false;
  }

  POINTER_INFO info{};
  if (!GetPointerInfo(pointer_id, &info)) {
    return false;
  }
  POINT client_point = info.ptPixelLocation;
  ScreenToClient(hwnd_, &client_point);

  EnginePointerEvent event = engine_pointer_event_v2_defaults();
  event.coordinate_space =
      static_cast<uint16_t>(ENGINE_POINTER_SPACE_ENGINE_OUTPUT_PIXELS);
  event.phase = static_cast<uint16_t>(phase);
  event.kind = static_cast<uint16_t>(
      pointer_type == PT_PEN ? ENGINE_POINTER_KIND_STYLUS
                             : ENGINE_POINTER_KIND_TOUCH);
  event.pointer_id = static_cast<int64_t>(pointer_id);
  event.timestamp_seconds = PointerTimestampSeconds();
  event.x = static_cast<float>(client_point.x);
  event.y = static_cast<float>(client_point.y);
  event.buttons = 0;
  event.modifiers = ModifiersFromKeyboard();

  if (pointer_type == PT_PEN) {
    POINTER_PEN_INFO pen_info{};
    if (GetPointerPenInfo(pointer_id, &pen_info)) {
      event.pressure =
          static_cast<float>(pen_info.pressure) / 1024.0f;
      event.tilt_x = static_cast<float>(pen_info.tiltX);
      event.tilt_y = static_cast<float>(pen_info.tiltY);
      event.orientation_radians =
          static_cast<float>(pen_info.rotation * 3.14159265358979323846 / 180.0);
      event.input_flags |=
          ENGINE_POINTER_INPUT_FLAG_HAS_ORIENTATION_RADIANS;
    }
  }

  if (phase == ENGINE_POINTER_DOWN) {
    stroke_active_ = true;
    stroke_pointer_id_ = static_cast<int64_t>(pointer_id);
  } else if (
      phase == ENGINE_POINTER_MOVE && !stroke_active_ &&
      message != WM_POINTERLEAVE) {
    return true;
  } else if (phase == ENGINE_POINTER_UP || phase == ENGINE_POINTER_CANCEL) {
    stroke_active_ = false;
    stroke_pointer_id_ = 0;
  }

  if (callbacks_.on_pointer) {
    callbacks_.on_pointer(event);
  }
  return true;
}

EnginePointerEvent DebugViewportWindow::BuildMouseEvent(
    EnginePointerEventType phase,
    POINT client_point,
    WPARAM buttons) const {
  EnginePointerEvent event = engine_pointer_event_v2_defaults();
  event.coordinate_space =
      static_cast<uint16_t>(ENGINE_POINTER_SPACE_ENGINE_OUTPUT_PIXELS);
  event.phase = static_cast<uint16_t>(phase);
  event.kind = static_cast<uint16_t>(ENGINE_POINTER_KIND_MOUSE);
  event.pointer_id = stroke_pointer_id_ == 0 ? 1 : stroke_pointer_id_;
  event.timestamp_seconds = PointerTimestampSeconds();
  event.x = static_cast<float>(client_point.x);
  event.y = static_cast<float>(client_point.y);
  event.buttons = ButtonMaskFromMouseWparam(buttons);
  event.modifiers = ModifiersFromKeyboard();
  return event;
}

uint32_t DebugViewportWindow::ButtonMaskFromMouseWparam(WPARAM wparam) {
  uint32_t buttons = 0;
  if ((wparam & MK_LBUTTON) != 0) {
    buttons |= 1u << 0;
  }
  if ((wparam & MK_RBUTTON) != 0) {
    buttons |= 1u << 1;
  }
  return buttons;
}

uint32_t DebugViewportWindow::ModifiersFromKeyboard() {
  uint32_t modifiers = 0;
  if ((GetKeyState(VK_SHIFT) & 0x8000) != 0) {
    modifiers |= 1u << 0;
  }
  if ((GetKeyState(VK_CONTROL) & 0x8000) != 0) {
    modifiers |= 1u << 1;
  }
  if ((GetKeyState(VK_MENU) & 0x8000) != 0) {
    modifiers |= 1u << 2;
  }
  return modifiers;
}

double DebugViewportWindow::ZoomFactorFromWheelDelta(double wheel_delta) {
  return std::exp(wheel_delta * 0.0015);
}
