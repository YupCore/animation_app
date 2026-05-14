#include "rendering/present_pass.h"

#include "platform/log.h"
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
    if (!composition_output.isValid() || !output_target.isValid()) {
        return false;
    }

    const Texture2D* source_texture = composition_output.getColorTexture();
    if (!source_texture || !source_texture->isValid()) {
        return false;
    }

    return presentTextureToOutput(source_texture->getID(), output_target);
}

bool PresentPass::presentTextureToOutput(
    GLuint source_texture_id,
    Framebuffer& output_target) {
    if (!m_shader.isValid() || m_vao == 0 || !output_target.isValid()) {
        return false;
    }
    if (source_texture_id == 0) {
        return false;
    }

    output_target.bind(true);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_FRAMEBUFFER_SRGB);

    m_shader.use();
    glUniform1i(m_uCanvas, 0);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, source_texture_id);

    glBindVertexArray(m_vao);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glBindVertexArray(0);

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
