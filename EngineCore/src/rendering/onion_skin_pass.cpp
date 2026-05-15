#include "rendering/onion_skin_pass.h"

#include "platform/log.h"
#include "rendering/render_debug.h"
#include "utils/utilities.h"

#include <algorithm>
#include <string>

namespace AnimationAPP {

bool OnionSkinPass::initialize() {
    if (!m_fullscreen_triangle.initialize()) {
        ENGINE_LOG_ERROR("OnionSkinPass::initialize - failed to allocate VAO");
        return false;
    }

    return loadShader();
}

void OnionSkinPass::shutdown() {
    m_shader.destroy();
    m_uSourceTexture = -1;
    m_uTint = -1;
    m_uOpacity = -1;
    m_fullscreen_triangle.shutdown();
}

bool OnionSkinPass::recreate() {
    if (!m_fullscreen_triangle.recreate()) {
        ENGINE_LOG_ERROR("OnionSkinPass::recreate - failed to allocate VAO");
        return false;
    }

    if (m_shader.isValid()) {
        if (!m_shader.recreate()) {
            return false;
        }
        m_uSourceTexture = glGetUniformLocation(m_shader.getProgram(), "uSourceTexture");
        m_uTint = glGetUniformLocation(m_shader.getProgram(), "uTint");
        m_uOpacity = glGetUniformLocation(m_shader.getProgram(), "uOpacity");
        if (m_uSourceTexture < 0 || m_uTint < 0 || m_uOpacity < 0) {
            ENGINE_LOG_ERROR("OnionSkinPass::recreate - required uniform missing");
            return false;
        }
        m_shader.use();
        glUniform1i(m_uSourceTexture, 0);
        return true;
    }

    return loadShader();
}

bool OnionSkinPass::compositeTinted(
    const Framebuffer& source,
    Framebuffer& target,
    const glm::vec4& tint,
    float opacity) {
    if (!m_shader.isValid() ||
        !m_fullscreen_triangle.isValid() ||
        !source.isValid() ||
        !target.isValid()) {
        return false;
    }
    const Texture2D* source_texture = source.getColorTexture();
    if (!source_texture || !source_texture->isValid()) {
        return false;
    }

    target.bind(true);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_FRAMEBUFFER_SRGB);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(
        GL_SRC_ALPHA,
        GL_ONE_MINUS_SRC_ALPHA,
        GL_ONE,
        GL_ONE_MINUS_SRC_ALPHA);
    glBlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD);

    m_shader.use();
    glUniform1i(m_uSourceTexture, 0);
    glUniform4f(m_uTint, tint.r, tint.g, tint.b, tint.a);
    glUniform1f(m_uOpacity, std::clamp(opacity, 0.0f, 1.0f));

    source_texture->bind(0);
    m_fullscreen_triangle.draw();
    render_debug_log_gl_errors("OnionSkinPass::compositeTinted");
    return true;
}

bool OnionSkinPass::loadShader() {
    std::string vertex_source;
    std::string fragment_source;
    if (!Utilities::LoadString("assets/shaders/composite.vert", vertex_source) ||
        !Utilities::LoadString("assets/shaders/onion_skin.frag", fragment_source)) {
        ENGINE_LOG_ERROR("OnionSkinPass::loadShader - failed to load shader source from assets");
        return false;
    }

    m_shader.setName("OnionSkinPass");
    if (!m_shader.loadFromSource(vertex_source, fragment_source)) {
        ENGINE_LOG_ERROR("OnionSkinPass::loadShader - shader compile/link failed");
        return false;
    }

    m_uSourceTexture = glGetUniformLocation(m_shader.getProgram(), "uSourceTexture");
    m_uTint = glGetUniformLocation(m_shader.getProgram(), "uTint");
    m_uOpacity = glGetUniformLocation(m_shader.getProgram(), "uOpacity");
    if (m_uSourceTexture < 0 || m_uTint < 0 || m_uOpacity < 0) {
        ENGINE_LOG_ERROR("OnionSkinPass::loadShader - required uniform missing");
        return false;
    }

    m_shader.use();
    glUniform1i(m_uSourceTexture, 0);
    return true;
}

} // namespace AnimationAPP

