#include "rendering/gl/pass_state.h"

namespace AnimationAPP::gl_pass {

namespace {

void set_capability(GLenum cap, bool enabled) {
    if (enabled) {
        glEnable(cap);
    } else {
        glDisable(cap);
    }
}

} // namespace

void setOverwriteState(bool framebuffer_srgb) {
    set_capability(GL_BLEND, false);
    set_capability(GL_SCISSOR_TEST, false);
    set_capability(GL_DEPTH_TEST, false);
    set_capability(GL_CULL_FACE, false);
    set_capability(GL_FRAMEBUFFER_SRGB, framebuffer_srgb);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
}

void setAlphaOverBlendState() {
    set_capability(GL_BLEND, true);
    glBlendFuncSeparate(
        GL_SRC_ALPHA,
        GL_ONE_MINUS_SRC_ALPHA,
        GL_ONE,
        GL_ONE_MINUS_SRC_ALPHA);
    glBlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD);
}

void setPremultipliedAlphaOverBlendState() {
    set_capability(GL_BLEND, true);
    glBlendFuncSeparate(
        GL_ONE,
        GL_ONE_MINUS_SRC_ALPHA,
        GL_ONE,
        GL_ONE_MINUS_SRC_ALPHA);
    glBlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD);
}

void setAdditiveBlendState() {
    set_capability(GL_BLEND, true);
    glBlendFunc(GL_ONE, GL_ONE);
    glBlendEquation(GL_FUNC_ADD);
}

void setMaxBlendState() {
    set_capability(GL_BLEND, true);
    glBlendFunc(GL_ONE, GL_ONE);
    glBlendEquation(GL_MAX);
}

void bindTexture2D(GLuint unit, GLuint texture_id) {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, texture_id);
}

void bindTextureArray(GLuint unit, GLuint texture_id) {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D_ARRAY, texture_id);
}

GlRect topLeftRectToGlRect(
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

void enableTopLeftScissor(
    int target_height,
    int x,
    int y,
    int width,
    int height) {
    set_capability(GL_SCISSOR_TEST, true);
    const GlRect rect = topLeftRectToGlRect(target_height, x, y, width, height);
    glScissor(rect.x, rect.y, rect.width, rect.height);
}

void disableScissor() {
    set_capability(GL_SCISSOR_TEST, false);
}

} // namespace AnimationAPP::gl_pass
