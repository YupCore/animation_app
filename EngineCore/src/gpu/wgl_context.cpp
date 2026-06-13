#ifdef _WIN32

#include "gpu/wgl_context.h"

#include "gpu/gl_helpers.h"
#include "gpu/gl_includes.h"

namespace AnimationAPP {

LRESULT CALLBACK WglContext::WindowProc(
    HWND hwnd,
    UINT msg,
    WPARAM wparam,
    LPARAM lparam) {
    return DefWindowProcA(hwnd, msg, wparam, lparam);
}

WglContext::~WglContext() {
    destroy();
}

bool WglContext::initialize() {
    if (isReady()) {
        return true;
    }

    WNDCLASSEXA existing_class{};
    HINSTANCE module = GetModuleHandleA(nullptr);
    if (!GetClassInfoExA(module, kWindowClassName, &existing_class)) {
        WNDCLASSEXA window_class{};
        window_class.cbSize = sizeof(WNDCLASSEXA);
        window_class.style = CS_OWNDC;
        window_class.lpfnWndProc = WindowProc;
        window_class.hInstance = module;
        window_class.lpszClassName = kWindowClassName;
        if (!RegisterClassExA(&window_class)) {
            return false;
        }
    }

    m_window = CreateWindowExA(
        0,
        kWindowClassName,
        "AnimationAPP Hidden GL Context",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        64,
        64,
        nullptr,
        nullptr,
        module,
        nullptr);
    if (!m_window) {
        destroy();
        return false;
    }

    m_device_context = GetDC(m_window);
    if (!m_device_context) {
        destroy();
        return false;
    }

    PIXELFORMATDESCRIPTOR pfd{};
    pfd.nSize = sizeof(PIXELFORMATDESCRIPTOR);
    pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = 32;
    pfd.cDepthBits = 24;
    pfd.cStencilBits = 8;
    pfd.iLayerType = PFD_MAIN_PLANE;

    const int pixel_format = ChoosePixelFormat(m_device_context, &pfd);
    if (pixel_format == 0) {
        destroy();
        return false;
    }
    if (!SetPixelFormat(m_device_context, pixel_format, &pfd)) {
        destroy();
        return false;
    }

    m_gl_context = wglCreateContext(m_device_context);
    if (!m_gl_context) {
        destroy();
        return false;
    }
    if (!wglMakeCurrent(m_device_context, m_gl_context)) {
        destroy();
        return false;
    }
    if (!gladLoadGL()) {
        destroy();
        return false;
    }
    GlHelpers::shutdownScratchFbo();
    return true;
}

void WglContext::destroy() {
    if (m_gl_context && m_device_context) {
        if (wglGetCurrentContext() != m_gl_context) {
            (void)wglMakeCurrent(m_device_context, m_gl_context);
        }
        if (wglGetCurrentContext() == m_gl_context) {
            GlHelpers::shutdownScratchFbo();
            wglMakeCurrent(nullptr, nullptr);
        }
    }
    if (m_gl_context) {
        wglDeleteContext(m_gl_context);
        m_gl_context = nullptr;
    }
    if (m_device_context && m_window) {
        ReleaseDC(m_window, m_device_context);
        m_device_context = nullptr;
    }
    if (m_window) {
        DestroyWindow(m_window);
        m_window = nullptr;
    }
}

bool WglContext::makeCurrent() const {
    if (!isReady()) {
        return false;
    }
    return wglMakeCurrent(m_device_context, m_gl_context) == TRUE;
}

bool WglContext::isReady() const {
    return m_window != nullptr &&
           m_device_context != nullptr &&
           m_gl_context != nullptr;
}

}  // namespace AnimationAPP

#endif
