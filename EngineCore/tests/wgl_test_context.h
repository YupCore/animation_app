#pragma once

#ifdef _WIN32

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace AnimationAPP {
class WglTestContext {
public:
    WglTestContext() = default;
    ~WglTestContext();

    WglTestContext(const WglTestContext&) = delete;
    WglTestContext& operator=(const WglTestContext&) = delete;

    bool initialize();
    void destroy();

    bool makeCurrent() const;
    bool isReady() const;

private:
    static LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);

    static constexpr const char* kWindowClassName = "EngineCoreGlTestHiddenWindow";

    HWND m_window = nullptr;
    HDC m_deviceContext = nullptr;
    HGLRC m_glContext = nullptr;
};
} // namespace AnimationAPP

#endif
