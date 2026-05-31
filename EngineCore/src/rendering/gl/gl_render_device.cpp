#include "rendering/gl/gl_render_device.h"

#include "platform/log.h"
#include "rendering/gl/framebuffer.h"
#include "rendering/render_debug.h"

#include <vector>

namespace AnimationAPP {

namespace {

struct GlRenderDeviceSharedState {
    GLuint fullscreen_triangle_vao = 0;
    int acquire_count = 0;
};

GlRenderDeviceSharedState& shared_state() {
    static GlRenderDeviceSharedState state;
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

[[nodiscard]] bool ensure_fullscreen_triangle() {
    GlRenderDeviceSharedState& state = shared_state();
    if (state.fullscreen_triangle_vao != 0) {
        return true;
    }
    glGenVertexArrays(1, &state.fullscreen_triangle_vao);
    return state.fullscreen_triangle_vao != 0;
}

void destroy_fullscreen_triangle() {
    GlRenderDeviceSharedState& state = shared_state();
    if (state.fullscreen_triangle_vao != 0) {
        glDeleteVertexArrays(1, &state.fullscreen_triangle_vao);
        state.fullscreen_triangle_vao = 0;
    }
}

} // namespace

bool GlRenderDevice::acquireSharedState() {
    if (!ensure_fullscreen_triangle()) {
        return false;
    }
    ++shared_state().acquire_count;
    return true;
}

bool GlRenderDevice::recreateSharedState() {
    if (shared_state().acquire_count <= 0) {
        ENGINE_LOG_ERROR(
            "GlRenderDevice::recreateSharedState - shared state not acquired");
        destroy_fullscreen_triangle();
        return false;
    }
    destroy_fullscreen_triangle();
    return ensure_fullscreen_triangle();
}

void GlRenderDevice::releaseSharedState() {
    GlRenderDeviceSharedState& state = shared_state();
    if (state.acquire_count <= 0) {
        destroy_fullscreen_triangle();
        return;
    }
    --state.acquire_count;
    if (state.acquire_count == 0) {
        destroy_fullscreen_triangle();
    }
}

bool GlRenderDevice::sharedStateReady() {
    const GlRenderDeviceSharedState& state = shared_state();
    return state.acquire_count > 0 && state.fullscreen_triangle_vao != 0;
}

void GlRenderDevice::bindFramebuffer(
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

void GlRenderDevice::bindDefaultFramebuffer(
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

void GlRenderDevice::setViewport(int x, int y, int width, int height) {
    glViewport(x, y, width, height);
}

void GlRenderDevice::clearFramebuffer(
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

void GlRenderDevice::clearBoundBuffers(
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

void GlRenderDevice::setOverwriteState(bool framebuffer_srgb) {
    set_capability(GL_BLEND, false);
    apply_common_draw_state(framebuffer_srgb);
}

void GlRenderDevice::setAlphaOverBlendState(bool framebuffer_srgb) {
    set_capability(GL_BLEND, true);
    glBlendFuncSeparate(
        GL_SRC_ALPHA,
        GL_ONE_MINUS_SRC_ALPHA,
        GL_ONE,
        GL_ONE_MINUS_SRC_ALPHA);
    glBlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD);
    apply_common_draw_state(framebuffer_srgb);
}

void GlRenderDevice::setPremultipliedAlphaOverBlendState(bool framebuffer_srgb) {
    set_capability(GL_BLEND, true);
    glBlendFuncSeparate(
        GL_ONE,
        GL_ONE_MINUS_SRC_ALPHA,
        GL_ONE,
        GL_ONE_MINUS_SRC_ALPHA);
    glBlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD);
    apply_common_draw_state(framebuffer_srgb);
}

void GlRenderDevice::setAdditiveBlendState(bool framebuffer_srgb) {
    set_capability(GL_BLEND, true);
    glBlendFunc(GL_ONE, GL_ONE);
    glBlendEquation(GL_FUNC_ADD);
    apply_common_draw_state(framebuffer_srgb);
}

void GlRenderDevice::setMaxBlendState(bool framebuffer_srgb) {
    set_capability(GL_BLEND, true);
    glBlendFunc(GL_ONE, GL_ONE);
    glBlendEquation(GL_MAX);
    apply_common_draw_state(framebuffer_srgb);
}

void GlRenderDevice::bindTexture2D(GLuint unit, GLuint texture_id) {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, texture_id);
}

void GlRenderDevice::bindTextureArray(GLuint unit, GLuint texture_id) {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D_ARRAY, texture_id);
}

GlRenderDevice::GlRect GlRenderDevice::topLeftRectToGlRect(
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

void GlRenderDevice::setScissorRect(GLint x, GLint y, GLsizei width, GLsizei height) {
    set_capability(GL_SCISSOR_TEST, true);
    glScissor(x, y, width, height);
}

void GlRenderDevice::enableTopLeftScissor(
    int target_height,
    int x,
    int y,
    int width,
    int height) {
    const GlRect rect = topLeftRectToGlRect(target_height, x, y, width, height);
    setScissorRect(rect.x, rect.y, rect.width, rect.height);
}

void GlRenderDevice::disableScissor() {
    set_capability(GL_SCISSOR_TEST, false);
}

void GlRenderDevice::clearColorBuffer(float r, float g, float b, float a) {
    clearBoundBuffers(r, g, b, a, false);
}

void GlRenderDevice::pushDebugGroup(const char* label) {
    render_debug_push_gl_group(label);
}

void GlRenderDevice::popDebugGroup() {
    render_debug_pop_gl_group();
}

void GlRenderDevice::labelObject(GLenum identifier, GLuint name, const char* label) {
    render_debug_label_gl_object(identifier, name, label);
}

void GlRenderDevice::drawFullscreenTriangle() {
    if (!sharedStateReady()) {
        ENGINE_LOG_ERROR(
            "GlRenderDevice::drawFullscreenTriangle - shared state not acquired");
        return;
    }

    const GLuint vao = shared_state().fullscreen_triangle_vao;
    glBindVertexArray(vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
}

} // namespace AnimationAPP
