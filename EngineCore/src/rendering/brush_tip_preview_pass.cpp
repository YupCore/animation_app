#include "rendering/brush_tip_preview_pass.h"

#include "platform/log.h"
#include "rendering/gl/pass_state.h"
#include "rendering/render_debug.h"
#include "rendering/render_target_desc.h"
#include "rendering/render_target_utils.h"
#include "utils/utilities.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace AnimationAPP {

namespace {

struct PreviewBounds {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
};

bool computePreviewBounds(
    const BrushTipPreview& preview,
    int target_width,
    int target_height,
    PreviewBounds* out_bounds) {
    if (!out_bounds || target_width <= 0 || target_height <= 0) {
        return false;
    }

    const float size = std::max(1.0f, preview.output_size);
    const float aspect = std::max(0.05f, preview.aspect);
    const float half_width = size * 0.5f + 2.0f;
    const float half_height = size * aspect * 0.5f + 2.0f;
    const float c = std::abs(std::cos(preview.rotation));
    const float s = std::abs(std::sin(preview.rotation));
    const float extent_x = c * half_width + s * half_height + 2.0f;
    const float extent_y = s * half_width + c * half_height + 2.0f;

    const int min_x = std::clamp(
        static_cast<int>(std::floor(preview.output_position.x - extent_x)),
        0,
        target_width);
    const int min_y = std::clamp(
        static_cast<int>(std::floor(preview.output_position.y - extent_y)),
        0,
        target_height);
    const int max_x = std::clamp(
        static_cast<int>(std::ceil(preview.output_position.x + extent_x)),
        0,
        target_width);
    const int max_y = std::clamp(
        static_cast<int>(std::ceil(preview.output_position.y + extent_y)),
        0,
        target_height);
    if (max_x <= min_x || max_y <= min_y) {
        return false;
    }

    out_bounds->x = min_x;
    out_bounds->y = min_y;
    out_bounds->width = max_x - min_x;
    out_bounds->height = max_y - min_y;
    return true;
}

} // namespace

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
    m_uUnderlayOrigin = -1;
    m_uUnderlaySize = -1;
    m_uCenter = -1;
    m_uSize = -1;
    m_uAspect = -1;
    m_uRotation = -1;
    m_uTipMode = -1;
    m_uLayerIndex = -1;
}

bool BrushTipPreviewPass::render(
    Framebuffer& output_target,
    const BrushTipPreview& preview,
    const Framebuffer* underlay_target) {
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
    BrushTipPreview framebuffer_preview = preview;
    framebuffer_preview.output_position.y =
        static_cast<float>(output_target.getHeight()) - preview.output_position.y;
    PreviewBounds bounds;
    if (!computePreviewBounds(
            framebuffer_preview,
            output_target.getWidth(),
            output_target.getHeight(),
            &bounds)) {
        return true;
    }
    if (!ensureScratch(bounds.width, bounds.height)) {
        return false;
    }
    if (!copyUnderlayToScratch(
            output_target,
            underlay_target,
            framebuffer_preview,
            bounds.x,
            bounds.y,
            bounds.width,
            bounds.height)) {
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
        m_uUnderlayOrigin,
        static_cast<float>(bounds.x),
        static_cast<float>(bounds.y));
    glUniform2f(
        m_uUnderlaySize,
        static_cast<float>(bounds.width),
        static_cast<float>(bounds.height));
    glUniform2f(
        m_uCenter,
        framebuffer_preview.output_position.x,
        framebuffer_preview.output_position.y);
    glUniform1f(m_uSize, framebuffer_preview.output_size);
    glUniform1f(m_uAspect, std::max(0.05f, framebuffer_preview.aspect));
    glUniform1f(m_uRotation, framebuffer_preview.rotation);
    glUniform1i(m_uTipMode, tip_mode);
    glUniform1f(m_uLayerIndex, preview.layer_index);
    const Texture2D* scratch_texture = m_underlay_scratch.getColorTexture();
    gl_pass::bindTexture2D(0u, scratch_texture ? scratch_texture->getID() : 0u);
    gl_pass::bindTexture2D(1u, preview.outline_texture);
    gl_pass::bindTextureArray(2u, preview.outline_texture_array);

    glEnable(GL_SCISSOR_TEST);
    glScissor(bounds.x, bounds.y, bounds.width, bounds.height);
    m_fullscreen_triangle.draw();
    glDisable(GL_SCISSOR_TEST);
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
    m_uUnderlayOrigin = glGetUniformLocation(program, "uUnderlayOrigin");
    m_uUnderlaySize = glGetUniformLocation(program, "uUnderlaySize");
    m_uCenter = glGetUniformLocation(program, "uCenter");
    m_uSize = glGetUniformLocation(program, "uSize");
    m_uAspect = glGetUniformLocation(program, "uAspect");
    m_uRotation = glGetUniformLocation(program, "uRotation");
    m_uTipMode = glGetUniformLocation(program, "uTipMode");
    m_uLayerIndex = glGetUniformLocation(program, "uLayerIndex");

    if (m_uUnderlay < 0 ||
        m_uTipTexture < 0 ||
        m_uTipTextureArray < 0 ||
        m_uUnderlayOrigin < 0 ||
        m_uUnderlaySize < 0 ||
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

bool BrushTipPreviewPass::copyUnderlayToScratch(
    Framebuffer& output_target,
    const Framebuffer* underlay_target,
    const BrushTipPreview& preview,
    int x,
    int y,
    int width,
    int height) {
    const Framebuffer* source_target = underlay_target ? underlay_target : &output_target;
    if (!source_target->isValid() || !m_underlay_scratch.isValid()) {
        return false;
    }
    if (width <= 0 || height <= 0) {
        return true;
    }

    const int output_width = output_target.getWidth();
    const int output_height = output_target.getHeight();
    const int source_width = source_target->getWidth();
    const int source_height = source_target->getHeight();
    if (output_width <= 0 || output_height <= 0 || source_width <= 0 || source_height <= 0) {
        return false;
    }

    int src_x0 = x;
    int src_y0 = y;
    int src_x1 = x + width;
    int src_y1 = y + height;
    if (underlay_target) {
        const float scale_x = std::isfinite(preview.underlay_scale.x)
            ? preview.underlay_scale.x
            : 1.0f;
        const float scale_y = std::isfinite(preview.underlay_scale.y)
            ? preview.underlay_scale.y
            : 1.0f;
        const float offset_x = std::isfinite(preview.underlay_offset.x)
            ? preview.underlay_offset.x
            : 0.0f;
        const float offset_y = std::isfinite(preview.underlay_offset.y)
            ? preview.underlay_offset.y
            : 0.0f;
        src_x0 = std::clamp(static_cast<int>(std::floor(offset_x + static_cast<float>(x) * scale_x)), 0, source_width);
        src_y0 = std::clamp(static_cast<int>(std::floor(offset_y + static_cast<float>(y) * scale_y)), 0, source_height);
        src_x1 = std::clamp(static_cast<int>(std::ceil(offset_x + static_cast<float>(x + width) * scale_x)), 0, source_width);
        src_y1 = std::clamp(static_cast<int>(std::ceil(offset_y + static_cast<float>(y + height) * scale_y)), 0, source_height);
        if (src_x1 <= src_x0 || src_y1 <= src_y0) {
            return true;
        }
    } else if (source_width != output_width || source_height != output_height) {
        const float scale_x = static_cast<float>(source_width) / static_cast<float>(output_width);
        const float scale_y = static_cast<float>(source_height) / static_cast<float>(output_height);
        src_x0 = std::clamp(static_cast<int>(std::floor(static_cast<float>(x) * scale_x)), 0, source_width);
        src_y0 = std::clamp(static_cast<int>(std::floor(static_cast<float>(y) * scale_y)), 0, source_height);
        src_x1 = std::clamp(static_cast<int>(std::ceil(static_cast<float>(x + width) * scale_x)), 0, source_width);
        src_y1 = std::clamp(static_cast<int>(std::ceil(static_cast<float>(y + height) * scale_y)), 0, source_height);
        if (src_x1 <= src_x0 || src_y1 <= src_y0) {
            return true;
        }
    }

    source_target->bind(false, GL_READ_FRAMEBUFFER);
    m_underlay_scratch.bind(false, GL_DRAW_FRAMEBUFFER);
    glBlitFramebuffer(
        src_x0,
        src_y0,
        src_x1,
        src_y1,
        0,
        0,
        width,
        height,
        GL_COLOR_BUFFER_BIT,
        GL_NEAREST);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    render_debug_log_gl_errors("BrushTipPreviewPass::copyUnderlayToScratch");
    return true;
}

} // namespace AnimationAPP
