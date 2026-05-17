#include "rendering/gl/two_attachment_framebuffer.h"

#include "platform/log.h"
#include "rendering/gl/framebuffer.h"
#include "rendering/render_debug.h"

#include <array>
#include <utility>

namespace AnimationAPP {

TwoAttachmentFramebuffer::~TwoAttachmentFramebuffer() {
    destroy();
}

TwoAttachmentFramebuffer::TwoAttachmentFramebuffer(TwoAttachmentFramebuffer&& other) noexcept
    : m_fbo_id(std::exchange(other.m_fbo_id, 0)),
      m_color0(std::move(other.m_color0)),
      m_color1(std::move(other.m_color1)),
      m_color0_desc(other.m_color0_desc),
      m_color1_desc(other.m_color1_desc),
      m_width(std::exchange(other.m_width, 0)),
      m_height(std::exchange(other.m_height, 0)),
      m_name(std::move(other.m_name)) {}

TwoAttachmentFramebuffer& TwoAttachmentFramebuffer::operator=(
    TwoAttachmentFramebuffer&& other) noexcept {
    if (this != &other) {
        destroy();
        m_fbo_id = std::exchange(other.m_fbo_id, 0);
        m_color0 = std::move(other.m_color0);
        m_color1 = std::move(other.m_color1);
        m_color0_desc = other.m_color0_desc;
        m_color1_desc = other.m_color1_desc;
        m_width = std::exchange(other.m_width, 0);
        m_height = std::exchange(other.m_height, 0);
        m_name = std::move(other.m_name);
    }
    return *this;
}

bool TwoAttachmentFramebuffer::create(
    const std::string& debug_name,
    const TextureDesc& color0_desc,
    const TextureDesc& color1_desc) {
    if (color0_desc.width <= 0 || color0_desc.height <= 0 ||
        color1_desc.width != color0_desc.width ||
        color1_desc.height != color0_desc.height) {
        ENGINE_LOG(
            "TwoAttachmentFramebuffer::create - invalid dimensions for %s",
            debug_name.c_str());
        return false;
    }

    destroy();
    m_name = debug_name;
    m_color0_desc = color0_desc;
    m_color1_desc = color1_desc;
    m_width = color0_desc.width;
    m_height = color0_desc.height;

    if (!m_color0.create(debug_name + "_color0", color0_desc, nullptr) ||
        !m_color1.create(debug_name + "_color1", color1_desc, nullptr)) {
        destroy();
        return false;
    }
    m_color0.setParameters(
        color0_desc.min_filter,
        color0_desc.mag_filter,
        color0_desc.wrap_s,
        color0_desc.wrap_t);
    m_color1.setParameters(
        color1_desc.min_filter,
        color1_desc.mag_filter,
        color1_desc.wrap_s,
        color1_desc.wrap_t);

    glGenFramebuffers(1, &m_fbo_id);
    if (m_fbo_id == 0) {
        destroy();
        return false;
    }

    glBindFramebuffer(GL_FRAMEBUFFER, m_fbo_id);
    render_debug_label_gl_object(GL_FRAMEBUFFER, m_fbo_id, m_name.c_str());
    glFramebufferTexture2D(
        GL_FRAMEBUFFER,
        GL_COLOR_ATTACHMENT0,
        GL_TEXTURE_2D,
        m_color0.getID(),
        0);
    glFramebufferTexture2D(
        GL_FRAMEBUFFER,
        GL_COLOR_ATTACHMENT1,
        GL_TEXTURE_2D,
        m_color1.getID(),
        0);
    const std::array<GLenum, 2> buffers = {
        GL_COLOR_ATTACHMENT0,
        GL_COLOR_ATTACHMENT1,
    };
    glDrawBuffers(static_cast<GLsizei>(buffers.size()), buffers.data());
    if (!checkStatus()) {
        destroy();
        return false;
    }
    Framebuffer::bindDefault();
    return true;
}

bool TwoAttachmentFramebuffer::recreate() {
    if (m_color0_desc.width <= 0 || m_color0_desc.height <= 0) {
        return false;
    }
    const std::string name = m_name;
    const TextureDesc color0 = m_color0_desc;
    const TextureDesc color1 = m_color1_desc;
    return create(name, color0, color1);
}

void TwoAttachmentFramebuffer::destroy() {
    if (m_fbo_id != 0) {
        glDeleteFramebuffers(1, &m_fbo_id);
        m_fbo_id = 0;
    }
    m_color0.destroy();
    m_color1.destroy();
    m_width = 0;
    m_height = 0;
}

void TwoAttachmentFramebuffer::bind(bool set_viewport) const {
    if (m_fbo_id == 0) {
        return;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, m_fbo_id);
    const std::array<GLenum, 2> buffers = {
        GL_COLOR_ATTACHMENT0,
        GL_COLOR_ATTACHMENT1,
    };
    glDrawBuffers(static_cast<GLsizei>(buffers.size()), buffers.data());
    if (set_viewport) {
        glViewport(0, 0, m_width, m_height);
    }
}

void TwoAttachmentFramebuffer::clear(float r, float g, float b, float a, float mask) {
    if (!isValid()) {
        return;
    }
    bind(false);
    const GLfloat color_values[4] = {r, g, b, a};
    const GLfloat mask_values[4] = {mask, 0.0f, 0.0f, 0.0f};
    glClearBufferfv(GL_COLOR, 0, color_values);
    glClearBufferfv(GL_COLOR, 1, mask_values);
    Framebuffer::bindDefault();
}

bool TwoAttachmentFramebuffer::checkStatus() const {
    const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (status != GL_FRAMEBUFFER_COMPLETE) {
        ENGINE_LOG(
            "TwoAttachmentFramebuffer status error [%s]: 0x%x",
            m_name.c_str(),
            status);
        return false;
    }
    return true;
}

} // namespace AnimationAPP
