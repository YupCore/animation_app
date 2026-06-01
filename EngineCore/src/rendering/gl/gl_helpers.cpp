#include "rendering/gl/gl_helpers.h"

#include "platform/log.h"
#include "rendering/gl/framebuffer.h"
#include "rendering/gl/fullscreen_triangle.h"
#include "rendering/presentation/readback_buffer.h"
#include "rendering/render_debug.h"

#include <vector>

namespace AnimationAPP {

namespace {

struct GlHelpersSharedState {
    GLuint fullscreen_triangle_vao = 0;
    int acquire_count = 0;
};

GlHelpersSharedState& shared_state() {
    static GlHelpersSharedState state;
    return state;
}

void set_capability(GLenum cap, bool enabled) {
    if (enabled) {
        glEnable(cap);
    } else {
        glDisable(cap);
    }
}

void apply_common_draw_state(bool framebuffer_srgb) {
    set_capability(GL_SCISSOR_TEST, false);
    set_capability(GL_DEPTH_TEST, false);
    set_capability(GL_CULL_FACE, false);
    set_capability(GL_FRAMEBUFFER_SRGB, framebuffer_srgb);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
}

void apply_blend_state(
    bool framebuffer_srgb,
    GLenum src_rgb,
    GLenum dst_rgb,
    GLenum src_alpha,
    GLenum dst_alpha,
    GLenum rgb_equation,
    GLenum alpha_equation) {
    set_capability(GL_BLEND, true);
    glBlendFuncSeparate(src_rgb, dst_rgb, src_alpha, dst_alpha);
    glBlendEquationSeparate(rgb_equation, alpha_equation);
    apply_common_draw_state(framebuffer_srgb);
}

[[nodiscard]] bool ensure_fullscreen_triangle() {
    GlHelpersSharedState& state = shared_state();
    if (state.fullscreen_triangle_vao != 0) {
        return true;
    }
    glGenVertexArrays(1, &state.fullscreen_triangle_vao);
    return state.fullscreen_triangle_vao != 0;
}

void destroy_fullscreen_triangle() {
    GlHelpersSharedState& state = shared_state();
    if (state.fullscreen_triangle_vao != 0) {
        glDeleteVertexArrays(1, &state.fullscreen_triangle_vao);
        state.fullscreen_triangle_vao = 0;
    }
}

namespace {

void apply_blend_mode(GlHelpers::BlendMode mode) {
    switch (mode) {
        case GlHelpers::BlendMode::Overwrite:
            GlHelpers::setOverwriteState(false);
            break;
        case GlHelpers::BlendMode::AlphaOver:
            GlHelpers::setAlphaOverBlendState(false);
            break;
        case GlHelpers::BlendMode::PremultipliedAlphaOver:
            GlHelpers::setPremultipliedAlphaOverBlendState(false);
            break;
        case GlHelpers::BlendMode::Additive:
            GlHelpers::setAdditiveBlendState(false);
            break;
        case GlHelpers::BlendMode::Max:
            GlHelpers::setMaxBlendState(false);
            break;
    }
}

} // namespace

bool GlHelpers::acquireSharedState() {
    if (!ensure_fullscreen_triangle()) {
        return false;
    }
    ++shared_state().acquire_count;
    return true;
}

bool GlHelpers::recreateSharedState() {
    if (shared_state().acquire_count <= 0) {
        ENGINE_LOG_ERROR(
            "GlHelpers::recreateSharedState - shared state not acquired");
        destroy_fullscreen_triangle();
        return false;
    }
    destroy_fullscreen_triangle();
    return ensure_fullscreen_triangle();
}

void GlHelpers::releaseSharedState() {
    GlHelpersSharedState& state = shared_state();
    if (state.acquire_count <= 0) {
        destroy_fullscreen_triangle();
        return;
    }
    --state.acquire_count;
    if (state.acquire_count == 0) {
        destroy_fullscreen_triangle();
    }
}

bool GlHelpers::sharedStateReady() {
    const GlHelpersSharedState& state = shared_state();
    return state.acquire_count > 0 && state.fullscreen_triangle_vao != 0;
}

void GlHelpers::bindFramebuffer(
    const Framebuffer& framebuffer,
    bool set_viewport,
    GLenum bind_mode) {
    if (!framebuffer.isValid()) {
        return;
    }

    glBindFramebuffer(bind_mode, framebuffer.getID());
    if (bind_mode == GL_FRAMEBUFFER || bind_mode == GL_DRAW_FRAMEBUFFER) {
        const size_t attachment_count = framebuffer.getColorAttachmentCount();
        std::vector<GLenum> draw_buffers;
        draw_buffers.reserve(attachment_count);
        for (size_t i = 0; i < attachment_count; ++i) {
            draw_buffers.push_back(static_cast<GLenum>(GL_COLOR_ATTACHMENT0 + i));
        }
        glDrawBuffers(
            static_cast<GLsizei>(draw_buffers.size()),
            draw_buffers.data());
    }
    if (set_viewport &&
        (bind_mode == GL_FRAMEBUFFER || bind_mode == GL_DRAW_FRAMEBUFFER)) {
        glViewport(0, 0, framebuffer.getWidth(), framebuffer.getHeight());
    }
}

void GlHelpers::bindDefaultFramebuffer(
    int viewport_width,
    int viewport_height,
    GLenum bind_mode) {
    glBindFramebuffer(bind_mode, 0);
    if ((bind_mode == GL_FRAMEBUFFER || bind_mode == GL_DRAW_FRAMEBUFFER) &&
        viewport_width > 0 &&
        viewport_height > 0) {
        glViewport(0, 0, viewport_width, viewport_height);
    }
}

void GlHelpers::setViewport(int x, int y, int width, int height) {
    glViewport(x, y, width, height);
}

void GlHelpers::clearFramebuffer(
    const Framebuffer& framebuffer,
    float r,
    float g,
    float b,
    float a) {
    if (!framebuffer.isValid()) {
        return;
    }

    bindFramebuffer(framebuffer, false, GL_FRAMEBUFFER);
    clearBoundBuffers(r, g, b, a, framebuffer.getDesc().with_depth);
    bindDefaultFramebuffer();
}

void GlHelpers::clearBoundBuffers(
    float r,
    float g,
    float b,
    float a,
    bool clear_depth) {
    glClearColor(r, g, b, a);
    GLbitfield clear_bits = GL_COLOR_BUFFER_BIT;
    if (clear_depth) {
        clear_bits |= GL_DEPTH_BUFFER_BIT;
    }
    glClear(clear_bits);
}

void GlHelpers::setOverwriteState(bool framebuffer_srgb) {
    set_capability(GL_BLEND, false);
    apply_common_draw_state(framebuffer_srgb);
}

void GlHelpers::setAlphaOverBlendState(bool framebuffer_srgb) {
    apply_blend_state(
        framebuffer_srgb,
        GL_SRC_ALPHA,
        GL_ONE_MINUS_SRC_ALPHA,
        GL_ONE,
        GL_ONE_MINUS_SRC_ALPHA,
        GL_FUNC_ADD,
        GL_FUNC_ADD);
}

void GlHelpers::setPremultipliedAlphaOverBlendState(bool framebuffer_srgb) {
    apply_blend_state(
        framebuffer_srgb,
        GL_ONE,
        GL_ONE_MINUS_SRC_ALPHA,
        GL_ONE,
        GL_ONE_MINUS_SRC_ALPHA,
        GL_FUNC_ADD,
        GL_FUNC_ADD);
}

void GlHelpers::setAdditiveBlendState(bool framebuffer_srgb) {
    apply_blend_state(
        framebuffer_srgb,
        GL_ONE,
        GL_ONE,
        GL_ONE,
        GL_ONE,
        GL_FUNC_ADD,
        GL_FUNC_ADD);
}

void GlHelpers::setMaxBlendState(bool framebuffer_srgb) {
    apply_blend_state(
        framebuffer_srgb,
        GL_ONE,
        GL_ONE,
        GL_ONE,
        GL_ONE,
        GL_MAX,
        GL_MAX);
}

void GlHelpers::bindTexture2D(GLuint unit, GLuint texture_id) {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, texture_id);
}

void GlHelpers::bindTextureArray(GLuint unit, GLuint texture_id) {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D_ARRAY, texture_id);
}

GlHelpers::GlRect GlHelpers::topLeftRectToGlRect(
    int target_height,
    int x,
    int y,
    int width,
    int height) {
    return GlRect{
        static_cast<GLint>(x),
        static_cast<GLint>(target_height - y - height),
        static_cast<GLsizei>(width),
        static_cast<GLsizei>(height),
    };
}

void GlHelpers::setScissorRect(GLint x, GLint y, GLsizei width, GLsizei height) {
    set_capability(GL_SCISSOR_TEST, true);
    glScissor(x, y, width, height);
}

void GlHelpers::enableTopLeftScissor(
    int target_height,
    int x,
    int y,
    int width,
    int height) {
    const GlRect rect = topLeftRectToGlRect(target_height, x, y, width, height);
    setScissorRect(rect.x, rect.y, rect.width, rect.height);
}

void GlHelpers::disableScissor() {
    set_capability(GL_SCISSOR_TEST, false);
}

void GlHelpers::clearColorBuffer(float r, float g, float b, float a) {
    clearBoundBuffers(r, g, b, a, false);
}

void GlHelpers::pushDebugGroup(const char* label) {
    render_debug_push_gl_group(label);
}

void GlHelpers::popDebugGroup() {
    render_debug_pop_gl_group();
}

void GlHelpers::labelObject(GLenum identifier, GLuint name, const char* label) {
    render_debug_label_gl_object(identifier, name, label);
}

void GlHelpers::drawFullscreenTriangle() {
    if (!sharedStateReady()) {
        ENGINE_LOG_ERROR(
            "GlHelpers::drawFullscreenTriangle - shared state not acquired");
        return;
    }

    const GLuint vao = shared_state().fullscreen_triangle_vao;
    glBindVertexArray(vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
}

// -----------------------------------------------------------------------
// Fullscreen pass execution
// -----------------------------------------------------------------------

bool GlHelpers::runFullscreenPass(
    const Framebuffer& target,
    BlendMode blend,
    const FullscreenTextureBinding* bindings,
    std::size_t binding_count,
    const std::function<void()>& setup_and_draw)
{
    if (!sharedStateReady()) return false;
    if (!target.isValid()) return false;

    bindFramebuffer(target, true);
    apply_blend_mode(blend);
    for (std::size_t i = 0; i < binding_count; ++i) {
        bindTexture2D(bindings[i].unit, bindings[i].texture_id);
    }
    setup_and_draw();
    drawFullscreenTriangle();
    return true;
}

bool GlHelpers::runFullscreenPass(
    const FullscreenTriangle& triangle,
    const Framebuffer& target,
    BlendMode blend,
    const FullscreenTextureBinding* bindings,
    std::size_t binding_count,
    const std::function<void()>& setup_and_draw)
{
    if (!triangle.isValid()) return false;
    if (!target.isValid()) return false;

    bindFramebuffer(target, true);
    apply_blend_mode(blend);
    for (std::size_t i = 0; i < binding_count; ++i) {
        bindTexture2D(bindings[i].unit, bindings[i].texture_id);
    }
    setup_and_draw();
    triangle.draw();
    return true;
}

// -----------------------------------------------------------------------
// Framebuffer readback
// -----------------------------------------------------------------------

bool GlHelpers::readFramebufferRgba8TopToBottom(
    const Framebuffer& src,
    ReadbackBuffer& scratch,
    void* dst,
    int stride)
{
    if (!dst || !src.isValid()) return false;

    const int w = src.getWidth();
    const int h = src.getHeight();
    if (w <= 0 || h <= 0) return false;

    const int row_bytes = (stride > 0) ? stride : w * 4;

    glBindFramebuffer(GL_READ_FRAMEBUFFER, src.getID());
    glPixelStorei(GL_PACK_ALIGNMENT, 1);

    if (!scratch.ensure_size(w, h, 4)) {
        glPixelStorei(GL_PACK_ALIGNMENT, 4);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        return false;
    }
    std::uint8_t* pixels = scratch.data();
    if (!pixels) {
        glPixelStorei(GL_PACK_ALIGNMENT, 4);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        return false;
    }
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    const bool copied = scratch.copy_to(dst, w, h, 4, row_bytes);

    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    return copied;
}

bool GlHelpers::readFramebufferFloatRgbaRect(
    const Framebuffer& src,
    int x,
    int y,
    int width,
    int height,
    float* out)
{
    if (!out || !src.isValid()) return false;
    if (width <= 0 || height <= 0) return false;

    glBindFramebuffer(GL_READ_FRAMEBUFFER, src.getID());
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(x, y, width, height, GL_RGBA, GL_FLOAT, out);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    return true;
}

bool GlHelpers::readFramebufferFloatRgbaPixel(
    const Framebuffer& src,
    int x,
    int y,
    float* out)
{
    return readFramebufferFloatRgbaRect(src, x, y, 1, 1, out);
}

// -----------------------------------------------------------------------
// Framebuffer blit / copy
// -----------------------------------------------------------------------

bool GlHelpers::copyFramebufferColor(
    const Framebuffer& src,
    Framebuffer& dst)
{
    if (!src.isValid() || !dst.isValid()) return false;
    if (src.getWidth() != dst.getWidth() ||
        src.getHeight() != dst.getHeight()) {
        return false;
    }

    glBindFramebuffer(GL_READ_FRAMEBUFFER, src.getID());
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, dst.getID());
    glBlitFramebuffer(
        0, 0,
        src.getWidth(), src.getHeight(),
        0, 0,
        dst.getWidth(), dst.getHeight(),
        GL_COLOR_BUFFER_BIT,
        GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0u);
    return true;
}

bool GlHelpers::blitFramebufferColor(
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
    GLenum filter)
{
    if (!src.isValid() || !dst.isValid()) return false;

    glBindFramebuffer(GL_READ_FRAMEBUFFER, src.getID());
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, dst.getID());
    glBlitFramebuffer(
        src_x, src_y, src_x + src_w, src_y + src_h,
        dst_x, dst_y, dst_x + dst_w, dst_y + dst_h,
        GL_COLOR_BUFFER_BIT,
        filter);
    glBindFramebuffer(GL_FRAMEBUFFER, 0u);
    return true;
}

} // namespace AnimationAPP
