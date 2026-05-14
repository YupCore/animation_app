#include "rendering/layer_composite_pass.h"

#include "platform/log.h"
#include "utils/utilities.h"

#include <string>
#include <gtc/type_ptr.hpp>

namespace AnimationAPP {

bool LayerCompositePass::initialize() {
    if (m_vao == 0) {
        glGenVertexArrays(1, &m_vao);
    }
    if (m_vao == 0) {
        ENGINE_LOG_ERROR("LayerCompositePass::initialize - failed to allocate VAO");
        return false;
    }

    return loadShader();
}

bool LayerCompositePass::recreate() {
    if (m_vao != 0) {
        glDeleteVertexArrays(1, &m_vao);
        m_vao = 0;
    }
    if (m_vao == 0) {
        glGenVertexArrays(1, &m_vao);
    }
    if (m_vao == 0) {
        ENGINE_LOG_ERROR("LayerCompositePass::recreate - failed to allocate VAO");
        return false;
    }

    if (m_shader.isValid()) {
        if (!m_shader.recreate()) {
            return false;
        }
        m_uLayerTexture = glGetUniformLocation(m_shader.getProgram(), "uLayerTexture");
        m_uCompositionToLayer = glGetUniformLocation(m_shader.getProgram(), "uCompositionToLayer");
        m_uLayerSize = glGetUniformLocation(m_shader.getProgram(), "uLayerSize");
        m_uOpacity = glGetUniformLocation(m_shader.getProgram(), "uOpacity");
        return true;
    }

    return loadShader();
}

void LayerCompositePass::shutdown() {
    m_shader.destroy();
    m_uLayerTexture = -1;
    m_uCompositionToLayer = -1;
    m_uLayerSize = -1;
    m_uOpacity = -1;

    if (m_vao != 0) {
        glDeleteVertexArrays(1, &m_vao);
        m_vao = 0;
    }
}

void LayerCompositePass::beginCompositionTarget(
    Framebuffer& target,
    const glm::vec4& background_rgba) {
    target.bind(true);
    glDisable(GL_BLEND);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_FRAMEBUFFER_SRGB);
    glClearColor(
        background_rgba.r,
        background_rgba.g,
        background_rgba.b,
        background_rgba.a);
    glClear(GL_COLOR_BUFFER_BIT);
}

bool LayerCompositePass::compositeRasterLayer(
    const LayerCompositeState& state,
    GLuint source_texture_id,
    Framebuffer& target) {
    if (!m_shader.isValid() || m_vao == 0 || !target.isValid()) {
        return false;
    }
    if (state.source_width == 0u || state.source_height == 0u) {
        return false;
    }
    if (source_texture_id == 0) {
        return false;
    }

    target.bind(true);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(
        GL_SRC_ALPHA,
        GL_ONE_MINUS_SRC_ALPHA,
        GL_ONE,
        GL_ONE_MINUS_SRC_ALPHA);
    glBlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD);

    m_shader.use();
    glUniform1i(m_uLayerTexture, 0);
    glUniformMatrix3fv(
        m_uCompositionToLayer,
        1,
        GL_FALSE,
        glm::value_ptr(state.composition_to_layer));
    glUniform2f(
        m_uLayerSize,
        static_cast<float>(state.source_width),
        static_cast<float>(state.source_height));
    glUniform1f(m_uOpacity, state.opacity);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, source_texture_id);

    glBindVertexArray(m_vao);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glBindVertexArray(0);

    return true;
}

bool LayerCompositePass::loadShader() {
    std::string vertex_source;
    std::string fragment_source;
    if (!Utilities::LoadString("assets/shaders/composite.vert", vertex_source) ||
        !Utilities::LoadString("assets/shaders/layer_composite.frag", fragment_source)) {
        ENGINE_LOG_ERROR("LayerCompositePass::loadShader - failed to load shader source from assets");
        return false;
    }

    m_shader.setName("LayerCompositePass");
    if (!m_shader.loadFromSource(vertex_source, fragment_source)) {
        ENGINE_LOG_ERROR("LayerCompositePass::loadShader - shader compile/link failed");
        return false;
    }

    m_uLayerTexture = glGetUniformLocation(m_shader.getProgram(), "uLayerTexture");
    m_uCompositionToLayer = glGetUniformLocation(m_shader.getProgram(), "uCompositionToLayer");
    m_uLayerSize = glGetUniformLocation(m_shader.getProgram(), "uLayerSize");
    m_uOpacity = glGetUniformLocation(m_shader.getProgram(), "uOpacity");
    if (m_uLayerTexture < 0 ||
        m_uCompositionToLayer < 0 ||
        m_uLayerSize < 0 ||
        m_uOpacity < 0) {
        ENGINE_LOG_ERROR("LayerCompositePass::loadShader - required uniform missing");
        return false;
    }

    m_shader.use();
    glUniform1i(m_uLayerTexture, 0);
    return true;
}

} // namespace AnimationAPP
