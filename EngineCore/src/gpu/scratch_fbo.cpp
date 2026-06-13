#include "gpu/scratch_fbo.h"

#include "common/log.h"
#include "gpu/gl_helpers.h"

#include <utility>

namespace AnimationAPP {

ScratchFbo::~ScratchFbo() {
    // Destructor is a no-op. The owning context (WglContext,
    // Renderer) must call destroy() before the GL context goes
    // away. Letting a destructor delete a GL name on a thread
    // with no current context would violate the GL contract.
}

ScratchFbo::ScratchFbo(ScratchFbo&& other) noexcept
    : m_fbo(std::exchange(other.m_fbo, 0u))
    , m_prev_read_fbo(std::exchange(other.m_prev_read_fbo, 0))
    , m_prev_draw_fbo(std::exchange(other.m_prev_draw_fbo, 0))
    , m_in_use(std::exchange(other.m_in_use, false))
    , m_create_count(std::exchange(other.m_create_count, 0u)) {}

ScratchFbo& ScratchFbo::operator=(ScratchFbo&& other) noexcept {
    if (this != &other) {
        this->~ScratchFbo();
        m_fbo = std::exchange(other.m_fbo, 0u);
        m_prev_read_fbo = std::exchange(other.m_prev_read_fbo, 0);
        m_prev_draw_fbo = std::exchange(other.m_prev_draw_fbo, 0);
        m_in_use = std::exchange(other.m_in_use, false);
        m_create_count = std::exchange(other.m_create_count, 0u);
    }
    return *this;
}

bool ScratchFbo::ensureCreated() {
    if (m_fbo != 0u) {
        return true;
    }
    glGenFramebuffers(1, &m_fbo);
    if (m_fbo == 0u) {
        ENGINE_LOG("ScratchFbo - failed to create FBO");
        return false;
    }
    ++m_create_count;
    GlHelpers::labelObject(GL_FRAMEBUFFER, m_fbo, "scratch_fbo");
    return true;
}

bool ScratchFbo::bind(GLuint texture_id) {
    if (texture_id == 0u) {
        return false;
    }
    if (!ensureCreated()) {
        return false;
    }
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &m_prev_read_fbo);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &m_prev_draw_fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, m_fbo);
    glFramebufferTexture2D(
        GL_FRAMEBUFFER,
        GL_COLOR_ATTACHMENT0,
        GL_TEXTURE_2D,
        texture_id,
        0);
    m_in_use = true;
    return true;
}

void ScratchFbo::unbind() {
    if (!m_in_use) {
        return;
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(m_prev_read_fbo));
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(m_prev_draw_fbo));
    m_in_use = false;
}

void ScratchFbo::destroy() {
    if (m_fbo != 0u) {
        glDeleteFramebuffers(1, &m_fbo);
        m_fbo = 0u;
    }
    m_in_use = false;
    m_prev_read_fbo = 0;
    m_prev_draw_fbo = 0;
}

void ScratchFbo::shutdownForTest() {
    destroy();
    m_create_count = 0u;
}

}  // namespace AnimationAPP
