#include "rendering/brush_tip_preview_pass.h"

#include "platform/log.h"
#include "rendering/gl/pass_state.h"
#include "rendering/render_debug.h"
#include "rendering/render_target_desc.h"
#include "rendering/render_target_utils.h"
#include "utils/utilities.h"

#include <algorithm>
#include <string>

namespace AnimationAPP {

bool BrushTipPreviewPass::initialize() {
    if (!m_fullscreen_triangle.initialize()) {
        ENGINE_LOG_ERROR("BrushTipPreviewPass::initialize - failed to allocate VAO");
        return false;
    }
    return loadShader();
}

bool BrushTipPreviewPass::recreate() {
    if (!m_fullscreen_triangle.recreate()) {
        ENGINE_LOG_ERROR("BrushTipPreviewPass::recreate - failed to allocate VAO");
        return false;
    }
    m_underlay_scratch.destroy();
    if (m_shader.isValid()) {
        if (!m_shader.recreate()) {
            return false;
        }
        return loadShader();
    }
    return loadShader();
}

void BrushTipPreviewPass::shutdown() {
    m_shader.destroy();
    m_fullscreen_triangle.shutdown();
    m_underlay_scratch.destroy();
    m_uUnderlay = -1;
    m_uTipTexture = -1;
    m_uTipTextureArray = -1;
    m_uOutputSize = -1;
    m_uCenter = -1;
    m_uSize = -1;
    m_uAspect = -1;
    m_uRotation = -1;
    m_uTipMode = -1;
    m_uLayerIndex = -1;
    m_uTipTexelSize = -1;
}

bool BrushTipPreviewPass::render(Framebuffer& output_target, const BrushTipPreview& preview) {
    if (!preview.visible || !output_target.isValid()) {
        return true;
    }
    if (!m_shader.isValid() || !m_fullscreen_triangle.isValid()) {
        return false;
    }
    if (preview.output_size <= 0.0f ||
        output_target.getWidth() <= 0 ||
        output_target.getHeight() <= 0) {
        return true;
    }
    if (!ensureScratch(output_target.getWidth(), output_target.getHeight())) {
        return false;
    }
    if (!copyOutputToScratch(output_target)) {
        return false;
    }

    const int tip_mode = preview.outline_texture_array != 0u
        ? 2
        : (preview.outline_texture != 0u ? 1 : 0);

    output_target.bind(true, GL_FRAMEBUFFER);
    gl_pass::setOverwriteState(false);
    gl_pass::setAlphaOverBlendState();

    m_shader.use();
    glUniform1i(m_uUnderlay, 0);
    glUniform1i(m_uTipTexture, 1);
    glUniform1i(m_uTipTextureArray, 2);
    glUniform2f(
        m_uOutputSize,
        static_cast<float>(output_target.getWidth()),
        static_cast<float>(output_target.getHeight()));
    glUniform2f(m_uCenter, preview.output_position.x, preview.output_position.y);
    glUniform1f(m_uSize, preview.output_size);
    glUniform1f(m_uAspect, std::max(0.05f, preview.aspect));
    glUniform1f(m_uRotation, preview.rotation);
    glUniform1i(m_uTipMode, tip_mode);
    glUniform1f(m_uLayerIndex, preview.layer_index);
    glUniform2f(
        m_uTipTexelSize,
        preview.tip_width > 0 ? 1.0f / static_cast<float>(preview.tip_width) : 1.0f,
        preview.tip_height > 0 ? 1.0f / static_cast<float>(preview.tip_height) : 1.0f);

    const Texture2D* scratch_texture = m_underlay_scratch.getColorTexture();
    gl_pass::bindTexture2D(0u, scratch_texture ? scratch_texture->getID() : 0u);
    gl_pass::bindTexture2D(1u, preview.outline_texture);
    gl_pass::bindTextureArray(2u, preview.outline_texture_array);

    m_fullscreen_triangle.draw();
    render_debug_log_gl_errors("BrushTipPreviewPass::render");
    return true;
}

bool BrushTipPreviewPass::loadShader() {
    std::string vertex_source;
    std::string fragment_source;
    if (!Utilities::LoadString("assets/shaders/composite.vert", vertex_source) ||
        !Utilities::LoadString("assets/shaders/brush_tip_preview.frag", fragment_source)) {
        ENGINE_LOG_ERROR("BrushTipPreviewPass::loadShader - failed to load shader source");
        return false;
    }

    m_shader.destroy();
    m_shader.setName("BrushTipPreviewPass");
    m_shader.setSourceNames(
        "assets/shaders/composite.vert",
        "assets/shaders/brush_tip_preview.frag");
    if (!m_shader.loadFromSource(vertex_source, fragment_source)) {
        ENGINE_LOG_ERROR("BrushTipPreviewPass::loadShader - shader compile/link failed");
        return false;
    }

    const GLuint program = m_shader.getProgram();
    m_uUnderlay = glGetUniformLocation(program, "uUnderlay");
    m_uTipTexture = glGetUniformLocation(program, "uTipTexture");
    m_uTipTextureArray = glGetUniformLocation(program, "uTipTextureArray");
    m_uOutputSize = glGetUniformLocation(program, "uOutputSize");
    m_uCenter = glGetUniformLocation(program, "uCenter");
    m_uSize = glGetUniformLocation(program, "uSize");
    m_uAspect = glGetUniformLocation(program, "uAspect");
    m_uRotation = glGetUniformLocation(program, "uRotation");
    m_uTipMode = glGetUniformLocation(program, "uTipMode");
    m_uLayerIndex = glGetUniformLocation(program, "uLayerIndex");
    m_uTipTexelSize = glGetUniformLocation(program, "uTipTexelSize");

    if (m_uUnderlay < 0 ||
        m_uTipTexture < 0 ||
        m_uTipTextureArray < 0 ||
        m_uOutputSize < 0 ||
        m_uCenter < 0 ||
        m_uSize < 0 ||
        m_uAspect < 0 ||
        m_uRotation < 0 ||
        m_uTipMode < 0 ||
        m_uLayerIndex < 0) {
        ENGINE_LOG_ERROR("BrushTipPreviewPass::loadShader - required uniform missing");
        return false;
    }

    m_shader.use();
    glUniform1i(m_uUnderlay, 0);
    glUniform1i(m_uTipTexture, 1);
    glUniform1i(m_uTipTextureArray, 2);
    return true;
}

bool BrushTipPreviewPass::ensureScratch(int width, int height) {
    return ensure_framebuffer_target(
        m_underlay_scratch,
        "BrushTipPreviewUnderlay",
        make_output_rgba8_desc(width, height));
}

bool BrushTipPreviewPass::copyOutputToScratch(Framebuffer& output_target) {
    if (!output_target.isValid() || !m_underlay_scratch.isValid()) {
        return false;
    }

    output_target.bind(false, GL_READ_FRAMEBUFFER);
    m_underlay_scratch.bind(false, GL_DRAW_FRAMEBUFFER);
    glBlitFramebuffer(
        0,
        0,
        output_target.getWidth(),
        output_target.getHeight(),
        0,
        0,
        m_underlay_scratch.getWidth(),
        m_underlay_scratch.getHeight(),
        GL_COLOR_BUFFER_BIT,
        GL_NEAREST);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    render_debug_log_gl_errors("BrushTipPreviewPass::copyOutputToScratch");
    return true;
}

} // namespace AnimationAPP
