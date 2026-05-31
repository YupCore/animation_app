#include "rendering/brush_tip_preview_pass.h"

#include "platform/log.h"
#include "rendering/gl/gl_render_device.h"
#include "rendering/render_debug.h"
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
    if (!m_device_acquired && !GlRenderDevice::acquireSharedState()) {
        ENGINE_LOG_ERROR("BrushTipPreviewPass::initialize - failed to allocate shared VAO");
        return false;
    }
    m_device_acquired = true;
    if (loadShader()) {
        return true;
    }
    GlRenderDevice::releaseSharedState();
    m_device_acquired = false;
    return false;
}

bool BrushTipPreviewPass::recreate() {
    if (!m_device_acquired) {
        if (!GlRenderDevice::acquireSharedState()) {
            ENGINE_LOG_ERROR("BrushTipPreviewPass::recreate - failed to allocate shared VAO");
            return false;
        }
        m_device_acquired = true;
    } else if (!GlRenderDevice::recreateSharedState()) {
        ENGINE_LOG_ERROR("BrushTipPreviewPass::recreate - failed to recreate shared VAO");
        return false;
    }
    if (m_shader.isValid()) {
        if (!m_shader.recreate()) {
            return false;
        }
        return loadShader();
    }
    return loadShader();
}

void BrushTipPreviewPass::shutdown() {
    m_underlaySnapshot.destroy();
    m_shader.destroy();
    if (m_device_acquired) {
        GlRenderDevice::releaseSharedState();
        m_device_acquired = false;
    }
    m_uTipTexture = -1;
    m_uTipTextureArray = -1;
    m_uUnderlay = -1;
    m_uUnderlaySize = -1;
    m_uUseUnderlay = -1;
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
    (void)underlay_target;
    if (!preview.visible || !output_target.isValid()) {
        return true;
    }
    if (!m_shader.isValid() || !GlRenderDevice::sharedStateReady()) {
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

    const int tip_mode = preview.outline_texture_array != 0u
        ? 2
        : (preview.outline_texture != 0u ? 1 : 0);
    const bool has_underlay = copyOutputToUnderlaySnapshot(output_target);

    GlRenderDevice::bindFramebuffer(output_target, true, GL_FRAMEBUFFER);
    GlRenderDevice::setAlphaOverBlendState(false);

    m_shader.use();
    glUniform1i(m_uTipTexture, 0);
    glUniform1i(m_uTipTextureArray, 1);
    glUniform1i(m_uUnderlay, 2);
    glUniform1i(m_uUseUnderlay, has_underlay ? 1 : 0);
    glUniform2f(
        m_uUnderlaySize,
        static_cast<float>(output_target.getWidth()),
        static_cast<float>(output_target.getHeight()));
    glUniform2f(
        m_uCenter,
        framebuffer_preview.output_position.x,
        framebuffer_preview.output_position.y);
    glUniform1f(m_uSize, framebuffer_preview.output_size);
    glUniform1f(m_uAspect, std::max(0.05f, framebuffer_preview.aspect));
    glUniform1f(m_uRotation, -framebuffer_preview.rotation);
    glUniform1i(m_uTipMode, tip_mode);
    glUniform1f(m_uLayerIndex, preview.layer_index);
    GlRenderDevice::bindTexture2D(0u, preview.outline_texture);
    GlRenderDevice::bindTextureArray(1u, preview.outline_texture_array);
    GlRenderDevice::bindTexture2D(
        2u,
        has_underlay && m_underlaySnapshot.getColorTexture()
            ? m_underlaySnapshot.getColorTexture()->getID()
            : 0u);

    GlRenderDevice::setScissorRect(bounds.x, bounds.y, bounds.width, bounds.height);
    GlRenderDevice::drawFullscreenTriangle();
    GlRenderDevice::disableScissor();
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
    m_uTipTexture = glGetUniformLocation(program, "uTipTexture");
    m_uTipTextureArray = glGetUniformLocation(program, "uTipTextureArray");
    m_uUnderlay = glGetUniformLocation(program, "uUnderlay");
    m_uUnderlaySize = glGetUniformLocation(program, "uUnderlaySize");
    m_uUseUnderlay = glGetUniformLocation(program, "uUseUnderlay");
    m_uCenter = glGetUniformLocation(program, "uCenter");
    m_uSize = glGetUniformLocation(program, "uSize");
    m_uAspect = glGetUniformLocation(program, "uAspect");
    m_uRotation = glGetUniformLocation(program, "uRotation");
    m_uTipMode = glGetUniformLocation(program, "uTipMode");
    m_uLayerIndex = glGetUniformLocation(program, "uLayerIndex");

    if (m_uTipTexture < 0 ||
        m_uTipTextureArray < 0 ||
        m_uUnderlay < 0 ||
        m_uUnderlaySize < 0 ||
        m_uUseUnderlay < 0 ||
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
    glUniform1i(m_uTipTexture, 0);
    glUniform1i(m_uTipTextureArray, 1);
    glUniform1i(m_uUnderlay, 2);
    return true;
}

bool BrushTipPreviewPass::ensureUnderlaySnapshot(int width, int height) {
    if (width <= 0 || height <= 0) {
        return false;
    }
    if (m_underlaySnapshot.isValid() &&
        m_underlaySnapshot.getWidth() == width &&
        m_underlaySnapshot.getHeight() == height) {
        return true;
    }
    return m_underlaySnapshot.create(
        "BrushTipPreviewUnderlaySnapshot",
        width,
        height,
        false,
        GL_RGBA8,
        GL_RGBA,
        GL_UNSIGNED_BYTE,
        GL_NEAREST,
        GL_CLAMP_TO_EDGE);
}

bool BrushTipPreviewPass::copyOutputToUnderlaySnapshot(
    const Framebuffer& output_target) {
    const int width = output_target.getWidth();
    const int height = output_target.getHeight();
    if (!output_target.isValid() || !ensureUnderlaySnapshot(width, height)) {
        return false;
    }

    GlRenderDevice::bindFramebuffer(output_target, false, GL_READ_FRAMEBUFFER);
    GlRenderDevice::bindFramebuffer(m_underlaySnapshot, false, GL_DRAW_FRAMEBUFFER);
    glBlitFramebuffer(
        0,
        0,
        width,
        height,
        0,
        0,
        width,
        height,
        GL_COLOR_BUFFER_BIT,
        GL_NEAREST);
    render_debug_log_gl_errors("BrushTipPreviewPass::copyOutputToUnderlaySnapshot");
    return true;
}

} // namespace AnimationAPP
