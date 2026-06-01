#pragma once

#include "core/gl_includes.h"

#include <cstddef>
#include <cstdint>
#include <functional>

namespace AnimationAPP {

class Framebuffer;
class FullscreenTriangle;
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

    [[nodiscard]] static bool acquireSharedState();
    [[nodiscard]] static bool recreateSharedState();
    static void releaseSharedState();
    [[nodiscard]] static bool sharedStateReady();
    static void drawFullscreenTriangle();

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

    // Fullscreen pass helper (uses shared VAO — requires acquired shared state)
    static bool runFullscreenPass(
        const Framebuffer& target,
        BlendMode blend,
        const FullscreenTextureBinding* bindings,
        std::size_t binding_count,
        const std::function<void()>& setup_and_draw);

    // Fullscreen pass helper with explicit FullscreenTriangle (own VAO)
    static bool runFullscreenPass(
        const FullscreenTriangle& triangle,
        const Framebuffer& target,
        BlendMode blend,
        const FullscreenTextureBinding* bindings,
        std::size_t binding_count,
        const std::function<void()>& setup_and_draw);

    // Framebuffer readback
    static bool readFramebufferRgba8TopToBottom(
        const Framebuffer& src,
        ReadbackBuffer& scratch,
        void* dst,
        int stride);

    static bool readFramebufferFloatRgbaRect(
        const Framebuffer& src,
        int x,
        int y,
        int width,
        int height,
        float* out);

    static bool readFramebufferFloatRgbaPixel(
        const Framebuffer& src,
        int x,
        int y,
        float* out);

    // Framebuffer blit / copy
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
};

} // namespace AnimationAPP
