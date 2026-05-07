#ifdef _WIN32

#include "wgl_test_context.h"

#include "core/gl_includes.h"

namespace AnimationAPP {

LRESULT CALLBACK WglTestContext::WindowProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    return DefWindowProcA(hwnd, msg, wparam, lparam);
}

WglTestContext::~WglTestContext() {
    destroy();
}

bool WglTestContext::initialize() {
    if (isReady()) {
        return true;
    }

    WNDCLASSEXA existingClass{};
    HINSTANCE module = GetModuleHandleA(nullptr);

    if (!GetClassInfoExA(module, kWindowClassName, &existingClass)) {
        WNDCLASSEXA wc{};
        wc.cbSize = sizeof(WNDCLASSEXA);
        wc.style = CS_OWNDC;
        wc.lpfnWndProc = WindowProc;
        wc.hInstance = module;
        wc.lpszClassName = kWindowClassName;

        if (!RegisterClassExA(&wc)) {
            return false;
        }
    }

    m_window = CreateWindowExA(
        0,
        kWindowClassName,
        "EngineCore GL Tests",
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

    m_deviceContext = GetDC(m_window);
    if (!m_deviceContext) {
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

    const int pixelFormat = ChoosePixelFormat(m_deviceContext, &pfd);
    if (pixelFormat == 0) {
        destroy();
        return false;
    }

    if (!SetPixelFormat(m_deviceContext, pixelFormat, &pfd)) {
        destroy();
        return false;
    }

    m_glContext = wglCreateContext(m_deviceContext);
    if (!m_glContext) {
        destroy();
        return false;
    }

    if (!wglMakeCurrent(m_deviceContext, m_glContext)) {
        destroy();
        return false;
    }

    if (!gladLoadGL()) {
        destroy();
        return false;
    }

    return true;
}

void WglTestContext::destroy() {
    if (wglGetCurrentContext() == m_glContext) {
        wglMakeCurrent(nullptr, nullptr);
    }

    if (m_glContext) {
        wglDeleteContext(m_glContext);
        m_glContext = nullptr;
    }

    if (m_deviceContext && m_window) {
        ReleaseDC(m_window, m_deviceContext);
        m_deviceContext = nullptr;
    }

    if (m_window) {
        DestroyWindow(m_window);
        m_window = nullptr;
    }
}

bool WglTestContext::makeCurrent() const {
    if (!isReady()) {
        return false;
    }
    return wglMakeCurrent(m_deviceContext, m_glContext) == TRUE;
}

bool WglTestContext::isReady() const {
    return m_window != nullptr && m_deviceContext != nullptr && m_glContext != nullptr;
}

} // namespace AnimationAPP

#endif
