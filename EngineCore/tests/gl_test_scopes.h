#pragma once

// Test-side RAII guards for GL state mutations.
//
// These are intentionally narrow: each guard captures one piece of
// ambient GL state on construction and restores it on destruction, so
// a TEST_F body can locally disable a capability or rebind a target
// without leaking the change into the next test.
//
// Production-side RAII helpers in gpu/gl_helpers.h (ScopedBlendState,
// ScopedCommonDrawState, ScopedPackAlignment, ScopedScissor,
// ScopedScratchFbo, ScopedFramebuffer, ScopedUnpackAlignment) cover
// the cases that production code also needs. Tests can include that
// header directly. This header only adds the guards that production
// code does not use and that open-coded test patterns actually need.

#ifdef _WIN32

#include "gpu/gl_includes.h"

#include <glad/glad.h>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace animationapp_test {

// Disables GL_BLEND on construction, restores the prior enable state
// on destruction. Use this when a test's draw must not blend even if
// the previous test left GL_BLEND enabled. For tests that also need a
// specific blend func/equation, use the production ScopedBlendState
// directly.
class ScopedBlendDisable {
public:
    ScopedBlendDisable()
        : m_was_enabled(glIsEnabled(GL_BLEND) == GL_TRUE) {
        glDisable(GL_BLEND);
    }
    ~ScopedBlendDisable() {
        if (m_was_enabled) {
            glEnable(GL_BLEND);
        } else {
            glDisable(GL_BLEND);
        }
    }

    ScopedBlendDisable(const ScopedBlendDisable&) = delete;
    ScopedBlendDisable& operator=(const ScopedBlendDisable&) = delete;

private:
    const bool m_was_enabled;
};

// Disables GL_SCISSOR_TEST on construction, restores the prior
// enable state on destruction.
class ScopedScissorDisable {
public:
    ScopedScissorDisable()
        : m_was_enabled(glIsEnabled(GL_SCISSOR_TEST) == GL_TRUE) {
        glDisable(GL_SCISSOR_TEST);
    }
    ~ScopedScissorDisable() {
        if (m_was_enabled) {
            glEnable(GL_SCISSOR_TEST);
        } else {
            glDisable(GL_SCISSOR_TEST);
        }
    }

    ScopedScissorDisable(const ScopedScissorDisable&) = delete;
    ScopedScissorDisable& operator=(const ScopedScissorDisable&) = delete;

private:
    const bool m_was_enabled;
};

// Disables GL_FRAMEBUFFER_SRGB on construction, restores the prior
// enable state on destruction. Several production paths assume
// sRGB encode happens at present time, not on every draw; tests
// that want raw linear writes need this guard.
class ScopedFramebuffersRgbDisable {
public:
    ScopedFramebuffersRgbDisable()
        : m_was_enabled(glIsEnabled(GL_FRAMEBUFFER_SRGB) == GL_TRUE) {
        glDisable(GL_FRAMEBUFFER_SRGB);
    }
    ~ScopedFramebuffersRgbDisable() {
        if (m_was_enabled) {
            glEnable(GL_FRAMEBUFFER_SRGB);
        } else {
            glDisable(GL_FRAMEBUFFER_SRGB);
        }
    }

    ScopedFramebuffersRgbDisable(const ScopedFramebuffersRgbDisable&) = delete;
    ScopedFramebuffersRgbDisable& operator=(const ScopedFramebuffersRgbDisable&) = delete;

private:
    const bool m_was_enabled;
};

// Saves the current viewport on construction, sets the requested one,
// restores the saved viewport on destruction.
class ScopedViewport {
public:
    ScopedViewport(GLint x, GLint y, GLsizei width, GLsizei height) {
        glGetIntegerv(GL_VIEWPORT, m_prev);
        glViewport(x, y, width, height);
    }
    ~ScopedViewport() {
        glViewport(m_prev[0], m_prev[1], m_prev[2], m_prev[3]);
    }

    ScopedViewport(const ScopedViewport&) = delete;
    ScopedViewport& operator=(const ScopedViewport&) = delete;

private:
    GLint m_prev[4];
};

// Releases the current WGL context on construction, restores the
// same context on destruction. Use this around the "context is
// gone, exercise graceful recovery" pattern. If no context is
// current on entry, the destructor is a no-op.
//
// Note: ScopedCurrentContextReleased releases the current context
// even if the saved HDC/HGLRC do not belong to the test harness's
// shared WglContext. Tests that use this guard should re-make the
// harness context current after the guard exits.
class ScopedCurrentContextReleased {
public:
    ScopedCurrentContextReleased() {
        m_hdc = wglGetCurrentDC();
        m_glrc = wglGetCurrentContext();
        m_had_context = m_glrc != nullptr;
        if (m_had_context) {
            wglMakeCurrent(nullptr, nullptr);
        }
    }
    ~ScopedCurrentContextReleased() {
        if (m_had_context) {
            wglMakeCurrent(m_hdc, m_glrc);
        }
    }

    ScopedCurrentContextReleased(const ScopedCurrentContextReleased&) = delete;
    ScopedCurrentContextReleased& operator=(const ScopedCurrentContextReleased&) = delete;

private:
    HDC m_hdc = nullptr;
    HGLRC m_glrc = nullptr;
    bool m_had_context = false;
};

}  // namespace animationapp_test

#endif  // _WIN32
