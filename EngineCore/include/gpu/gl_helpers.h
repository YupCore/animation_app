#pragma once

#include "gpu/gl_includes.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace AnimationAPP {

class Framebuffer;
class FullscreenTriangle;
class Texture;
struct ReadbackBuffer;

class GlHelpers {
public:
    inline constexpr static GLuint kSourceTextureUnit = 0u;
    inline constexpr static GLuint kBrushTextureUnit = 0u;
    inline constexpr static GLuint kScratchTextureUnit = 1u;
    inline constexpr static GLuint kNoiseTextureUnit = 2u;
    inline constexpr static GLuint kMaskTextureUnit = 2u;
    inline constexpr static GLuint kMaskTextureArrayUnit = 3u;
    inline constexpr static GLuint kCanvasStateTextureUnit = 6u;
    inline constexpr static GLuint kSmudgeStateTextureUnit = 7u;
    inline constexpr static GLuint kSmudgeStateValidTextureUnit = 8u;

    struct GlRect {
        GLint x = 0;
        GLint y = 0;
        GLsizei width = 0;
        GLsizei height = 0;
    };

    // Maximum color attachments supported on any FBO. Sized to the common
    // hardware maximum (GL_MAX_COLOR_ATTACHMENTS == 8) and used as the bound
    // for the stack-allocated draw-buffer list in bindFramebuffer.
    inline constexpr static std::size_t kMaxFramebufferColorAttachments = 8;

    // Binds `framebuffer` and (optionally) sets the viewport to match its
    // dimensions. The framebuffer is left bound on return -- callers that
    // need the default framebuffer must call bindDefaultFramebuffer() next.
    // See the "FBO restore rule" comment above.
    static void bindFramebuffer(
        const Framebuffer& framebuffer,
        bool set_viewport = true,
        GLenum bind_mode = GL_FRAMEBUFFER);

    // Binds the default framebuffer (FBO 0). This is the only documented
    // way to land at FBO 0 from a helper that bound a non-default FBO. See
    // the "FBO restore rule" comment above.
    static void bindDefaultFramebuffer(
        int viewport_width = 0,
        int viewport_height = 0,
        GLenum bind_mode = GL_FRAMEBUFFER);
    static void setViewport(int x, int y, int width, int height);

    // Documented exception to the FBO restore rule. After clearing, this
    // helper binds the default framebuffer (FBO 0) because the typical
    // caller has no further GL work on the cleared FBO.
    static void clearFramebuffer(
        const Framebuffer& framebuffer,
        float r,
        float g,
        float b,
        float a);
    static void clearBoundBuffers(
        float r,
        float g,
        float b,
        float a,
        bool clear_depth = false);

    static void setOverwriteState();
    static void setAlphaOverBlendState();
    static void setPremultipliedAlphaOverBlendState();
    static void setAdditiveBlendState();
    static void setMaxBlendState();

    static void bindTexture2D(GLuint unit, GLuint texture_id);
    static void bindTextureArray(GLuint unit, GLuint texture_id);

    [[nodiscard]] static GlRect topLeftRectToGlRect(
        int target_height,
        int x,
        int y,
        int width,
        int height);
    static void setScissorRect(GLint x, GLint y, GLsizei width, GLsizei height);
    static void enableTopLeftScissor(
        int target_height,
        int x,
        int y,
        int width,
        int height);
    static void disableScissor();

    static void clearColorBuffer(float r, float g, float b, float a);

    // Clears a single color attachment of the currently bound FBO to the
    // given RGBA value. Use this when an FBO has multiple color attachments
    // and only one (or a subset) needs to be cleared without disturbing the
    // rest.
    static void clearColorAttachment(
        GLint attachment,
        float r,
        float g,
        float b,
        float a);

    // Returns the completeness status of the currently bound framebuffer
    // (GL_FRAMEBUFFER). Wrap glCheckFramebufferStatus so callers in passes
    // and composition code do not have to reach into raw GL.
    [[nodiscard]] static GLenum checkBoundFramebuffer();

    static void pushDebugGroup(const char* label);
    static void popDebugGroup();
    static void labelObject(GLenum identifier, GLuint name, const char* label);
    enum class BlendMode {
        Overwrite,
        AlphaOver,
        PremultipliedAlphaOver,
        Additive,
        Max,
    };

    struct FullscreenTextureBinding {
        GLuint unit;
        GLuint texture_id;
    };

    // Fullscreen pass helper. The caller owns the FullscreenTriangle and its
    // backing VAO; helpers do not own or share any global fullscreen state.
    static bool runFullscreenPass(
        const FullscreenTriangle& triangle,
        const Framebuffer& target,
        BlendMode blend,
        const FullscreenTextureBinding* bindings,
        std::size_t binding_count,
        const std::function<void()>& setup_and_draw);

    // Framebuffer readback. These helpers bind the source FBO to
    // GL_READ_FRAMEBUFFER and leave it bound on return -- including on
    // failure. Callers that need a clean default framebuffer must call
    // bindDefaultFramebuffer() next. See the "FBO restore rule" comment
    // above.
    static bool readFramebufferRgba8TopToBottom(
        const Framebuffer& src,
        ReadbackBuffer& scratch,
        void* dst,
        int stride);

    // Flipped readback. The caller owns `flipped_dst` and must size it to
    // match `src` (call ensure_framebuffer_target with the same desc the
    // source uses). The helper blits `src` into `flipped_dst` with a
    // negative source Y, which inverts the GL bottom-origin rows so the
    // flipped FBO reads out in display top-to-bottom order. After the
    // blit, glReadPixels(0, 0, w, h, ...) on `flipped_dst` returns the
    // full frame as one read instead of N row copies. dst_stride must
    // hold width * bytes_per_pixel bytes per row.
    static bool readFramebufferRgba8FlippedTopToBottom(
        const Framebuffer& src,
        Framebuffer& flipped_dst,
        void* dst,
        int dst_stride);

    static bool readFramebufferFloatRgbaRect(
        const Framebuffer& src,
        int x,
        int y,
        int width,
        int height,
        float* out);
    static bool readFramebufferHalfFloatRgbaRect(
        const Framebuffer& src,
        int x,
        int y,
        int width,
        int height,
        std::uint16_t* out);

    static bool readFramebufferFloatRgbaPixel(
        const Framebuffer& src,
        int x,
        int y,
        float* out);

    static bool uploadTextureHalfFloatRgbaRect(
        const Texture& texture,
        int x,
        int y,
        int width,
        int height,
        const std::uint16_t* data);

    // Framebuffer blit / copy. These helpers use separate READ/DRAW
    // bindings and leave the destination FBO bound to GL_DRAW_FRAMEBUFFER
    // (and src to GL_READ_FRAMEBUFFER) on return. The caller is
    // responsible for bindDefaultFramebuffer() if it needs FBO 0. See the
    // "FBO restore rule" comment above.
    static bool copyFramebufferColor(
        const Framebuffer& src,
        Framebuffer& dst);

    static bool blitFramebufferColor(
        const Framebuffer& src,
        int src_x,
        int src_y,
        int src_w,
        int src_h,
        const Framebuffer& dst,
        int dst_x,
        int dst_y,
        int dst_w,
        int dst_h,
        GLenum filter = GL_NEAREST);

    // -----------------------------------------------------------------------
    // Shared scratch framebuffer (single FBO reused across texture
    // clear/read/probe paths instead of glGen/glDelete per call).
    //
    // bindScratchFramebuffer attaches `texture_id` to GL_COLOR_ATTACHMENT0 of
    // a lazily-created scratch FBO bound as GL_FRAMEBUFFER. It saves the
    // previous read/draw framebuffer bindings so they can be restored by
    // unbindScratchFramebuffer(). Bind/unbind do not nest; the helper is
    // intended for short-lived scopes within a single function.
    //
    // Returns false if the texture_id is zero or the scratch FBO cannot be
    // created.
    // -----------------------------------------------------------------------
    [[nodiscard]] static bool bindScratchFramebuffer(GLuint texture_id);
    static void unbindScratchFramebuffer();

    // Releases the scratch FBO. Renderer::shutdown calls this; tests can call
    // it manually for clean teardown.
    static void shutdownScratchFbo();
    static void debugResetScratchFboStatsForTest();
    [[nodiscard]] static std::uint32_t debugScratchFboCreateCountForTest();

    // High-level Texture helpers that share the scratch FBO. Both no-op on
    // invalid or non-GL_TEXTURE_2D textures.
    static void clearTexture2D(
        const Texture& texture,
        float r,
        float g,
        float b,
        float a);
    [[nodiscard]] static std::vector<unsigned char> readTexture2D(
        const Texture& texture,
        int x,
        int y,
        int width,
        int height);
};

// ---------------------------------------------------------------------------
// FBO restore rule
//
// FBO-mutating helpers bind the requested target and leave it bound on
// return. Callers that need a clean default framebuffer call
// GlHelpers::bindDefaultFramebuffer() themselves. The only documented
// exception is GlHelpers::clearFramebuffer, a one-shot, no-follow-up-draw
// helper that restores to FBO 0 because the caller's next step is typically
// "do something else".
//
// The motivation is to eliminate the old "helper secretly restores FBO 0"
// ambiguity. There is exactly one way to land at FBO 0 now: an explicit
// bindDefaultFramebuffer() call (or the GL_FRAMEBUFFER create/destroy
// cleanup in Framebuffer::create).
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// RAII state helpers
//
// Every pass that mutates blend / scissor / pixel-store / FBO state is
// expected to do it through one of these Scoped* types. The constructors
// capture the current GL state, the destructors restore it. This replaces
// the old "call enable() then draw() then call disable()" pairing which
// silently leaks state when an early return or exception skips the disable.
// ---------------------------------------------------------------------------

// Saves GL_PACK_ALIGNMENT, sets the requested value, restores on destruction.
class ScopedPackAlignment {
public:
    explicit ScopedPackAlignment(GLint alignment);
    ~ScopedPackAlignment();

    ScopedPackAlignment(const ScopedPackAlignment&) = delete;
    ScopedPackAlignment& operator=(const ScopedPackAlignment&) = delete;

private:
    GLint m_previous;
};

// Saves GL_UNPACK_ALIGNMENT, sets the requested value, restores on destruction.
class ScopedUnpackAlignment {
public:
    explicit ScopedUnpackAlignment(GLint alignment);
    ~ScopedUnpackAlignment();

    ScopedUnpackAlignment(const ScopedUnpackAlignment&) = delete;
    ScopedUnpackAlignment& operator=(const ScopedUnpackAlignment&) = delete;

private:
    GLint m_previous;
};

// Saves the current binding for `target`, binds `buffer`, and restores the
// previous binding on destruction. Supported targets are GL_PIXEL_PACK_BUFFER,
// GL_PIXEL_UNPACK_BUFFER, GL_ARRAY_BUFFER, and GL_UNIFORM_BUFFER.
class ScopedBufferBinding {
public:
    ScopedBufferBinding(GLenum target, GLuint buffer);
    ~ScopedBufferBinding();

    ScopedBufferBinding(const ScopedBufferBinding&) = delete;
    ScopedBufferBinding& operator=(const ScopedBufferBinding&) = delete;
    ScopedBufferBinding(ScopedBufferBinding&& other) noexcept;
    ScopedBufferBinding& operator=(ScopedBufferBinding&& other) noexcept;

private:
    GLenum m_target;
    GLint m_previous;
    bool m_active;
};

// Saves GL_CURRENT_PROGRAM, binds `program`, and restores the previous program
// on destruction.
class ScopedProgram {
public:
    explicit ScopedProgram(GLuint program);
    ~ScopedProgram();

    ScopedProgram(const ScopedProgram&) = delete;
    ScopedProgram& operator=(const ScopedProgram&) = delete;
    ScopedProgram(ScopedProgram&& other) noexcept;
    ScopedProgram& operator=(ScopedProgram&& other) noexcept;

private:
    GLint m_previous;
    bool m_active;
};

// Enables scissor test, sets the rect, and on destruction restores the
// previous scissor enable state and the previous scissor box.
class ScopedScissor {
public:
    ScopedScissor(int target_height, int x, int y, int w, int h);
    ~ScopedScissor();

    ScopedScissor(const ScopedScissor&) = delete;
    ScopedScissor& operator=(const ScopedScissor&) = delete;
    ScopedScissor(ScopedScissor&& other) noexcept;
    ScopedScissor& operator=(ScopedScissor&& other) noexcept;

private:
    GLboolean m_was_enabled;
    GLint m_prev_x;
    GLint m_prev_y;
    GLsizei m_prev_w;
    GLsizei m_prev_h;
    bool m_active;
};

// Sets the blend state for the requested mode (including sRGB) and on
// destruction restores GL_BLEND enable, the blend funcs/equations, and
// GL_FRAMEBUFFER_SRGB.
class ScopedBlendState {
public:
    explicit ScopedBlendState(GlHelpers::BlendMode mode);
    ~ScopedBlendState();

    ScopedBlendState(const ScopedBlendState&) = delete;
    ScopedBlendState& operator=(const ScopedBlendState&) = delete;
    ScopedBlendState(ScopedBlendState&& other) noexcept;
    ScopedBlendState& operator=(ScopedBlendState&& other) noexcept;

private:
    GLboolean m_was_blend_enabled;
    GLboolean m_was_scissor_enabled;
    GLboolean m_was_depth_enabled;
    GLboolean m_was_cull_enabled;
    GLboolean m_was_srgb_enabled;
    GLint m_prev_src_rgb;
    GLint m_prev_dst_rgb;
    GLint m_prev_src_alpha;
    GLint m_prev_dst_alpha;
    GLint m_prev_equation_rgb;
    GLint m_prev_equation_alpha;
    GLboolean m_prev_color_mask[4];
    bool m_active;
};

// Disables scissor/depth/cull, sets color mask to all-true, and on
// destruction restores each capability and the color mask.
class ScopedCommonDrawState {
public:
    explicit ScopedCommonDrawState(bool scissor_enabled = false);
    ~ScopedCommonDrawState();

    ScopedCommonDrawState(const ScopedCommonDrawState&) = delete;
    ScopedCommonDrawState& operator=(const ScopedCommonDrawState&) = delete;
    ScopedCommonDrawState(ScopedCommonDrawState&& other) noexcept;
    ScopedCommonDrawState& operator=(ScopedCommonDrawState&& other) noexcept;

private:
    GLboolean m_was_scissor_enabled;
    GLboolean m_was_depth_enabled;
    GLboolean m_was_cull_enabled;
    GLboolean m_prev_color_mask[4];
    bool m_active;
};

// Binds the FBO at construction and restores the previous read/draw
// framebuffer bindings and viewport at destruction. Use this for helpers that
// need a temporary framebuffer binding without leaking the target/viewport.
class ScopedFramebuffer {
public:
    explicit ScopedFramebuffer(
        const Framebuffer& fbo,
        GLenum bind_mode = GL_FRAMEBUFFER,
        bool set_viewport = true);
    ~ScopedFramebuffer();

    ScopedFramebuffer(const ScopedFramebuffer&) = delete;
    ScopedFramebuffer& operator=(const ScopedFramebuffer&) = delete;
    ScopedFramebuffer(ScopedFramebuffer&& other) noexcept;
    ScopedFramebuffer& operator=(ScopedFramebuffer&& other) noexcept;

private:
    GLint m_prev_read_fbo;
    GLint m_prev_draw_fbo;
    GLint m_prev_viewport[4];
    bool m_active;
};

// Binds the shared scratch FBO with `texture_id` attached to
// GL_COLOR_ATTACHMENT0 at construction and unbinds it at destruction. This
// mirrors the ScopedPackAlignment / ScopedBlendState family: the previous
// read/draw framebuffer bindings are saved internally and restored even if
// the caller takes an early return. The constructor returns success via
// `bound()`; on failure the destructor is a no-op. Do not nest two
// ScopedScratchFbo instances in the same scope.
class ScopedScratchFbo {
public:
    explicit ScopedScratchFbo(GLuint texture_id);
    ~ScopedScratchFbo();

    ScopedScratchFbo(const ScopedScratchFbo&) = delete;
    ScopedScratchFbo& operator=(const ScopedScratchFbo&) = delete;
    ScopedScratchFbo(ScopedScratchFbo&& other) noexcept;
    ScopedScratchFbo& operator=(ScopedScratchFbo&& other) noexcept;

    [[nodiscard]] bool bound() const { return m_bound; }

private:
    bool m_bound;
};

} // namespace AnimationAPP
