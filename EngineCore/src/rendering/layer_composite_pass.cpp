#include "rendering/layer_composite_pass.h"

#include "platform/log.h"
#include "rendering/gl/gl_render_device.h"
#include "rendering/render_debug.h"
#include "utils/utilities.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <string>
#include <gtc/type_ptr.hpp>

namespace AnimationAPP {

LayerCompositeRequest::LayerCompositeRequest(
    const LayerCompositeState& state,
    GLuint source_texture_id,
    LayerCompositeDestinationMode destination_mode,
    const Framebuffer* destination_framebuffer,
    const glm::vec4& destination_color,
    const glm::vec4& tint,
    LayerCompositeTintMode tint_mode,
    Framebuffer& target)
    : m_state(&state),
      m_source_texture_id(source_texture_id),
      m_destination_mode(destination_mode),
      m_destination_framebuffer(destination_framebuffer),
      m_destination_color(destination_color),
      m_tint(tint),
      m_tint_mode(tint_mode),
      m_target(&target) {}

LayerCompositeRequest LayerCompositeRequest::overFramebuffer(
    const LayerCompositeState& state,
    GLuint source_texture_id,
    const Framebuffer& destination,
    Framebuffer& target,
    const glm::vec4& tint,
    LayerCompositeTintMode tint_mode) {
    return LayerCompositeRequest(
        state,
        source_texture_id,
        LayerCompositeDestinationMode::Framebuffer,
        &destination,
        glm::vec4(0.0f),
        tint,
        tint_mode,
        target);
}

LayerCompositeRequest LayerCompositeRequest::overColor(
    const LayerCompositeState& state,
    GLuint source_texture_id,
    const glm::vec4& destination_color,
    Framebuffer& target,
    const glm::vec4& tint,
    LayerCompositeTintMode tint_mode) {
    return LayerCompositeRequest(
        state,
        source_texture_id,
        LayerCompositeDestinationMode::SolidColor,
        nullptr,
        destination_color,
        tint,
        tint_mode,
        target);
}

namespace {
struct ScissorRect {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
};

enum class SourceScissorMode {
    None,
    Applied,
    SkipDraw,
};

SourceScissorMode compute_source_scissor(
    const LayerCompositeState& state,
    const Framebuffer& target,
    ScissorRect* out_rect) {
    if (!out_rect || target.getWidth() <= 0 || target.getHeight() <= 0) {
        return SourceScissorMode::SkipDraw;
    }

    const std::uint32_t source_texture_width =
        state.source_texture_width == 0u ? state.source_width : state.source_texture_width;
    const std::uint32_t source_texture_height =
        state.source_texture_height == 0u ? state.source_height : state.source_texture_height;
    if (source_texture_width == 0u || source_texture_height == 0u) {
        return SourceScissorMode::SkipDraw;
    }
    const bool has_source_clip = !raster_rect_empty(state.source_clip_rect);
    if (!has_source_clip &&
        state.source_origin.x == 0.0f &&
        state.source_origin.y == 0.0f &&
        source_texture_width == state.source_width &&
        source_texture_height == state.source_height) {
        return SourceScissorMode::None;
    }

    RasterIntRect source_rect{
        static_cast<int>(std::floor(state.source_origin.x)),
        static_cast<int>(std::floor(state.source_origin.y)),
        static_cast<int>(source_texture_width),
        static_cast<int>(source_texture_height),
    };
    if (has_source_clip) {
        source_rect = raster_rect_intersection(source_rect, state.source_clip_rect);
        if (raster_rect_empty(source_rect)) {
            return SourceScissorMode::SkipDraw;
        }
    }

    const glm::mat3 layer_to_composition = glm::inverse(state.composition_to_layer);
    const float left = static_cast<float>(source_rect.x);
    const float top = static_cast<float>(source_rect.y);
    const float right = static_cast<float>(source_rect.x + source_rect.width);
    const float bottom = static_cast<float>(source_rect.y + source_rect.height);
    const std::array<glm::vec2, 4> corners = {
        glm::vec2(left, top),
        glm::vec2(right, top),
        glm::vec2(right, bottom),
        glm::vec2(left, bottom),
    };

    float min_x = std::numeric_limits<float>::infinity();
    float min_y = std::numeric_limits<float>::infinity();
    float max_x = -std::numeric_limits<float>::infinity();
    float max_y = -std::numeric_limits<float>::infinity();
    for (glm::vec2 corner : corners) {
        const glm::vec3 p = layer_to_composition * glm::vec3(corner, 1.0f);
        if (!std::isfinite(p.x) || !std::isfinite(p.y)) {
            return SourceScissorMode::SkipDraw;
        }
        min_x = std::min(min_x, p.x);
        min_y = std::min(min_y, p.y);
        max_x = std::max(max_x, p.x);
        max_y = std::max(max_y, p.y);
    }

    const int min_x_px = std::clamp(
        static_cast<int>(std::floor(min_x)),
        0,
        target.getWidth());
    const int max_x_px = std::clamp(
        static_cast<int>(std::ceil(max_x)),
        0,
        target.getWidth());
    const int min_y_top_px = std::clamp(
        static_cast<int>(std::floor(min_y)),
        0,
        target.getHeight());
    const int max_y_top_px = std::clamp(
        static_cast<int>(std::ceil(max_y)),
        0,
        target.getHeight());
    if (max_x_px <= min_x_px || max_y_top_px <= min_y_top_px) {
        return SourceScissorMode::SkipDraw;
    }

    const GlRenderDevice::GlRect gl_rect = GlRenderDevice::topLeftRectToGlRect(
        target.getHeight(),
        min_x_px,
        min_y_top_px,
        max_x_px - min_x_px,
        max_y_top_px - min_y_top_px);
    out_rect->x = gl_rect.x;
    out_rect->y = gl_rect.y;
    out_rect->width = gl_rect.width;
    out_rect->height = gl_rect.height;
    return SourceScissorMode::Applied;
}

SourceScissorMode apply_source_scissor(const LayerCompositeState& state, const Framebuffer& target) {
    ScissorRect rect;
    const SourceScissorMode mode = compute_source_scissor(state, target, &rect);
    if (mode != SourceScissorMode::Applied) {
        return mode;
    }
    GlRenderDevice::setScissorRect(rect.x, rect.y, rect.width, rect.height);
    return SourceScissorMode::Applied;
}
}

bool LayerCompositePass::initialize() {
    if (!m_device_acquired && !GlRenderDevice::acquireSharedState()) {
        ENGINE_LOG_ERROR("LayerCompositePass::initialize - failed to allocate shared VAO");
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

bool LayerCompositePass::recreate() {
    if (!m_device_acquired) {
        if (!GlRenderDevice::acquireSharedState()) {
            ENGINE_LOG_ERROR("LayerCompositePass::recreate - failed to allocate shared VAO");
            return false;
        }
        m_device_acquired = true;
    } else if (!GlRenderDevice::recreateSharedState()) {
        ENGINE_LOG_ERROR("LayerCompositePass::recreate - failed to recreate shared VAO");
        return false;
    }

    if (m_shader.isValid()) {
        if (!m_shader.recreate()) {
            return false;
        }
        m_uLayerTexture = glGetUniformLocation(m_shader.getProgram(), "uLayerTexture");
        m_uDestinationTexture = glGetUniformLocation(m_shader.getProgram(), "uDestinationTexture");
        m_uCompositionToLayer = glGetUniformLocation(m_shader.getProgram(), "uCompositionToLayer");
        m_uTargetSize = glGetUniformLocation(m_shader.getProgram(), "uTargetSize");
        m_uLayerSize = glGetUniformLocation(m_shader.getProgram(), "uLayerSize");
        m_uSourceOrigin = glGetUniformLocation(m_shader.getProgram(), "uSourceOrigin");
        m_uSourceTextureSize = glGetUniformLocation(m_shader.getProgram(), "uSourceTextureSize");
        m_uOpacity = glGetUniformLocation(m_shader.getProgram(), "uOpacity");
        m_uUseDestination = glGetUniformLocation(m_shader.getProgram(), "uUseDestination");
        m_uDestinationColor = glGetUniformLocation(m_shader.getProgram(), "uDestinationColor");
        m_uTintMode = glGetUniformLocation(m_shader.getProgram(), "uTintMode");
        m_uTint = glGetUniformLocation(m_shader.getProgram(), "uTint");
        if (m_uLayerTexture < 0 ||
            m_uDestinationTexture < 0 ||
            m_uCompositionToLayer < 0 ||
            m_uTargetSize < 0 ||
            m_uLayerSize < 0 ||
            m_uSourceOrigin < 0 ||
            m_uSourceTextureSize < 0 ||
            m_uOpacity < 0 ||
            m_uUseDestination < 0 ||
            m_uDestinationColor < 0 ||
            m_uTintMode < 0 ||
            m_uTint < 0) {
            ENGINE_LOG_ERROR(
                "LayerCompositePass::recreate - required uniform missing layer=%d dst=%d matrix=%d targetSize=%d size=%d origin=%d textureSize=%d opacity=%d useDst=%d dstColor=%d tintMode=%d tint=%d",
                m_uLayerTexture,
                m_uDestinationTexture,
                m_uCompositionToLayer,
                m_uTargetSize,
                m_uLayerSize,
                m_uSourceOrigin,
                m_uSourceTextureSize,
                m_uOpacity,
                m_uUseDestination,
                m_uDestinationColor,
                m_uTintMode,
                m_uTint);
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
    m_uTargetSize = -1;
    m_uLayerSize = -1;
    m_uSourceOrigin = -1;
    m_uSourceTextureSize = -1;
    m_uOpacity = -1;
    m_uUseDestination = -1;
    m_uDestinationColor = -1;
    m_uTintMode = -1;
    m_uTint = -1;

    if (m_device_acquired) {
        GlRenderDevice::releaseSharedState();
        m_device_acquired = false;
    }
}

void LayerCompositePass::beginCompositionTarget(
    Framebuffer& target,
    const glm::vec4& background_rgba) {
    GlRenderDevice::bindFramebuffer(target, true);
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
    GlRenderDevice::setOverwriteState(false);
    GlRenderDevice::clearColorBuffer(
        background_rgba.r,
        background_rgba.g,
        background_rgba.b,
        background_rgba.a);
    render_debug_log_gl_errors("LayerCompositePass::beginCompositionTarget");
}

bool LayerCompositePass::compositeRasterLayerStraight(
    const LayerCompositeState& state,
    GLuint source_texture_id,
    const Framebuffer& destination,
    Framebuffer& target) {
    return composite(LayerCompositeRequest::overFramebuffer(
        state,
        source_texture_id,
        destination,
        target));
}

bool LayerCompositePass::compositeRasterLayerOverColor(
    const LayerCompositeState& state,
    GLuint source_texture_id,
    const glm::vec4& destination_color,
    Framebuffer& target) {
    return composite(LayerCompositeRequest::overColor(
        state,
        source_texture_id,
        destination_color,
        target));
}

bool LayerCompositePass::compositeTintedRasterLayerStraight(
    const LayerCompositeState& state,
    GLuint source_texture_id,
    const glm::vec4& tint,
    const Framebuffer& destination,
    Framebuffer& target) {
    return composite(LayerCompositeRequest::overFramebuffer(
        state,
        source_texture_id,
        destination,
        target,
        tint,
        LayerCompositeTintMode::Monochrome));
}

bool LayerCompositePass::compositeTintedRasterLayerOverColor(
    const LayerCompositeState& state,
    GLuint source_texture_id,
    const glm::vec4& tint,
    const glm::vec4& destination_color,
    Framebuffer& target) {
    return composite(LayerCompositeRequest::overColor(
        state,
        source_texture_id,
        destination_color,
        target,
        tint,
        LayerCompositeTintMode::Monochrome));
}

bool LayerCompositePass::compositeOnionRasterLayerStraight(
    const LayerCompositeState& state,
    GLuint source_texture_id,
    const glm::vec4& tint,
    int tint_mode,
    const Framebuffer& destination,
    Framebuffer& target) {
    return composite(LayerCompositeRequest::overFramebuffer(
        state,
        source_texture_id,
        destination,
        target,
        tint,
        static_cast<LayerCompositeTintMode>(tint_mode)));
}

bool LayerCompositePass::compositeOnionRasterLayerOverColor(
    const LayerCompositeState& state,
    GLuint source_texture_id,
    const glm::vec4& tint,
    int tint_mode,
    const glm::vec4& destination_color,
    Framebuffer& target) {
    return composite(LayerCompositeRequest::overColor(
        state,
        source_texture_id,
        destination_color,
        target,
        tint,
        static_cast<LayerCompositeTintMode>(tint_mode)));
}

bool LayerCompositePass::composite(const LayerCompositeRequest& request) {
    return compositeRasterLayerInternal(request);
}

bool LayerCompositePass::compositeRasterLayerInternal(
    const LayerCompositeRequest& request) {
    if (!request.state() || !request.target()) {
        return false;
    }

    const LayerCompositeState& state = *request.state();
    Framebuffer& target = *request.target();
    const bool use_destination =
        request.destinationMode() == LayerCompositeDestinationMode::Framebuffer;

    if (!m_shader.isValid() || !GlRenderDevice::sharedStateReady() ||
        !target.isValid()) {
        return false;
    }
    if (state.source_width == 0u ||
        state.source_height == 0u ||
        request.sourceTextureId() == 0u) {
        return false;
    }
    const Texture* destination_texture = nullptr;
    if (use_destination) {
        if (!request.destinationFramebuffer() ||
            !request.destinationFramebuffer()->isValid()) {
            return false;
        }
        destination_texture = request.destinationFramebuffer()->getColorTexture();
        if (!destination_texture || !destination_texture->isValid()) {
            return false;
        }
    }

    GlRenderDevice::bindFramebuffer(target, true);
    GlRenderDevice::setOverwriteState(false);

    m_shader.use();
    glUniform1i(m_uLayerTexture, 0);
    glUniform1i(m_uDestinationTexture, 1);
    glUniform1i(m_uUseDestination, use_destination ? 1 : 0);
    glUniform1i(m_uTintMode, static_cast<int>(request.tintMode()));
    glUniformMatrix3fv(
        m_uCompositionToLayer,
        1,
        GL_FALSE,
        glm::value_ptr(state.composition_to_layer));
    glUniform2f(
        m_uTargetSize,
        static_cast<float>(target.getWidth()),
        static_cast<float>(target.getHeight()));
    glUniform2f(
        m_uLayerSize,
        static_cast<float>(state.source_width),
        static_cast<float>(state.source_height));
    const std::uint32_t source_texture_width =
        state.source_texture_width == 0u ? state.source_width : state.source_texture_width;
    const std::uint32_t source_texture_height =
        state.source_texture_height == 0u ? state.source_height : state.source_texture_height;
    glUniform2f(m_uSourceOrigin, state.source_origin.x, state.source_origin.y);
    glUniform2f(
        m_uSourceTextureSize,
        static_cast<float>(source_texture_width),
        static_cast<float>(source_texture_height));
    glUniform1f(m_uOpacity, state.opacity);
    glUniform4f(
        m_uTint,
        request.tint().r,
        request.tint().g,
        request.tint().b,
        request.tint().a);
    glUniform4f(
        m_uDestinationColor,
        request.destinationColor().r,
        request.destinationColor().g,
        request.destinationColor().b,
        request.destinationColor().a);

    GlRenderDevice::bindTexture2D(
        GlRenderDevice::kSourceTextureUnit,
        request.sourceTextureId());
    GlRenderDevice::bindTexture2D(
        GlRenderDevice::kScratchTextureUnit,
        destination_texture ? destination_texture->getID() : request.sourceTextureId());

    const SourceScissorMode scissor_mode =
        use_destination ? SourceScissorMode::None : apply_source_scissor(state, target);
    if (scissor_mode == SourceScissorMode::SkipDraw) {
        return true;
    }
    GlRenderDevice::drawFullscreenTriangle();
    if (scissor_mode == SourceScissorMode::Applied) {
        GlRenderDevice::disableScissor();
    }
    render_debug_log_gl_errors("LayerCompositePass::compositeRasterLayerInternal draw");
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
    m_uTargetSize = glGetUniformLocation(m_shader.getProgram(), "uTargetSize");
    m_uLayerSize = glGetUniformLocation(m_shader.getProgram(), "uLayerSize");
    m_uSourceOrigin = glGetUniformLocation(m_shader.getProgram(), "uSourceOrigin");
    m_uSourceTextureSize = glGetUniformLocation(m_shader.getProgram(), "uSourceTextureSize");
    m_uOpacity = glGetUniformLocation(m_shader.getProgram(), "uOpacity");
    m_uUseDestination = glGetUniformLocation(m_shader.getProgram(), "uUseDestination");
    m_uDestinationColor = glGetUniformLocation(m_shader.getProgram(), "uDestinationColor");
    m_uTintMode = glGetUniformLocation(m_shader.getProgram(), "uTintMode");
    m_uTint = glGetUniformLocation(m_shader.getProgram(), "uTint");
    if (m_uLayerTexture < 0 ||
        m_uDestinationTexture < 0 ||
        m_uCompositionToLayer < 0 ||
        m_uTargetSize < 0 ||
        m_uLayerSize < 0 ||
        m_uSourceOrigin < 0 ||
        m_uSourceTextureSize < 0 ||
        m_uOpacity < 0 ||
        m_uUseDestination < 0 ||
        m_uDestinationColor < 0 ||
        m_uTintMode < 0 ||
        m_uTint < 0) {
        ENGINE_LOG_ERROR(
            "LayerCompositePass::loadShader - required uniform missing layer=%d dst=%d matrix=%d targetSize=%d size=%d origin=%d textureSize=%d opacity=%d useDst=%d dstColor=%d tintMode=%d tint=%d",
            m_uLayerTexture,
            m_uDestinationTexture,
            m_uCompositionToLayer,
            m_uTargetSize,
            m_uLayerSize,
            m_uSourceOrigin,
            m_uSourceTextureSize,
            m_uOpacity,
            m_uUseDestination,
            m_uDestinationColor,
            m_uTintMode,
            m_uTint);
        return false;
    }

    m_shader.use();
    glUniform1i(m_uLayerTexture, 0);
    glUniform1i(m_uDestinationTexture, 1);
    glUniform1i(m_uUseDestination, 0);
    glUniform1i(
        m_uTintMode,
        static_cast<int>(LayerCompositeTintMode::LinearColor));
    glUniform4f(m_uDestinationColor, 0.0f, 0.0f, 0.0f, 0.0f);
    glUniform4f(m_uTint, 1.0f, 1.0f, 1.0f, 1.0f);
    return true;
}

} // namespace AnimationAPP
