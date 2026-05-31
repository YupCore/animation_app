#pragma once

#include "core/gl_includes.h"

namespace AnimationAPP {

class Framebuffer;

class GlRenderDevice {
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

    [[nodiscard]] static bool acquireSharedState();
    [[nodiscard]] static bool recreateSharedState();
    static void releaseSharedState();
    [[nodiscard]] static bool sharedStateReady();

    static void bindFramebuffer(
        const Framebuffer& framebuffer,
        bool set_viewport = true,
        GLenum bind_mode = GL_FRAMEBUFFER);
    static void bindDefaultFramebuffer(
        int viewport_width = 0,
        int viewport_height = 0,
        GLenum bind_mode = GL_FRAMEBUFFER);
    static void setViewport(int x, int y, int width, int height);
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

    static void setOverwriteState(bool framebuffer_srgb);
    static void setAlphaOverBlendState(bool framebuffer_srgb = false);
    static void setPremultipliedAlphaOverBlendState(bool framebuffer_srgb = false);
    static void setAdditiveBlendState(bool framebuffer_srgb = false);
    static void setMaxBlendState(bool framebuffer_srgb = false);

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
    static void pushDebugGroup(const char* label);
    static void popDebugGroup();
    static void labelObject(GLenum identifier, GLuint name, const char* label);
    static void drawFullscreenTriangle();
};

// Phase 2 migration debt:
// RasterPaintPass, ThumbnailRenderer, AlphaBoundsGpuReducer, CompositionRenderer,
// and PaintLayerRuntime still own raw GL flows for brush-specific work, blits, or
// readback. New simple pass work should route state/texture/scissor/draw through
// GlRenderDevice instead of reintroducing ad hoc helpers.

} // namespace AnimationAPP
