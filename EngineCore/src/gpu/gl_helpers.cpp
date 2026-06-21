#include "gpu/gl_helpers.h"

#include "common/log.h"
#include "gpu/framebuffer.h"
#include "gpu/fullscreen_triangle.h"
#include "gpu/scratch_fbo.h"
#include "gpu/texture.h"
#include "rendering/presentation/readback_buffer.h"
#include "rendering/render_debug.h"

#include <array>
#include <cassert>

namespace AnimationAPP {
namespace {

void set_capability(GLenum cap, bool enabled) {
    if (enabled) {
        glEnable(cap);
    } else {
        glDisable(cap);
    }
}

void apply_common_draw_state() {
    set_capability(GL_SCISSOR_TEST, false);
    set_capability(GL_DEPTH_TEST, false);
    set_capability(GL_CULL_FACE, false);
    set_capability(GL_FRAMEBUFFER_SRGB, false);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
}

void apply_blend_state(
    GLenum src_rgb,
    GLenum dst_rgb,
    GLenum src_alpha,
    GLenum dst_alpha,
    GLenum rgb_equation,
    GLenum alpha_equation) {
    set_capability(GL_BLEND, true);
    glBlendFuncSeparate(src_rgb, dst_rgb, src_alpha, dst_alpha);
    glBlendEquationSeparate(rgb_equation, alpha_equation);
    apply_common_draw_state();
}

// Shared scratch framebuffer owner. One FBO is lazily created and
// reused for every texture clear/read/probe path. State previously
// lived in five file-static globals; it is now encapsulated in a
// ScratchFbo instance with explicit create / bind / unbind / destroy
// lifecycle. See gpu/scratch_fbo.h for the ownership contract.
ScratchFbo g_scratch_fbo;

} // namespace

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
        assert(attachment_count <= kMaxFramebufferColorAttachments);
        std::array<GLenum, kMaxFramebufferColorAttachments> draw_buffers{};
        for (size_t i = 0; i < attachment_count; ++i) {
            draw_buffers[i] = static_cast<GLenum>(GL_COLOR_ATTACHMENT0 + i);
        }
        glDrawBuffers(
            static_cast<GLsizei>(attachment_count),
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

void GlHelpers::setOverwriteState() {
    set_capability(GL_BLEND, false);
    apply_common_draw_state();
}

void GlHelpers::setAlphaOverBlendState() {
    apply_blend_state(
        GL_SRC_ALPHA,
        GL_ONE_MINUS_SRC_ALPHA,
        GL_ONE,
        GL_ONE_MINUS_SRC_ALPHA,
        GL_FUNC_ADD,
        GL_FUNC_ADD);
}

void GlHelpers::setPremultipliedAlphaOverBlendState() {
    apply_blend_state(
        GL_ONE,
        GL_ONE_MINUS_SRC_ALPHA,
        GL_ONE,
        GL_ONE_MINUS_SRC_ALPHA,
        GL_FUNC_ADD,
        GL_FUNC_ADD);
}

void GlHelpers::setAdditiveBlendState() {
    apply_blend_state(
        GL_ONE,
        GL_ONE,
        GL_ONE,
        GL_ONE,
        GL_FUNC_ADD,
        GL_FUNC_ADD);
}

void GlHelpers::setMaxBlendState() {
    apply_blend_state(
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

void GlHelpers::clearColorAttachment(
    GLint attachment,
    float r,
    float g,
    float b,
    float a) {
    const GLfloat value[4] = {r, g, b, a};
    glClearBufferfv(GL_COLOR, attachment, value);
}

GLenum GlHelpers::checkBoundFramebuffer() {
    return glCheckFramebufferStatus(GL_FRAMEBUFFER);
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

// -----------------------------------------------------------------------
// Fullscreen pass execution
// -----------------------------------------------------------------------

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
    const ScopedBlendState blend_state(blend);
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

    const ScopedFramebuffer read_fbo(src, GL_READ_FRAMEBUFFER, false);
    const ScopedBufferBinding pack_buffer(GL_PIXEL_PACK_BUFFER, 0u);
    const ScopedPackAlignment pack_alignment(1);

    if (!scratch.ensure_size(w, h, 4)) {
        return false;
    }
    std::uint8_t* pixels = scratch.data();
    if (!pixels) {
        return false;
    }
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    return scratch.copy_to(dst, w, h, 4, row_bytes);
}

bool GlHelpers::readFramebufferRgba8FlippedTopToBottom(
    const Framebuffer& src,
    Framebuffer& flipped_dst,
    void* dst,
    int dst_stride)
{
    if (!dst || !src.isValid() || !flipped_dst.isValid()) return false;

    const int w = src.getWidth();
    const int h = src.getHeight();
    if (w <= 0 || h <= 0) return false;
    if (flipped_dst.getWidth() != w || flipped_dst.getHeight() != h) {
        return false;
    }
    const int row_bytes = (dst_stride > 0) ? dst_stride : w * 4;
    if (row_bytes < w * 4) return false;

    // Step 1: GPU-side blit with negative source Y. The src rectangle
    // (0, h, w, 0) reads from src in reverse-Y order so the destination
    // FBO ends up "upside down" in GL space: GL y=0 holds what was the
    // display top, GL y=h-1 holds the display bottom. After this blit,
    // glReadPixels(0, 0, w, h) returns pixels in display top-to-bottom
    // order with no per-row flip.
    const ScopedBufferBinding pack_buffer(GL_PIXEL_PACK_BUFFER, 0u);
    {
        const ScopedFramebuffer read_fbo(src, GL_READ_FRAMEBUFFER, false);
        const ScopedFramebuffer draw_fbo(flipped_dst, GL_DRAW_FRAMEBUFFER, false);
        glBlitFramebuffer(
            0, h,
            w, 0,
            0, 0,
            w, h,
            GL_COLOR_BUFFER_BIT,
            GL_NEAREST);
    }

    // Step 2: single readback. The blit above is a GPU-side copy that
    // does not stall the CPU, so the only sync point is the readback
    // itself. Packed and strided destinations are both handled with
    // GL_PACK_ROW_LENGTH; the per-row memcpy loop is gone.
    const ScopedFramebuffer read_flipped_fbo(flipped_dst, GL_READ_FRAMEBUFFER, false);
    const ScopedPackAlignment pack_alignment(1);
    const int row_pixels = row_bytes / 4;
    if (row_pixels != w) {
        glPixelStorei(GL_PACK_ROW_LENGTH, row_pixels);
        glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, dst);
        glPixelStorei(GL_PACK_ROW_LENGTH, 0);
    } else {
        glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, dst);
    }
    return true;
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

    const ScopedFramebuffer read_fbo(src, GL_READ_FRAMEBUFFER, false);
    const ScopedBufferBinding pack_buffer(GL_PIXEL_PACK_BUFFER, 0u);
    const ScopedPackAlignment pack_alignment(1);
    glReadPixels(x, y, width, height, GL_RGBA, GL_FLOAT, out);
    return true;
}

bool GlHelpers::readFramebufferHalfFloatRgbaRect(
    const Framebuffer& src,
    int x,
    int y,
    int width,
    int height,
    std::uint16_t* out)
{
    if (!out || !src.isValid()) return false;
    if (width <= 0 || height <= 0) return false;

    const ScopedFramebuffer read_fbo(src, GL_READ_FRAMEBUFFER, false);
    const ScopedBufferBinding pack_buffer(GL_PIXEL_PACK_BUFFER, 0u);
    const ScopedPackAlignment pack_alignment(1);
    glReadPixels(x, y, width, height, GL_RGBA, GL_HALF_FLOAT, out);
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

bool GlHelpers::uploadTextureHalfFloatRgbaRect(
    const Texture& texture,
    int x,
    int y,
    int width,
    int height,
    const std::uint16_t* data)
{
    if (!data || !texture.isValid()) return false;
    if (texture.getTarget() != GL_TEXTURE_2D) return false;
    if (width <= 0 || height <= 0) return false;

    const ScopedBufferBinding unpack_buffer(GL_PIXEL_UNPACK_BUFFER, 0u);
    glBindTexture(texture.getTarget(), texture.getID());
    const ScopedUnpackAlignment unpack_alignment(1);
    glTexSubImage2D(
        texture.getTarget(),
        0,
        x,
        y,
        width,
        height,
        GL_RGBA,
        GL_HALF_FLOAT,
        data);
    return true;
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
    return true;
}

// -----------------------------------------------------------------------
// Shared scratch framebuffer
// -----------------------------------------------------------------------

bool GlHelpers::bindScratchFramebuffer(GLuint texture_id) {
    return g_scratch_fbo.bind(texture_id);
}

void GlHelpers::unbindScratchFramebuffer() {
    g_scratch_fbo.unbind();
}

void GlHelpers::shutdownScratchFbo() {
    g_scratch_fbo.destroy();
}

void GlHelpers::debugResetScratchFboStatsForTest() {
    g_scratch_fbo.shutdownForTest();
}

std::uint32_t GlHelpers::debugScratchFboCreateCountForTest() {
    return g_scratch_fbo.debugCreateCount();
}

void GlHelpers::clearTexture2D(
    const Texture& texture,
    float r,
    float g,
    float b,
    float a)
{
    if (!texture.isValid() || texture.getTarget() != GL_TEXTURE_2D) {
        return;
    }
    const ScopedScratchFbo scratch(texture.getID());
    if (!scratch.bound()) {
        return;
    }

    glClearColor(r, g, b, a);
    glClear(GL_COLOR_BUFFER_BIT);
}

std::vector<unsigned char> GlHelpers::readTexture2D(
    const Texture& texture,
    int x,
    int y,
    int width,
    int height)
{
    if (!texture.isValid() || texture.getTarget() != GL_TEXTURE_2D) {
        return {};
    }
    if (width <= 0 || height <= 0) {
        return {};
    }
    const int channels = texture.getChannelCount();
    if (channels <= 0) {
        return {};
    }
    const ScopedScratchFbo scratch(texture.getID());
    if (!scratch.bound()) {
        return {};
    }
    if (render_debug_enabled()) {
        GLint pack_buffer = 0;
        GLint pack_alignment = 0;
        GLint pack_row_length = 0;
        GLint read_fbo = 0;
        GLint draw_fbo = 0;
        glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &pack_buffer);
        glGetIntegerv(GL_PACK_ALIGNMENT, &pack_alignment);
        glGetIntegerv(GL_PACK_ROW_LENGTH, &pack_row_length);
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read_fbo);
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw_fbo);
        ENGINE_LOG(
            "[render.debug] GlHelpers::readTexture2D begin texture=%u target=0x%x size=%dx%d region=(%d,%d %dx%d) format=0x%x channels=%d pack_pbo=%d pack_alignment=%d pack_row_length=%d read_fbo=%d draw_fbo=%d",
            texture.getID(),
            texture.getTarget(),
            texture.getWidth(),
            texture.getHeight(),
            x,
            y,
            width,
            height,
            texture.getDesc().format,
            channels,
            pack_buffer,
            pack_alignment,
            pack_row_length,
            read_fbo,
            draw_fbo);
        render_debug_log_gl_errors("GlHelpers::readTexture2D after scratch bind/state query");
    }

    std::vector<unsigned char> result;
    const GLenum framebuffer_status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (render_debug_enabled()) {
        ENGINE_LOG(
            "[render.debug] GlHelpers::readTexture2D framebuffer_status=0x%x",
            framebuffer_status);
        render_debug_log_gl_errors("GlHelpers::readTexture2D after glCheckFramebufferStatus");
    }
    if (framebuffer_status == GL_FRAMEBUFFER_COMPLETE) {
        const std::size_t data_size =
            static_cast<std::size_t>(width) *
            static_cast<std::size_t>(height) *
            static_cast<std::size_t>(channels);
        result.resize(data_size);

        const ScopedBufferBinding pack_buffer(GL_PIXEL_PACK_BUFFER, 0u);
        const ScopedPackAlignment pack_alignment(1);
        glReadPixels(
            x, y, width, height,
            texture.getDesc().format,
            GL_UNSIGNED_BYTE,
            result.data());
        if (render_debug_enabled()) {
            render_debug_log_gl_errors("GlHelpers::readTexture2D after glReadPixels");
        }
    } else {
        ENGINE_LOG("GlHelpers::readTexture2D - FBO incomplete");
    }

    return result;
}

// -----------------------------------------------------------------------
// RAII state helpers
// -----------------------------------------------------------------------

ScopedPackAlignment::ScopedPackAlignment(GLint alignment) {
    glGetIntegerv(GL_PACK_ALIGNMENT, &m_previous);
    glPixelStorei(GL_PACK_ALIGNMENT, alignment);
}

ScopedPackAlignment::~ScopedPackAlignment() {
    glPixelStorei(GL_PACK_ALIGNMENT, m_previous);
}

ScopedUnpackAlignment::ScopedUnpackAlignment(GLint alignment) {
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &m_previous);
    glPixelStorei(GL_UNPACK_ALIGNMENT, alignment);
}

ScopedUnpackAlignment::~ScopedUnpackAlignment() {
    glPixelStorei(GL_UNPACK_ALIGNMENT, m_previous);
}

namespace {

GLenum binding_enum_for_buffer_target(GLenum target) {
    switch (target) {
    case GL_PIXEL_PACK_BUFFER:
        return GL_PIXEL_PACK_BUFFER_BINDING;
    case GL_PIXEL_UNPACK_BUFFER:
        return GL_PIXEL_UNPACK_BUFFER_BINDING;
    case GL_ARRAY_BUFFER:
        return GL_ARRAY_BUFFER_BINDING;
    case GL_UNIFORM_BUFFER:
        return GL_UNIFORM_BUFFER_BINDING;
    default:
        return 0;
    }
}

} // namespace

ScopedBufferBinding::ScopedBufferBinding(GLenum target, GLuint buffer)
    : m_target(target),
      m_previous(0),
      m_active(false) {
    const GLenum binding_enum = binding_enum_for_buffer_target(target);
    if (binding_enum == 0) {
        return;
    }
    glGetIntegerv(binding_enum, &m_previous);
    glBindBuffer(target, buffer);
    m_active = true;
}

ScopedBufferBinding::~ScopedBufferBinding() {
    if (!m_active) {
        return;
    }
    glBindBuffer(m_target, static_cast<GLuint>(m_previous));
}

ScopedBufferBinding::ScopedBufferBinding(ScopedBufferBinding&& other) noexcept
    : m_target(other.m_target),
      m_previous(other.m_previous),
      m_active(other.m_active) {
    other.m_active = false;
}

ScopedBufferBinding& ScopedBufferBinding::operator=(ScopedBufferBinding&& other) noexcept {
    if (this != &other) {
        this->~ScopedBufferBinding();
        m_target = other.m_target;
        m_previous = other.m_previous;
        m_active = other.m_active;
        other.m_active = false;
    }
    return *this;
}

ScopedProgram::ScopedProgram(GLuint program)
    : m_previous(0),
      m_active(true) {
    glGetIntegerv(GL_CURRENT_PROGRAM, &m_previous);
    glUseProgram(program);
}

ScopedProgram::~ScopedProgram() {
    if (!m_active) {
        return;
    }
    const GLuint previous = static_cast<GLuint>(m_previous);
    glUseProgram(previous != 0 && glIsProgram(previous) ? previous : 0u);
}

ScopedProgram::ScopedProgram(ScopedProgram&& other) noexcept
    : m_previous(other.m_previous),
      m_active(other.m_active) {
    other.m_active = false;
}

ScopedProgram& ScopedProgram::operator=(ScopedProgram&& other) noexcept {
    if (this != &other) {
        this->~ScopedProgram();
        m_previous = other.m_previous;
        m_active = other.m_active;
        other.m_active = false;
    }
    return *this;
}

ScopedScissor::ScopedScissor(int target_height, int x, int y, int w, int h)
    : m_was_enabled(GL_FALSE),
      m_prev_x(0),
      m_prev_y(0),
      m_prev_w(0),
      m_prev_h(0),
      m_active(true) {
    m_was_enabled = glIsEnabled(GL_SCISSOR_TEST);
    GLint prev_box[4] = {0, 0, 0, 0};
    glGetIntegerv(GL_SCISSOR_BOX, prev_box);
    m_prev_x = prev_box[0];
    m_prev_y = prev_box[1];
    m_prev_w = prev_box[2];
    m_prev_h = prev_box[3];
    const GlHelpers::GlRect gl_rect =
        GlHelpers::topLeftRectToGlRect(target_height, x, y, w, h);
    glEnable(GL_SCISSOR_TEST);
    glScissor(gl_rect.x, gl_rect.y, gl_rect.width, gl_rect.height);
}

ScopedScissor::~ScopedScissor() {
    if (!m_active) {
        return;
    }
    if (m_was_enabled) {
        glEnable(GL_SCISSOR_TEST);
    } else {
        glDisable(GL_SCISSOR_TEST);
    }
    glScissor(m_prev_x, m_prev_y, m_prev_w, m_prev_h);
}

ScopedScissor::ScopedScissor(ScopedScissor&& other) noexcept
    : m_was_enabled(other.m_was_enabled),
      m_prev_x(other.m_prev_x),
      m_prev_y(other.m_prev_y),
      m_prev_w(other.m_prev_w),
      m_prev_h(other.m_prev_h),
      m_active(other.m_active) {
    other.m_active = false;
}

ScopedScissor& ScopedScissor::operator=(ScopedScissor&& other) noexcept {
    if (this != &other) {
        this->~ScopedScissor();
        m_was_enabled = other.m_was_enabled;
        m_prev_x = other.m_prev_x;
        m_prev_y = other.m_prev_y;
        m_prev_w = other.m_prev_w;
        m_prev_h = other.m_prev_h;
        m_active = other.m_active;
        other.m_active = false;
    }
    return *this;
}

namespace {

void capture_blend_state(
    GLboolean* was_blend_enabled,
    GLboolean* was_scissor_enabled,
    GLboolean* was_depth_enabled,
    GLboolean* was_cull_enabled,
    GLboolean* was_srgb_enabled,
    GLint* src_rgb,
    GLint* dst_rgb,
    GLint* src_alpha,
    GLint* dst_alpha,
    GLint* equation_rgb,
    GLint* equation_alpha,
    GLboolean* color_mask) {
    *was_blend_enabled = glIsEnabled(GL_BLEND);
    *was_scissor_enabled = glIsEnabled(GL_SCISSOR_TEST);
    *was_depth_enabled = glIsEnabled(GL_DEPTH_TEST);
    *was_cull_enabled = glIsEnabled(GL_CULL_FACE);
    *was_srgb_enabled = glIsEnabled(GL_FRAMEBUFFER_SRGB);
    glGetIntegerv(GL_BLEND_SRC_RGB, src_rgb);
    glGetIntegerv(GL_BLEND_DST_RGB, dst_rgb);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, src_alpha);
    glGetIntegerv(GL_BLEND_DST_ALPHA, dst_alpha);
    glGetIntegerv(GL_BLEND_EQUATION_RGB, equation_rgb);
    glGetIntegerv(GL_BLEND_EQUATION_ALPHA, equation_alpha);
    glGetBooleanv(GL_COLOR_WRITEMASK, color_mask);
}

void restore_blend_state(
    GLboolean was_blend_enabled,
    GLboolean was_scissor_enabled,
    GLboolean was_depth_enabled,
    GLboolean was_cull_enabled,
    GLboolean was_srgb_enabled,
    GLint src_rgb,
    GLint dst_rgb,
    GLint src_alpha,
    GLint dst_alpha,
    GLint equation_rgb,
    GLint equation_alpha,
    const GLboolean* color_mask) {
    if (was_blend_enabled) {
        glEnable(GL_BLEND);
    } else {
        glDisable(GL_BLEND);
    }
    set_capability(GL_SCISSOR_TEST, was_scissor_enabled == GL_TRUE);
    set_capability(GL_DEPTH_TEST, was_depth_enabled == GL_TRUE);
    set_capability(GL_CULL_FACE, was_cull_enabled == GL_TRUE);
    glBlendFuncSeparate(src_rgb, dst_rgb, src_alpha, dst_alpha);
    glBlendEquationSeparate(equation_rgb, equation_alpha);
    if (was_srgb_enabled) {
        glEnable(GL_FRAMEBUFFER_SRGB);
    } else {
        glDisable(GL_FRAMEBUFFER_SRGB);
    }
    glColorMask(color_mask[0], color_mask[1], color_mask[2], color_mask[3]);
}

} // namespace

ScopedBlendState::ScopedBlendState(GlHelpers::BlendMode mode)
    : m_was_blend_enabled(GL_FALSE),
      m_was_scissor_enabled(GL_FALSE),
      m_was_depth_enabled(GL_FALSE),
      m_was_cull_enabled(GL_FALSE),
      m_was_srgb_enabled(GL_FALSE),
      m_prev_src_rgb(GL_ONE),
      m_prev_dst_rgb(GL_ZERO),
      m_prev_src_alpha(GL_ONE),
      m_prev_dst_alpha(GL_ZERO),
      m_prev_equation_rgb(GL_FUNC_ADD),
      m_prev_equation_alpha(GL_FUNC_ADD),
      m_prev_color_mask{GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE},
      m_active(true) {
    capture_blend_state(
        &m_was_blend_enabled,
        &m_was_scissor_enabled,
        &m_was_depth_enabled,
        &m_was_cull_enabled,
        &m_was_srgb_enabled,
        &m_prev_src_rgb,
        &m_prev_dst_rgb,
        &m_prev_src_alpha,
        &m_prev_dst_alpha,
        &m_prev_equation_rgb,
        &m_prev_equation_alpha,
        m_prev_color_mask);
    switch (mode) {
        case GlHelpers::BlendMode::Overwrite:
            GlHelpers::setOverwriteState();
            break;
        case GlHelpers::BlendMode::AlphaOver:
            GlHelpers::setAlphaOverBlendState();
            break;
        case GlHelpers::BlendMode::PremultipliedAlphaOver:
            GlHelpers::setPremultipliedAlphaOverBlendState();
            break;
        case GlHelpers::BlendMode::Additive:
            GlHelpers::setAdditiveBlendState();
            break;
        case GlHelpers::BlendMode::Max:
            GlHelpers::setMaxBlendState();
            break;
    }
}

ScopedBlendState::~ScopedBlendState() {
    if (!m_active) {
        return;
    }
    restore_blend_state(
        m_was_blend_enabled,
        m_was_scissor_enabled,
        m_was_depth_enabled,
        m_was_cull_enabled,
        m_was_srgb_enabled,
        m_prev_src_rgb,
        m_prev_dst_rgb,
        m_prev_src_alpha,
        m_prev_dst_alpha,
        m_prev_equation_rgb,
        m_prev_equation_alpha,
        m_prev_color_mask);
}

ScopedBlendState::ScopedBlendState(ScopedBlendState&& other) noexcept
    : m_was_blend_enabled(other.m_was_blend_enabled),
      m_was_scissor_enabled(other.m_was_scissor_enabled),
      m_was_depth_enabled(other.m_was_depth_enabled),
      m_was_cull_enabled(other.m_was_cull_enabled),
      m_was_srgb_enabled(other.m_was_srgb_enabled),
      m_prev_src_rgb(other.m_prev_src_rgb),
      m_prev_dst_rgb(other.m_prev_dst_rgb),
      m_prev_src_alpha(other.m_prev_src_alpha),
      m_prev_dst_alpha(other.m_prev_dst_alpha),
      m_prev_equation_rgb(other.m_prev_equation_rgb),
      m_prev_equation_alpha(other.m_prev_equation_alpha),
      m_prev_color_mask{
          other.m_prev_color_mask[0],
          other.m_prev_color_mask[1],
          other.m_prev_color_mask[2],
          other.m_prev_color_mask[3]},
      m_active(other.m_active) {
    other.m_active = false;
}

ScopedBlendState& ScopedBlendState::operator=(ScopedBlendState&& other) noexcept {
    if (this != &other) {
        this->~ScopedBlendState();
        m_was_blend_enabled = other.m_was_blend_enabled;
        m_was_scissor_enabled = other.m_was_scissor_enabled;
        m_was_depth_enabled = other.m_was_depth_enabled;
        m_was_cull_enabled = other.m_was_cull_enabled;
        m_was_srgb_enabled = other.m_was_srgb_enabled;
        m_prev_src_rgb = other.m_prev_src_rgb;
        m_prev_dst_rgb = other.m_prev_dst_rgb;
        m_prev_src_alpha = other.m_prev_src_alpha;
        m_prev_dst_alpha = other.m_prev_dst_alpha;
        m_prev_equation_rgb = other.m_prev_equation_rgb;
        m_prev_equation_alpha = other.m_prev_equation_alpha;
        m_prev_color_mask[0] = other.m_prev_color_mask[0];
        m_prev_color_mask[1] = other.m_prev_color_mask[1];
        m_prev_color_mask[2] = other.m_prev_color_mask[2];
        m_prev_color_mask[3] = other.m_prev_color_mask[3];
        m_active = other.m_active;
        other.m_active = false;
    }
    return *this;
}

ScopedCommonDrawState::ScopedCommonDrawState(bool scissor_enabled)
    : m_was_scissor_enabled(GL_FALSE),
      m_was_depth_enabled(GL_FALSE),
      m_was_cull_enabled(GL_FALSE),
      m_prev_color_mask{GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE},
      m_active(true) {
    m_was_scissor_enabled = glIsEnabled(GL_SCISSOR_TEST);
    m_was_depth_enabled = glIsEnabled(GL_DEPTH_TEST);
    m_was_cull_enabled = glIsEnabled(GL_CULL_FACE);
    glGetBooleanv(GL_COLOR_WRITEMASK, m_prev_color_mask);

    set_capability(GL_SCISSOR_TEST, scissor_enabled);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
}

ScopedCommonDrawState::~ScopedCommonDrawState() {
    if (!m_active) {
        return;
    }
    if (m_was_scissor_enabled) {
        glEnable(GL_SCISSOR_TEST);
    } else {
        glDisable(GL_SCISSOR_TEST);
    }
    if (m_was_depth_enabled) {
        glEnable(GL_DEPTH_TEST);
    } else {
        glDisable(GL_DEPTH_TEST);
    }
    if (m_was_cull_enabled) {
        glEnable(GL_CULL_FACE);
    } else {
        glDisable(GL_CULL_FACE);
    }
    glColorMask(
        m_prev_color_mask[0],
        m_prev_color_mask[1],
        m_prev_color_mask[2],
        m_prev_color_mask[3]);
}

ScopedCommonDrawState::ScopedCommonDrawState(ScopedCommonDrawState&& other) noexcept
    : m_was_scissor_enabled(other.m_was_scissor_enabled),
      m_was_depth_enabled(other.m_was_depth_enabled),
      m_was_cull_enabled(other.m_was_cull_enabled),
      m_prev_color_mask{
          other.m_prev_color_mask[0],
          other.m_prev_color_mask[1],
          other.m_prev_color_mask[2],
          other.m_prev_color_mask[3]},
      m_active(other.m_active) {
    other.m_active = false;
}

ScopedCommonDrawState& ScopedCommonDrawState::operator=(ScopedCommonDrawState&& other) noexcept {
    if (this != &other) {
        this->~ScopedCommonDrawState();
        m_was_scissor_enabled = other.m_was_scissor_enabled;
        m_was_depth_enabled = other.m_was_depth_enabled;
        m_was_cull_enabled = other.m_was_cull_enabled;
        m_prev_color_mask[0] = other.m_prev_color_mask[0];
        m_prev_color_mask[1] = other.m_prev_color_mask[1];
        m_prev_color_mask[2] = other.m_prev_color_mask[2];
        m_prev_color_mask[3] = other.m_prev_color_mask[3];
        m_active = other.m_active;
        other.m_active = false;
    }
    return *this;
}

ScopedFramebuffer::ScopedFramebuffer(
    const Framebuffer& fbo,
    GLenum bind_mode,
    bool set_viewport)
    : m_prev_read_fbo(0),
      m_prev_draw_fbo(0),
      m_prev_viewport{0, 0, 0, 0},
      m_active(false) {
    if (!fbo.isValid()) {
        return;
    }
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &m_prev_read_fbo);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &m_prev_draw_fbo);
    glGetIntegerv(GL_VIEWPORT, m_prev_viewport);
    GlHelpers::bindFramebuffer(fbo, set_viewport, bind_mode);
    m_active = true;
}

ScopedFramebuffer::~ScopedFramebuffer() {
    if (!m_active) {
        return;
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(m_prev_read_fbo));
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(m_prev_draw_fbo));
    glViewport(
        m_prev_viewport[0],
        m_prev_viewport[1],
        m_prev_viewport[2],
        m_prev_viewport[3]);
}

ScopedFramebuffer::ScopedFramebuffer(ScopedFramebuffer&& other) noexcept
    : m_prev_read_fbo(other.m_prev_read_fbo),
      m_prev_draw_fbo(other.m_prev_draw_fbo),
      m_prev_viewport{
          other.m_prev_viewport[0],
          other.m_prev_viewport[1],
          other.m_prev_viewport[2],
          other.m_prev_viewport[3]},
      m_active(other.m_active) {
    other.m_active = false;
}

ScopedFramebuffer& ScopedFramebuffer::operator=(ScopedFramebuffer&& other) noexcept {
    if (this != &other) {
        this->~ScopedFramebuffer();
        m_prev_read_fbo = other.m_prev_read_fbo;
        m_prev_draw_fbo = other.m_prev_draw_fbo;
        m_prev_viewport[0] = other.m_prev_viewport[0];
        m_prev_viewport[1] = other.m_prev_viewport[1];
        m_prev_viewport[2] = other.m_prev_viewport[2];
        m_prev_viewport[3] = other.m_prev_viewport[3];
        m_active = other.m_active;
        other.m_active = false;
    }
    return *this;
}

ScopedScratchFbo::ScopedScratchFbo(GLuint texture_id)
    : m_bound(false) {
    if (GlHelpers::bindScratchFramebuffer(texture_id)) {
        m_bound = true;
    }
}

ScopedScratchFbo::~ScopedScratchFbo() {
    if (m_bound) {
        GlHelpers::unbindScratchFramebuffer();
    }
}

ScopedScratchFbo::ScopedScratchFbo(ScopedScratchFbo&& other) noexcept
    : m_bound(other.m_bound) {
    other.m_bound = false;
}

ScopedScratchFbo& ScopedScratchFbo::operator=(ScopedScratchFbo&& other) noexcept {
    if (this != &other) {
        this->~ScopedScratchFbo();
        m_bound = other.m_bound;
        other.m_bound = false;
    }
    return *this;
}

} // namespace AnimationAPP
