#include "rendering/present_pass.h"

#include "platform/log.h"
#include "rendering/render_debug.h"
#include "utils/utilities.h"

#include <string>

namespace AnimationAPP {

bool PresentPass::initialize() {
    if (m_vao == 0) {
        glGenVertexArrays(1, &m_vao);
    }
    if (m_vao == 0) {
        ENGINE_LOG_ERROR("PresentPass::initialize - failed to allocate VAO");
        return false;
    }

    return loadShader();
}

bool PresentPass::recreate() {
    if (m_vao != 0) {
        glDeleteVertexArrays(1, &m_vao);
        m_vao = 0;
    }
    if (m_vao == 0) {
        glGenVertexArrays(1, &m_vao);
    }
    if (m_vao == 0) {
        ENGINE_LOG_ERROR("PresentPass::recreate - failed to allocate VAO");
        return false;
    }

    if (m_shader.isValid()) {
        if (!m_shader.recreate()) {
            return false;
        }
        m_uCanvas = glGetUniformLocation(m_shader.getProgram(), "uCanvas");
        if (m_uCanvas < 0) {
            ENGINE_LOG_ERROR("PresentPass::recreate - uniform uCanvas missing");
            return false;
        }
        m_shader.use();
        glUniform1i(m_uCanvas, 0);
        return true;
    }

    return loadShader();
}

void PresentPass::shutdown() {
    m_shader.destroy();
    m_uCanvas = -1;

    if (m_vao != 0) {
        glDeleteVertexArrays(1, &m_vao);
        m_vao = 0;
    }
}

bool PresentPass::presentToOutput(
    const Framebuffer& composition_output,
    Framebuffer& output_target) {
    if (!m_shader.isValid() || m_vao == 0) {
        if (render_debug_enabled()) {
            ENGINE_LOG_ERROR(
                "[render.debug] PresentPass::present invalid shader=%d vao=%u",
                m_shader.isValid() ? 1 : 0,
                m_vao);
        }
        return false;
    }
    if (!composition_output.isValid() || !output_target.isValid()) {
        if (render_debug_enabled()) {
            ENGINE_LOG_ERROR(
                "[render.debug] PresentPass::present invalid fbo composition_valid=%d output_valid=%d",
                composition_output.isValid() ? 1 : 0,
                output_target.isValid() ? 1 : 0);
        }
        return false;
    }

    const Texture2D* source_texture = composition_output.getColorTexture();
    if (!source_texture || !source_texture->isValid()) {
        if (render_debug_enabled()) {
            ENGINE_LOG_ERROR("[render.debug] PresentPass::present invalid source texture");
        }
        return false;
    }

    output_target.bind(true);
    if (render_debug_enabled()) {
        const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
        ENGINE_LOG(
            "[render.debug] PresentPass::present source_tex=%u source_size=%dx%d output_fbo=%u output_size=%dx%d status=0x%x",
            source_texture->getID(),
            composition_output.getWidth(),
            composition_output.getHeight(),
            output_target.getID(),
            output_target.getWidth(),
            output_target.getHeight(),
            status);
    }
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_FRAMEBUFFER_SRGB);

    m_shader.use();
    glUniform1i(m_uCanvas, 0);

    glActiveTexture(GL_TEXTURE0);
    source_texture->bind(0);

    glBindVertexArray(m_vao);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glBindVertexArray(0);
    render_debug_log_gl_errors("PresentPass::presentToOutput draw");

    glEnable(GL_BLEND);
    return true;
}

bool PresentPass::loadShader() {
    std::string vertex_source;
    std::string fragment_source;
    if (!Utilities::LoadString("assets/shaders/composite.vert", vertex_source) ||
        !Utilities::LoadString("assets/shaders/present.frag", fragment_source)) {
        ENGINE_LOG_ERROR("PresentPass::loadShader - failed to load shader source from assets");
        return false;
    }

    m_shader.setName("PresentPass");
    if (!m_shader.loadFromSource(vertex_source, fragment_source)) {
        ENGINE_LOG_ERROR("PresentPass::loadShader - shader compile/link failed");
        return false;
    }

    m_uCanvas = glGetUniformLocation(m_shader.getProgram(), "uCanvas");
    if (m_uCanvas < 0) {
        ENGINE_LOG_ERROR("PresentPass::loadShader - uniform uCanvas missing");
        return false;
    }

    m_shader.use();
    glUniform1i(m_uCanvas, 0);
    return true;
}

} // namespace AnimationAPP
