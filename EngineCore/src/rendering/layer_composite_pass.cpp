#include "rendering/layer_composite_pass.h"

#include "platform/log.h"
#include "rendering/gl/pass_state.h"
#include "rendering/render_debug.h"
#include "utils/utilities.h"

#include <string>
#include <gtc/type_ptr.hpp>

namespace AnimationAPP {

bool LayerCompositePass::initialize() {
    if (!m_fullscreen_triangle.initialize()) {
        ENGINE_LOG_ERROR("LayerCompositePass::initialize - failed to allocate VAO");
        return false;
    }

    return loadShader();
}

bool LayerCompositePass::recreate() {
    if (!m_fullscreen_triangle.recreate()) {
        ENGINE_LOG_ERROR("LayerCompositePass::recreate - failed to allocate VAO");
        return false;
    }

    if (m_shader.isValid()) {
        if (!m_shader.recreate()) {
            return false;
        }
        m_uLayerTexture = glGetUniformLocation(m_shader.getProgram(), "uLayerTexture");
        m_uDestinationTexture = glGetUniformLocation(m_shader.getProgram(), "uDestinationTexture");
        m_uCompositionToLayer = glGetUniformLocation(m_shader.getProgram(), "uCompositionToLayer");
        m_uLayerSize = glGetUniformLocation(m_shader.getProgram(), "uLayerSize");
        m_uOpacity = glGetUniformLocation(m_shader.getProgram(), "uOpacity");
        m_uUseDestination = glGetUniformLocation(m_shader.getProgram(), "uUseDestination");
        m_uDestinationColor = glGetUniformLocation(m_shader.getProgram(), "uDestinationColor");
        if (m_uLayerTexture < 0 ||
            m_uDestinationTexture < 0 ||
            m_uCompositionToLayer < 0 ||
            m_uLayerSize < 0 ||
            m_uOpacity < 0 ||
            m_uUseDestination < 0 ||
            m_uDestinationColor < 0) {
            ENGINE_LOG_ERROR("LayerCompositePass::recreate - required uniform missing");
            return false;
        }
        return true;
    }

    return loadShader();
}

void LayerCompositePass::shutdown() {
    m_shader.destroy();
    m_uLayerTexture = -1;
    m_uDestinationTexture = -1;
    m_uCompositionToLayer = -1;
    m_uLayerSize = -1;
    m_uOpacity = -1;
    m_uUseDestination = -1;
    m_uDestinationColor = -1;

    m_fullscreen_triangle.shutdown();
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
    gl_pass::setOverwriteState(false);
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
    if (!m_shader.isValid() || !m_fullscreen_triangle.isValid() || !target.isValid()) {
        if (render_debug_enabled()) {
            ENGINE_LOG_ERROR(
                "[render.debug] LayerCompositePass::composite invalid shader=%d vao=%u target_valid=%d",
                m_shader.isValid() ? 1 : 0,
                m_fullscreen_triangle.isValid() ? 1u : 0u,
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
    gl_pass::setOverwriteState(false);
    gl_pass::setAlphaOverBlendState();

    m_shader.use();
    glUniform1i(m_uLayerTexture, 0);
    glUniform1i(m_uUseDestination, 0);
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
    glUniform4f(m_uDestinationColor, 0.0f, 0.0f, 0.0f, 0.0f);

    gl_pass::bindTexture2D(gl_pass::kSourceTextureUnit, source_texture_id);
    gl_pass::bindTexture2D(gl_pass::kScratchTextureUnit, source_texture_id);

    m_fullscreen_triangle.draw();
    render_debug_log_gl_errors("LayerCompositePass::compositeRasterLayer draw");

    return true;
}

bool LayerCompositePass::compositeRasterLayerStraight(
    const LayerCompositeState& state,
    GLuint source_texture_id,
    const Framebuffer& destination,
    Framebuffer& target) {
    if (!m_shader.isValid() || !m_fullscreen_triangle.isValid() ||
        !destination.isValid() || !target.isValid()) {
        return false;
    }
    if (state.source_width == 0u || state.source_height == 0u || source_texture_id == 0) {
        return false;
    }
    const Texture2D* destination_texture = destination.getColorTexture();
    if (!destination_texture || !destination_texture->isValid()) {
        return false;
    }

    target.bind(true);
    gl_pass::setOverwriteState(false);

    m_shader.use();
    glUniform1i(m_uLayerTexture, 0);
    glUniform1i(m_uDestinationTexture, 1);
    glUniform1i(m_uUseDestination, 1);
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

    gl_pass::bindTexture2D(gl_pass::kSourceTextureUnit, source_texture_id);
    gl_pass::bindTexture2D(gl_pass::kScratchTextureUnit, destination_texture->getID());

    m_fullscreen_triangle.draw();
    render_debug_log_gl_errors("LayerCompositePass::compositeRasterLayerStraight draw");
    return true;
}

bool LayerCompositePass::compositeRasterLayerOverColor(
    const LayerCompositeState& state,
    GLuint source_texture_id,
    const glm::vec4& destination_color,
    Framebuffer& target) {
    if (!m_shader.isValid() || !m_fullscreen_triangle.isValid() ||
        !target.isValid()) {
        return false;
    }
    if (state.source_width == 0u || state.source_height == 0u || source_texture_id == 0) {
        return false;
    }

    target.bind(true);
    gl_pass::setOverwriteState(false);

    m_shader.use();
    glUniform1i(m_uLayerTexture, 0);
    glUniform1i(m_uDestinationTexture, 1);
    glUniform1i(m_uUseDestination, 0);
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
    glUniform4f(
        m_uDestinationColor,
        destination_color.r,
        destination_color.g,
        destination_color.b,
        destination_color.a);

    gl_pass::bindTexture2D(gl_pass::kSourceTextureUnit, source_texture_id);
    gl_pass::bindTexture2D(gl_pass::kScratchTextureUnit, source_texture_id);

    m_fullscreen_triangle.draw();
    render_debug_log_gl_errors("LayerCompositePass::compositeRasterLayerOverColor draw");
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
    m_shader.setSourceNames(
        "assets/shaders/composite.vert",
        "assets/shaders/layer_composite.frag");
    if (!m_shader.loadFromSource(vertex_source, fragment_source)) {
        ENGINE_LOG_ERROR("LayerCompositePass::loadShader - shader compile/link failed");
        return false;
    }

    m_uLayerTexture = glGetUniformLocation(m_shader.getProgram(), "uLayerTexture");
    m_uDestinationTexture = glGetUniformLocation(m_shader.getProgram(), "uDestinationTexture");
    m_uCompositionToLayer = glGetUniformLocation(m_shader.getProgram(), "uCompositionToLayer");
    m_uLayerSize = glGetUniformLocation(m_shader.getProgram(), "uLayerSize");
    m_uOpacity = glGetUniformLocation(m_shader.getProgram(), "uOpacity");
    m_uUseDestination = glGetUniformLocation(m_shader.getProgram(), "uUseDestination");
    m_uDestinationColor = glGetUniformLocation(m_shader.getProgram(), "uDestinationColor");
    if (m_uLayerTexture < 0 ||
        m_uDestinationTexture < 0 ||
        m_uCompositionToLayer < 0 ||
        m_uLayerSize < 0 ||
        m_uOpacity < 0 ||
        m_uUseDestination < 0 ||
        m_uDestinationColor < 0) {
        ENGINE_LOG_ERROR("LayerCompositePass::loadShader - required uniform missing");
        return false;
    }

    m_shader.use();
    glUniform1i(m_uLayerTexture, 0);
    glUniform1i(m_uDestinationTexture, 1);
    glUniform1i(m_uUseDestination, 0);
    glUniform4f(m_uDestinationColor, 0.0f, 0.0f, 0.0f, 0.0f);
    return true;
}

} // namespace AnimationAPP
