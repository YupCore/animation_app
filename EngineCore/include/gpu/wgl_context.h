#pragma once

#ifdef _WIN32

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace AnimationAPP {

class WglContext {
public:
    WglContext() = default;
    ~WglContext();

    WglContext(const WglContext&) = delete;
    WglContext& operator=(const WglContext&) = delete;

    bool initialize();
    void destroy();

    bool makeCurrent() const;
    bool isReady() const;

private:
    static LRESULT CALLBACK WindowProc(
        HWND hwnd,
        UINT msg,
        WPARAM wparam,
        LPARAM lparam);

    static constexpr const char* kWindowClassName =
        "AnimationAPPHiddenWglContextWindow";

    HWND m_window = nullptr;
    HDC m_device_context = nullptr;
    HGLRC m_gl_context = nullptr;
};

}  // namespace AnimationAPP

#endif
