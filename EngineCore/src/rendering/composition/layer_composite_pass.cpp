#include "rendering/composition/layer_composite_pass.h"

#include "platform/log.h"
#include "rendering/gl/gl_helpers.h"
#include "rendering/gl/shared_pass_lifecycle.h"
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

    const GlHelpers::GlRect gl_rect = GlHelpers::topLeftRectToGlRect(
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
    GlHelpers::setScissorRect(rect.x, rect.y, rect.width, rect.height);
    return SourceScissorMode::Applied;
}
}

bool LayerCompositePass::initialize() {
    return initialize_shared_gl_pass(
        m_device_acquired,
        "LayerCompositePass::initialize - failed to allocate shared VAO",
        [this]() { return loadShader(); });
}

bool LayerCompositePass::recreate() {
    return recreate_shared_gl_pass(
        m_device_acquired,
        m_shader.isValid(),
        "LayerCompositePass::recreate - failed to allocate shared VAO",
        "LayerCompositePass::recreate - failed to recreate shared VAO",
        [this]() {
            if (!m_shader.recreate()) {
                return false;
            }
            m_uLayerTexture = m_shader.requireUniform("uLayerTexture", "LayerCompositePass::recreate");
            m_uDestinationTexture = m_shader.requireUniform("uDestinationTexture", "LayerCompositePass::recreate");
            m_uCompositionToLayer = m_shader.requireUniform("uCompositionToLayer", "LayerCompositePass::recreate");
            m_uTargetSize = m_shader.requireUniform("uTargetSize", "LayerCompositePass::recreate");
            m_uLayerSize = m_shader.requireUniform("uLayerSize", "LayerCompositePass::recreate");
            m_uSourceOrigin = m_shader.requireUniform("uSourceOrigin", "LayerCompositePass::recreate");
            m_uSourceTextureSize = m_shader.requireUniform("uSourceTextureSize", "LayerCompositePass::recreate");
            m_uOpacity = m_shader.requireUniform("uOpacity", "LayerCompositePass::recreate");
            m_uUseDestination = m_shader.requireUniform("uUseDestination", "LayerCompositePass::recreate");
            m_uDestinationColor = m_shader.requireUniform("uDestinationColor", "LayerCompositePass::recreate");
            m_uTintMode = m_shader.requireUniform("uTintMode", "LayerCompositePass::recreate");
            m_uTint = m_shader.requireUniform("uTint", "LayerCompositePass::recreate");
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
        },
        [this]() { return loadShader(); });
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
        GlHelpers::releaseSharedState();
        m_device_acquired = false;
    }
}

void LayerCompositePass::beginCompositionTarget(
    Framebuffer& target,
    const glm::vec4& background_rgba) {
    GlHelpers::bindFramebuffer(target, true);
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
    GlHelpers::setOverwriteState(false);
    GlHelpers::clearColorBuffer(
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

    if (!m_shader.isValid() || !GlHelpers::sharedStateReady() ||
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

    GlHelpers::bindFramebuffer(target, true);
    GlHelpers::setOverwriteState(false);

    m_shader.use();
    m_shader.setInt(m_uLayerTexture, 0);
    m_shader.setInt(m_uDestinationTexture, 1);
    m_shader.setInt(m_uUseDestination, use_destination ? 1 : 0);
    m_shader.setInt(m_uTintMode, static_cast<int>(request.tintMode()));
    m_shader.setMat3(m_uCompositionToLayer, glm::value_ptr(state.composition_to_layer));
    m_shader.setVec2(
        m_uTargetSize,
        static_cast<float>(target.getWidth()),
        static_cast<float>(target.getHeight()));
    m_shader.setVec2(
        m_uLayerSize,
        static_cast<float>(state.source_width),
        static_cast<float>(state.source_height));
    const std::uint32_t source_texture_width =
        state.source_texture_width == 0u ? state.source_width : state.source_texture_width;
    const std::uint32_t source_texture_height =
        state.source_texture_height == 0u ? state.source_height : state.source_texture_height;
    m_shader.setVec2(m_uSourceOrigin, state.source_origin.x, state.source_origin.y);
    m_shader.setVec2(
        m_uSourceTextureSize,
        static_cast<float>(source_texture_width),
        static_cast<float>(source_texture_height));
    m_shader.setFloat(m_uOpacity, state.opacity);
    m_shader.setVec4(
        m_uTint,
        request.tint().r,
        request.tint().g,
        request.tint().b,
        request.tint().a);
    m_shader.setVec4(
        m_uDestinationColor,
        request.destinationColor().r,
        request.destinationColor().g,
        request.destinationColor().b,
        request.destinationColor().a);

    GlHelpers::bindTexture2D(
        GlHelpers::kSourceTextureUnit,
        request.sourceTextureId());
    GlHelpers::bindTexture2D(
        GlHelpers::kScratchTextureUnit,
        destination_texture ? destination_texture->getID() : request.sourceTextureId());

    const SourceScissorMode scissor_mode =
        use_destination ? SourceScissorMode::None : apply_source_scissor(state, target);
    if (scissor_mode == SourceScissorMode::SkipDraw) {
        return true;
    }
    GlHelpers::drawFullscreenTriangle();
    if (scissor_mode == SourceScissorMode::Applied) {
        GlHelpers::disableScissor();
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

    m_uLayerTexture = m_shader.requireUniform("uLayerTexture", "LayerCompositePass::loadShader");
    m_uDestinationTexture = m_shader.requireUniform("uDestinationTexture", "LayerCompositePass::loadShader");
    m_uCompositionToLayer = m_shader.requireUniform("uCompositionToLayer", "LayerCompositePass::loadShader");
    m_uTargetSize = m_shader.requireUniform("uTargetSize", "LayerCompositePass::loadShader");
    m_uLayerSize = m_shader.requireUniform("uLayerSize", "LayerCompositePass::loadShader");
    m_uSourceOrigin = m_shader.requireUniform("uSourceOrigin", "LayerCompositePass::loadShader");
    m_uSourceTextureSize = m_shader.requireUniform("uSourceTextureSize", "LayerCompositePass::loadShader");
    m_uOpacity = m_shader.requireUniform("uOpacity", "LayerCompositePass::loadShader");
    m_uUseDestination = m_shader.requireUniform("uUseDestination", "LayerCompositePass::loadShader");
    m_uDestinationColor = m_shader.requireUniform("uDestinationColor", "LayerCompositePass::loadShader");
    m_uTintMode = m_shader.requireUniform("uTintMode", "LayerCompositePass::loadShader");
    m_uTint = m_shader.requireUniform("uTint", "LayerCompositePass::loadShader");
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
    m_shader.setInt(m_uLayerTexture, 0);
    m_shader.setInt(m_uDestinationTexture, 1);
    m_shader.setInt(m_uUseDestination, 0);
    m_shader.setInt(
        m_uTintMode,
        static_cast<int>(LayerCompositeTintMode::LinearColor));
    m_shader.setVec4(m_uDestinationColor, 0.0f, 0.0f, 0.0f, 0.0f);
    m_shader.setVec4(m_uTint, 1.0f, 1.0f, 1.0f, 1.0f);
    return true;
}

} // namespace AnimationAPP
