#include "rendering/composition/layer_composite_pass.h"

#include "common/log.h"
#include "gpu/gl_helpers.h"
#include "rendering/color_space.h"
#include "rendering/render_debug.h"
#include "common/utilities.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <string>
#include <gtc/type_ptr.hpp>

namespace AnimationAPP {

LayerCompositeRequest::LayerCompositeRequest(
    const LayerRenderTransform& state,
    BlendMode blend_mode,
    GLuint source_texture_id,
    LayerCompositeDestinationMode destination_mode,
    const Framebuffer* destination_framebuffer,
    const glm::vec4& destination_color,
    const glm::vec4& tint,
    LayerCompositeTintMode tint_mode,
    const glm::mat3& target_to_composition,
    Framebuffer& target)
    : m_state(&state),
      m_blend_mode(blend_mode),
      m_source_texture_id(source_texture_id),
      m_destination_mode(destination_mode),
      m_destination_framebuffer(destination_framebuffer),
      m_destination_color(destination_color),
      m_tint(tint),
      m_tint_mode(tint_mode),
      m_target_to_composition(target_to_composition),
      m_target(&target) {}

LayerCompositeRequest LayerCompositeRequest::overFramebuffer(
    const LayerRenderTransform& state,
    BlendMode blend_mode,
    GLuint source_texture_id,
    const Framebuffer& destination,
    Framebuffer& target,
    const glm::vec4& tint,
    LayerCompositeTintMode tint_mode,
    const glm::mat3& target_to_composition) {
    return LayerCompositeRequest(
        state,
        blend_mode,
        source_texture_id,
        LayerCompositeDestinationMode::Framebuffer,
        &destination,
        glm::vec4(0.0f),
        tint,
        tint_mode,
        target_to_composition,
        target);
}

LayerCompositeRequest LayerCompositeRequest::overColor(
    const LayerRenderTransform& state,
    BlendMode blend_mode,
    GLuint source_texture_id,
    const glm::vec4& destination_color,
    Framebuffer& target,
    const glm::vec4& tint,
    LayerCompositeTintMode tint_mode,
    const glm::mat3& target_to_composition) {
    return LayerCompositeRequest(
        state,
        blend_mode,
        source_texture_id,
        LayerCompositeDestinationMode::SolidColor,
        nullptr,
        destination_color,
        tint,
        tint_mode,
        target_to_composition,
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
    const LayerRenderTransform& state,
    const Framebuffer& target,
    const glm::mat3& target_to_composition,
    ScissorRect* out_rect) {
    if (!out_rect || target.getWidth() <= 0 || target.getHeight() <= 0) {
        return SourceScissorMode::SkipDraw;
    }
    constexpr float kTransformEpsilon = 1.0e-5f;
    const glm::mat3 identity(1.0f);
    for (int column = 0; column < 3; ++column) {
        for (int row = 0; row < 3; ++row) {
            if (std::abs(target_to_composition[column][row] -
                         identity[column][row]) > kTransformEpsilon) {
                return SourceScissorMode::None;
            }
        }
    }

    const RasterIntRect sample_rect =
        resolved_geometry_sample_rect(state.source_geometry);
    const std::uint32_t source_width =
        resolved_geometry_full_width(state.source_geometry);
    const std::uint32_t source_height =
        resolved_geometry_full_height(state.source_geometry);
    const std::uint32_t source_texture_width =
        resolved_geometry_texture_width(state.source_geometry);
    const std::uint32_t source_texture_height =
        resolved_geometry_texture_height(state.source_geometry);
    if (source_texture_width == 0u || source_texture_height == 0u) {
        return SourceScissorMode::SkipDraw;
    }
    const bool has_source_clip =
        !raster_rect_empty(state.source_geometry.clip_local_rect);
    if (!has_source_clip &&
        sample_rect.x == 0 &&
        sample_rect.y == 0 &&
        source_texture_width == source_width &&
        source_texture_height == source_height) {
        return SourceScissorMode::None;
    }

    RasterIntRect source_rect{
        sample_rect.x,
        sample_rect.y,
        static_cast<int>(source_texture_width),
        static_cast<int>(source_texture_height),
    };
    if (has_source_clip) {
        source_rect = raster_rect_intersection(
            source_rect,
            state.source_geometry.clip_local_rect);
        if (raster_rect_empty(source_rect)) {
            return SourceScissorMode::SkipDraw;
        }
    }

    const glm::mat3 layer_to_composition = state.local_to_composition;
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

    out_rect->x = min_x_px;
    out_rect->y = min_y_top_px;
    out_rect->width = max_x_px - min_x_px;
    out_rect->height = max_y_top_px - min_y_top_px;
    return SourceScissorMode::Applied;
}

} // namespace

bool LayerCompositePass::initialize() {
    if (!m_triangle.initialize()) {
        ENGINE_LOG_ERROR(
            "LayerCompositePass::initialize - failed to allocate fullscreen triangle");
        return false;
    }
    return loadShader();
}

bool LayerCompositePass::recreate() {
    if (!m_triangle.recreate()) {
        ENGINE_LOG_ERROR(
            "LayerCompositePass::recreate - failed to allocate fullscreen triangle");
        return false;
    }
    if (m_shader.isValid()) {
        if (!m_shader.recreate()) {
            return false;
        }
        return refreshUniformLocations("LayerCompositePass::recreate");
    }
    return loadShader();
}

void LayerCompositePass::shutdown() {
    m_shader.destroy();
    m_uLayerTexture = -1;
    m_uDestinationTexture = -1;
    m_uCompositionToLayer = -1;
    m_uTargetToComposition = -1;
    m_uTargetSize = -1;
    m_uLayerSize = -1;
    m_uSourceOrigin = -1;
    m_uSourceTextureSize = -1;
    m_uOpacity = -1;
    m_uUseDestination = -1;
    m_uDestinationColor = -1;
    m_uBlendMode = -1;
    m_uTintMode = -1;
    m_uTint = -1;
    m_triangle.shutdown();
}

void LayerCompositePass::beginCompositionTarget(
    Framebuffer& target,
    const glm::vec4& background_rgba) {
    GlHelpers::bindFramebuffer(target, true);
    if (render_debug_enabled()) {
        const GLenum status = GlHelpers::checkBoundFramebuffer();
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
    const ScopedBlendState blend_state(GlHelpers::BlendMode::Overwrite);
    const glm::vec4 premul_background =
        color_space::straight_to_premul_rgba(background_rgba);
    GlHelpers::clearColorBuffer(
        premul_background.r,
        premul_background.g,
        premul_background.b,
        premul_background.a);
    render_debug_log_gl_errors("LayerCompositePass::beginCompositionTarget");
}

bool LayerCompositePass::compositeRasterLayer(
    const LayerRenderTransform& state,
    GLuint source_texture_id,
    const Framebuffer& destination,
    Framebuffer& target) {
    return composite(LayerCompositeRequest::overFramebuffer(
        state,
        BlendMode::Normal,
        source_texture_id,
        destination,
        target));
}

bool LayerCompositePass::compositeRasterLayerOverColor(
    const LayerRenderTransform& state,
    GLuint source_texture_id,
    const glm::vec4& destination_color,
    Framebuffer& target) {
    return composite(LayerCompositeRequest::overColor(
        state,
        BlendMode::Normal,
        source_texture_id,
        destination_color,
        target));
}

bool LayerCompositePass::compositeTintedRasterLayer(
    const LayerRenderTransform& state,
    GLuint source_texture_id,
    const glm::vec4& tint,
    const Framebuffer& destination,
    Framebuffer& target) {
    return composite(LayerCompositeRequest::overFramebuffer(
        state,
        BlendMode::Normal,
        source_texture_id,
        destination,
        target,
        tint,
        LayerCompositeTintMode::Monochrome));
}

bool LayerCompositePass::compositeTintedRasterLayerOverColor(
    const LayerRenderTransform& state,
    GLuint source_texture_id,
    const glm::vec4& tint,
    const glm::vec4& destination_color,
    Framebuffer& target) {
    return composite(LayerCompositeRequest::overColor(
        state,
        BlendMode::Normal,
        source_texture_id,
        destination_color,
        target,
        tint,
        LayerCompositeTintMode::Monochrome));
}

bool LayerCompositePass::compositeOnionRasterLayer(
    const LayerRenderTransform& state,
    GLuint source_texture_id,
    const glm::vec4& tint,
    int tint_mode,
    const Framebuffer& destination,
    Framebuffer& target) {
    return composite(LayerCompositeRequest::overFramebuffer(
        state,
        BlendMode::Normal,
        source_texture_id,
        destination,
        target,
        tint,
        static_cast<LayerCompositeTintMode>(tint_mode)));
}

bool LayerCompositePass::compositeOnionRasterLayerOverColor(
    const LayerRenderTransform& state,
    GLuint source_texture_id,
    const glm::vec4& tint,
    int tint_mode,
    const glm::vec4& destination_color,
    Framebuffer& target) {
    return composite(LayerCompositeRequest::overColor(
        state,
        BlendMode::Normal,
        source_texture_id,
        destination_color,
        target,
        tint,
        static_cast<LayerCompositeTintMode>(tint_mode)));
}

bool LayerCompositePass::composite(const LayerCompositeRequest& request) {
    return compositeLayerInternal(request);
}

bool LayerCompositePass::compositeLayerInternal(
    const LayerCompositeRequest& request) {
    if (!request.state() || !request.target()) {
        return false;
    }

    const LayerRenderTransform& state = *request.state();
    Framebuffer& target = *request.target();
    const bool use_destination =
        request.destinationMode() == LayerCompositeDestinationMode::Framebuffer;

    if (!m_shader.isValid() || !m_triangle.isValid() ||
        !target.isValid()) {
        return false;
    }
    const std::uint32_t source_width =
        resolved_geometry_full_width(state.source_geometry);
    const std::uint32_t source_height =
        resolved_geometry_full_height(state.source_geometry);
    if (source_width == 0u ||
        source_height == 0u ||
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
    const ScopedBlendState blend_state(GlHelpers::BlendMode::Overwrite);

    m_shader.use();
    m_shader.setInt(m_uLayerTexture, 0);
    m_shader.setInt(m_uDestinationTexture, 1);
    m_shader.setInt(m_uUseDestination, use_destination ? 1 : 0);
    m_shader.setInt(m_uBlendMode, static_cast<int>(request.blendMode()));
    m_shader.setInt(m_uTintMode, static_cast<int>(request.tintMode()));
    m_shader.setMat3(
        m_uCompositionToLayer,
        glm::value_ptr(state.composition_to_local));
    m_shader.setMat3(
        m_uTargetToComposition,
        glm::value_ptr(request.targetToComposition()));
    m_shader.setVec2(
        m_uTargetSize,
        static_cast<float>(target.getWidth()),
        static_cast<float>(target.getHeight()));
    m_shader.setVec2(
        m_uLayerSize,
        static_cast<float>(source_width),
        static_cast<float>(source_height));
    const RasterIntRect sample_rect =
        resolved_geometry_sample_rect(state.source_geometry);
    const std::uint32_t source_texture_width =
        resolved_geometry_texture_width(state.source_geometry);
    const std::uint32_t source_texture_height =
        resolved_geometry_texture_height(state.source_geometry);
    m_shader.setVec2(
        m_uSourceOrigin,
        static_cast<float>(sample_rect.x),
        static_cast<float>(sample_rect.y));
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

    ScissorRect scissor_rect{};
    const SourceScissorMode scissor_mode =
        use_destination
            ? SourceScissorMode::None
            : compute_source_scissor(
                  state,
                  target,
                  request.targetToComposition(),
                  &scissor_rect);
    if (scissor_mode == SourceScissorMode::SkipDraw) {
        return true;
    }
    if (scissor_mode == SourceScissorMode::Applied) {
        const ScopedScissor scissor(
            target.getHeight(),
            scissor_rect.x,
            scissor_rect.y,
            scissor_rect.width,
            scissor_rect.height);
        m_triangle.draw();
    } else {
        m_triangle.draw();
    }
    render_debug_log_gl_errors("LayerCompositePass::compositeLayerInternal draw");
    return true;
}

bool LayerCompositePass::reloadShaders() {
    ENGINE_LOG("LayerCompositePass::reloadShaders - reloading shader from disk");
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
    m_uBlendMode = -1;
    m_uTintMode = -1;
    return loadShader();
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

    if (!refreshUniformLocations("LayerCompositePass::loadShader")) {
        return false;
    }

    m_shader.use();
    m_shader.setInt(m_uLayerTexture, 0);
    m_shader.setInt(m_uDestinationTexture, 1);
    m_shader.setInt(m_uUseDestination, 0);
    m_shader.setInt(m_uBlendMode, static_cast<int>(BlendMode::Normal));
    m_shader.setInt(
        m_uTintMode,
        static_cast<int>(LayerCompositeTintMode::LinearColor));
    m_shader.setVec4(m_uDestinationColor, 0.0f, 0.0f, 0.0f, 0.0f);
    m_shader.setVec4(m_uTint, 1.0f, 1.0f, 1.0f, 1.0f);
    return true;
}

bool LayerCompositePass::refreshUniformLocations(const char* context) {
    m_uLayerTexture = m_shader.requireUniform("uLayerTexture", context);
    m_uDestinationTexture = m_shader.requireUniform("uDestinationTexture", context);
    m_uCompositionToLayer = m_shader.requireUniform("uCompositionToLayer", context);
    m_uTargetToComposition = m_shader.requireUniform("uTargetToComposition", context);
    m_uTargetSize = m_shader.requireUniform("uTargetSize", context);
    m_uLayerSize = m_shader.requireUniform("uLayerSize", context);
    m_uSourceOrigin = m_shader.requireUniform("uSourceOrigin", context);
    m_uSourceTextureSize = m_shader.requireUniform("uSourceTextureSize", context);
    m_uOpacity = m_shader.requireUniform("uOpacity", context);
    m_uUseDestination = m_shader.requireUniform("uUseDestination", context);
    m_uDestinationColor = m_shader.requireUniform("uDestinationColor", context);
    m_uBlendMode = m_shader.requireUniform("uBlendMode", context);
    m_uTintMode = m_shader.requireUniform("uTintMode", context);
    m_uTint = m_shader.requireUniform("uTint", context);
    if (m_uLayerTexture < 0 ||
        m_uDestinationTexture < 0 ||
        m_uCompositionToLayer < 0 ||
        m_uTargetToComposition < 0 ||
        m_uTargetSize < 0 ||
        m_uLayerSize < 0 ||
        m_uSourceOrigin < 0 ||
        m_uSourceTextureSize < 0 ||
        m_uOpacity < 0 ||
        m_uUseDestination < 0 ||
        m_uDestinationColor < 0 ||
        m_uBlendMode < 0 ||
        m_uTintMode < 0 ||
        m_uTint < 0) {
        ENGINE_LOG_ERROR(
            "%s - required uniform missing layer=%d dst=%d matrix=%d targetMatrix=%d targetSize=%d size=%d origin=%d textureSize=%d opacity=%d useDst=%d dstColor=%d blendMode=%d tintMode=%d tint=%d",
            context,
            m_uLayerTexture,
            m_uDestinationTexture,
            m_uCompositionToLayer,
            m_uTargetToComposition,
            m_uTargetSize,
            m_uLayerSize,
            m_uSourceOrigin,
            m_uSourceTextureSize,
            m_uOpacity,
            m_uUseDestination,
            m_uDestinationColor,
            m_uBlendMode,
            m_uTintMode,
            m_uTint);
        return false;
    }
    return true;
}

} // namespace AnimationAPP
