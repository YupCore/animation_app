#include "rendering/overlays/brush_tip_preview_pass.h"

#include "common/log.h"
#include "gpu/gl_helpers.h"
#include "rendering/render_debug.h"
#include "common/utilities.h"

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
    if (!m_triangle.initialize()) {
        ENGINE_LOG_ERROR(
            "BrushTipPreviewPass::initialize - failed to allocate fullscreen triangle");
        return false;
    }
    return loadShader();
}

bool BrushTipPreviewPass::recreate() {
    if (!m_triangle.recreate()) {
        ENGINE_LOG_ERROR(
            "BrushTipPreviewPass::recreate - failed to allocate fullscreen triangle");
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
    m_triangle.shutdown();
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
    if (!m_shader.isValid() || !m_triangle.isValid()) {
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
            preview,
            output_target.getWidth(),
            output_target.getHeight(),
            &bounds)) {
        return true;
    }
    const int underlay_margin = 4;
    const int underlay_x = std::max(0, bounds.x - underlay_margin);
    const int underlay_y = std::max(0, bounds.y - underlay_margin);
    const int underlay_right = std::min(
        output_target.getWidth(),
        bounds.x + bounds.width + underlay_margin);
    const int underlay_bottom = std::min(
        output_target.getHeight(),
        bounds.y + bounds.height + underlay_margin);
    const int underlay_width = std::max(0, underlay_right - underlay_x);
    const int underlay_height = std::max(0, underlay_bottom - underlay_y);

    const int tip_mode = preview.outline_texture_array != 0u
        ? 2
        : (preview.outline_texture != 0u ? 1 : 0);
    const bool has_underlay =
        underlay_width > 0 &&
        underlay_height > 0 &&
        copyOutputToUnderlaySnapshot(
            output_target,
            underlay_x,
            underlay_y,
            underlay_width,
            underlay_height);

    GlHelpers::bindFramebuffer(output_target, true, GL_FRAMEBUFFER);
    const ScopedBlendState blend_state(GlHelpers::BlendMode::AlphaOver);

    m_shader.use();
    m_shader.setInt(m_uTipTexture, 0);
    m_shader.setInt(m_uTipTextureArray, 1);
    m_shader.setInt(m_uUnderlay, 2);
    m_shader.setInt(m_uUseUnderlay, has_underlay ? 1 : 0);
    m_shader.setVec2(
        m_uUnderlaySize,
        static_cast<float>(output_target.getWidth()),
        static_cast<float>(output_target.getHeight()));
    m_shader.setVec2(
        m_uCenter,
        framebuffer_preview.output_position.x,
        framebuffer_preview.output_position.y);
    m_shader.setFloat(m_uSize, framebuffer_preview.output_size);
    m_shader.setFloat(m_uAspect, std::max(0.05f, framebuffer_preview.aspect));
    m_shader.setFloat(m_uRotation, -framebuffer_preview.rotation);
    m_shader.setInt(m_uTipMode, tip_mode);
    m_shader.setFloat(m_uLayerIndex, preview.layer_index);
    GlHelpers::bindTexture2D(0u, preview.outline_texture);
    GlHelpers::bindTextureArray(1u, preview.outline_texture_array);
    GlHelpers::bindTexture2D(
        2u,
        has_underlay && m_underlaySnapshot.getColorTexture()
            ? m_underlaySnapshot.getColorTexture()->getID()
            : 0u);

    const ScopedScissor scissor(
        output_target.getHeight(),
        bounds.x,
        bounds.y,
        bounds.width,
        bounds.height);
    m_triangle.draw();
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

    m_uTipTexture = m_shader.getUniformLocation("uTipTexture");
    m_uTipTextureArray = m_shader.getUniformLocation("uTipTextureArray");
    m_uUnderlay = m_shader.getUniformLocation("uUnderlay");
    m_uUnderlaySize = m_shader.getUniformLocation("uUnderlaySize");
    m_uUseUnderlay = m_shader.getUniformLocation("uUseUnderlay");
    m_uCenter = m_shader.getUniformLocation("uCenter");
    m_uSize = m_shader.getUniformLocation("uSize");
    m_uAspect = m_shader.getUniformLocation("uAspect");
    m_uRotation = m_shader.getUniformLocation("uRotation");
    m_uTipMode = m_shader.getUniformLocation("uTipMode");
    m_uLayerIndex = m_shader.getUniformLocation("uLayerIndex");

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
    m_shader.setInt(m_uTipTexture, 0);
    m_shader.setInt(m_uTipTextureArray, 1);
    m_shader.setInt(m_uUnderlay, 2);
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
    const Framebuffer& output_target,
    int x,
    int y,
    int copy_width,
    int copy_height) {
    const int output_width = output_target.getWidth();
    const int output_height = output_target.getHeight();
    if (!output_target.isValid() ||
        !ensureUnderlaySnapshot(output_width, output_height)) {
        return false;
    }
    const GlHelpers::GlRect gl_rect =
        GlHelpers::topLeftRectToGlRect(
            output_height,
            x,
            y,
            copy_width,
            copy_height);

    GlHelpers::blitFramebufferColor(
        output_target,
        gl_rect.x,
        gl_rect.y,
        gl_rect.width,
        gl_rect.height,
        m_underlaySnapshot,
        gl_rect.x,
        gl_rect.y,
        gl_rect.width,
        gl_rect.height,
        GL_NEAREST);
    render_debug_log_gl_errors("BrushTipPreviewPass::copyOutputToUnderlaySnapshot");
    return true;
}

} // namespace AnimationAPP
