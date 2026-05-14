#include "rendering/layer_composite_pass.h"

#include "platform/log.h"
#include "rendering/render_debug.h"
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
    if (render_debug_enabled()) {
        const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
        ENGINE_LOG(
            "[render.debug] LayerCompositePass::begin target_fbo=%u size=%dx%d status=0x%x bg=(%.3f,%.3f,%.3f,%.3f)",
            target.getID(),
            target.getWidth(),
            target.getHeight(),
            status,
            background_rgba.r,
            background_rgba.g,
            background_rgba.b,
            background_rgba.a);
    }
    glDisable(GL_BLEND);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_FRAMEBUFFER_SRGB);
    glClearColor(
        background_rgba.r,
        background_rgba.g,
        background_rgba.b,
        background_rgba.a);
    glClear(GL_COLOR_BUFFER_BIT);
    render_debug_log_gl_errors("LayerCompositePass::beginCompositionTarget");
}

bool LayerCompositePass::compositeRasterLayer(
    const LayerCompositeState& state,
    GLuint source_texture_id,
    Framebuffer& target) {
    if (!m_shader.isValid() || m_vao == 0 || !target.isValid()) {
        if (render_debug_enabled()) {
            ENGINE_LOG_ERROR(
                "[render.debug] LayerCompositePass::composite invalid shader=%d vao=%u target_valid=%d",
                m_shader.isValid() ? 1 : 0,
                m_vao,
                target.isValid() ? 1 : 0);
        }
        return false;
    }
    if (state.source_width == 0u || state.source_height == 0u) {
        if (render_debug_enabled()) {
            ENGINE_LOG_ERROR(
                "[render.debug] LayerCompositePass::composite invalid source size layer=%u size=%ux%u",
                state.layer_id,
                state.source_width,
                state.source_height);
        }
        return false;
    }
    if (source_texture_id == 0) {
        if (render_debug_enabled()) {
            ENGINE_LOG_ERROR(
                "[render.debug] LayerCompositePass::composite missing source texture layer=%u",
                state.layer_id);
        }
        return false;
    }

    target.bind(true);
    if (render_debug_enabled()) {
        const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
        ENGINE_LOG(
            "[render.debug] LayerCompositePass::composite layer=%u source_tex=%u source_size=%ux%u "
            "target_fbo=%u target_size=%dx%d opacity=%.3f status=0x%x "
            "comp_to_layer=[%.3f %.3f %.3f | %.3f %.3f %.3f | %.3f %.3f %.3f]",
            state.layer_id,
            source_texture_id,
            state.source_width,
            state.source_height,
            target.getID(),
            target.getWidth(),
            target.getHeight(),
            state.opacity,
            status,
            state.composition_to_layer[0][0],
            state.composition_to_layer[1][0],
            state.composition_to_layer[2][0],
            state.composition_to_layer[0][1],
            state.composition_to_layer[1][1],
            state.composition_to_layer[2][1],
            state.composition_to_layer[0][2],
            state.composition_to_layer[1][2],
            state.composition_to_layer[2][2]);
    }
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
    render_debug_log_gl_errors("LayerCompositePass::compositeRasterLayer draw");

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
