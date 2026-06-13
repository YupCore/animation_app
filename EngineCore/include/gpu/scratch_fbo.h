#pragma once

#include "gpu/gl_includes.h"

#include <glad/glad.h>

#include <cstdint>

namespace AnimationAPP {

// Owns the shared scratch framebuffer used by GlHelpers for
// transient texture clear/read/probe paths. The owner is move-only
// and must be created with a current GL context; the destructor is
// a no-op so destruction outside a current context is safe. Call
// destroy() at every context-lifetime boundary (WglContext init
// and destroy, Renderer shutdown, context-lost) so the FBO name
// cannot outlive the context.
//
// Centralizing the state here is what the GL test architecture
// cleanup plan calls for: "helper state keyed by current context
// with centralized reset". The state used to be four file-static
// globals in gl_helpers.cpp; it is now an instance with explicit
// lifecycle and a single owner per scope.
//
// A typical owner is the WglContext in tests and the Renderer in
// production. The free static API on GlHelpers (bindScratchFramebuffer,
// unbindScratchFramebuffer, shutdownScratchFbo) wraps a single
// process-wide instance and is the right entry point for callers
// that do not own a context.
class ScratchFbo {
public:
    ScratchFbo() = default;
    ~ScratchFbo();

    ScratchFbo(const ScratchFbo&) = delete;
    ScratchFbo& operator=(const ScratchFbo&) = delete;
    ScratchFbo(ScratchFbo&& other) noexcept;
    ScratchFbo& operator=(ScratchFbo&& other) noexcept;

    // Bind a texture to the scratch FBO and make it the current
    // draw/read target. The previous read and draw FBO bindings
    // are saved and restored by unbind(). Returns false if the
    // texture_id is 0 or the FBO cannot be created.
    bool bind(GLuint texture_id);

    // Restore the bindings saved by bind(). No-op if the scratch
    // FBO is not currently bound.
    void unbind();

    // Force-destroy the underlying FBO and reset all state. Call
    // this from every context init/destroy and context-lost path.
    void destroy();

    // Destroy and reset the debug create count. Tests call this to
    // get a clean slate before each case.
    void shutdownForTest();

    [[nodiscard]] GLuint fboId() const { return m_fbo; }
    [[nodiscard]] bool isBound() const { return m_in_use; }
    [[nodiscard]] std::uint32_t debugCreateCount() const { return m_create_count; }

private:
    bool ensureCreated();

    GLuint m_fbo = 0u;
    GLint m_prev_read_fbo = 0;
    GLint m_prev_draw_fbo = 0;
    bool m_in_use = false;
    std::uint32_t m_create_count = 0u;
};

}  // namespace AnimationAPP
