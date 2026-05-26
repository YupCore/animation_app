#include "rendering/layer_composite_pass.h"

#include "platform/log.h"
#include "rendering/gl/pass_state.h"
#include "rendering/render_debug.h"
#include "utils/utilities.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <string>
#include <gtc/type_ptr.hpp>

namespace AnimationAPP {

namespace {
constexpr int kTintModeLinearColor = -1;
constexpr int kTintModeMonochrome = 2;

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

    out_rect->x = min_x_px;
    out_rect->y = target.getHeight() - max_y_top_px;
    out_rect->width = max_x_px - min_x_px;
    out_rect->height = max_y_top_px - min_y_top_px;
    return SourceScissorMode::Applied;
}

SourceScissorMode apply_source_scissor(const LayerCompositeState& state, const Framebuffer& target) {
    ScissorRect rect;
    const SourceScissorMode mode = compute_source_scissor(state, target, &rect);
    if (mode != SourceScissorMode::Applied) {
        return mode;
    }
    glEnable(GL_SCISSOR_TEST);
    glScissor(rect.x, rect.y, rect.width, rect.height);
    return SourceScissorMode::Applied;
}
}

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
    glUniform1i(m_uTintMode, kTintModeLinearColor);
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
    glUniform4f(m_uDestinationColor, 0.0f, 0.0f, 0.0f, 0.0f);
    glUniform4f(m_uTint, 1.0f, 1.0f, 1.0f, 1.0f);

    gl_pass::bindTexture2D(gl_pass::kSourceTextureUnit, source_texture_id);
    gl_pass::bindTexture2D(gl_pass::kScratchTextureUnit, source_texture_id);

    const SourceScissorMode scissor_mode = apply_source_scissor(state, target);
    if (scissor_mode == SourceScissorMode::SkipDraw) {
        return true;
    }
    m_fullscreen_triangle.draw();
    if (scissor_mode == SourceScissorMode::Applied) {
        glDisable(GL_SCISSOR_TEST);
    }
    render_debug_log_gl_errors("LayerCompositePass::compositeRasterLayer draw");

    return true;
}

bool LayerCompositePass::compositeRasterLayerStraight(
    const LayerCompositeState& state,
    GLuint source_texture_id,
    const Framebuffer& destination,
    Framebuffer& target) {
    return compositeRasterLayerInternal(
        state,
        source_texture_id,
        glm::vec4(1.0f),
        kTintModeLinearColor,
        true,
        &destination,
        glm::vec4(0.0f),
        target);
}

bool LayerCompositePass::compositeRasterLayerOverColor(
    const LayerCompositeState& state,
    GLuint source_texture_id,
    const glm::vec4& destination_color,
    Framebuffer& target) {
    return compositeRasterLayerInternal(
        state,
        source_texture_id,
        glm::vec4(1.0f),
        kTintModeLinearColor,
        false,
        nullptr,
        destination_color,
        target);
}

bool LayerCompositePass::compositeTintedRasterLayerStraight(
    const LayerCompositeState& state,
    GLuint source_texture_id,
    const glm::vec4& tint,
    const Framebuffer& destination,
    Framebuffer& target) {
    return compositeRasterLayerInternal(
        state,
        source_texture_id,
        tint,
        kTintModeMonochrome,
        true,
        &destination,
        glm::vec4(0.0f),
        target);
}

bool LayerCompositePass::compositeTintedRasterLayerOverColor(
    const LayerCompositeState& state,
    GLuint source_texture_id,
    const glm::vec4& tint,
    const glm::vec4& destination_color,
    Framebuffer& target) {
    return compositeRasterLayerInternal(
        state,
        source_texture_id,
        tint,
        kTintModeMonochrome,
        false,
        nullptr,
        destination_color,
        target);
}

bool LayerCompositePass::compositeOnionRasterLayerStraight(
    const LayerCompositeState& state,
    GLuint source_texture_id,
    const glm::vec4& tint,
    int tint_mode,
    const Framebuffer& destination,
    Framebuffer& target) {
    return compositeRasterLayerInternal(
        state,
        source_texture_id,
        tint,
        tint_mode,
        true,
        &destination,
        glm::vec4(0.0f),
        target);
}

bool LayerCompositePass::compositeOnionRasterLayerOverColor(
    const LayerCompositeState& state,
    GLuint source_texture_id,
    const glm::vec4& tint,
    int tint_mode,
    const glm::vec4& destination_color,
    Framebuffer& target) {
    return compositeRasterLayerInternal(
        state,
        source_texture_id,
        tint,
        tint_mode,
        false,
        nullptr,
        destination_color,
        target);
}

bool LayerCompositePass::compositeRasterLayerInternal(
    const LayerCompositeState& state,
    GLuint source_texture_id,
    const glm::vec4& tint,
    int tint_mode,
    bool use_destination,
    const Framebuffer* destination,
    const glm::vec4& destination_color,
    Framebuffer& target) {
    if (!m_shader.isValid() || !m_fullscreen_triangle.isValid() ||
        !target.isValid()) {
        return false;
    }
    if (state.source_width == 0u || state.source_height == 0u || source_texture_id == 0) {
        return false;
    }
    const Texture2D* destination_texture = nullptr;
    if (use_destination) {
        if (!destination || !destination->isValid()) {
            return false;
        }
        destination_texture = destination->getColorTexture();
        if (!destination_texture || !destination_texture->isValid()) {
            return false;
        }
    }

    target.bind(true);
    gl_pass::setOverwriteState(false);

    m_shader.use();
    glUniform1i(m_uLayerTexture, 0);
    glUniform1i(m_uDestinationTexture, 1);
    glUniform1i(m_uUseDestination, use_destination ? 1 : 0);
    glUniform1i(m_uTintMode, tint_mode);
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
    glUniform4f(m_uTint, tint.r, tint.g, tint.b, tint.a);
    glUniform4f(
        m_uDestinationColor,
        destination_color.r,
        destination_color.g,
        destination_color.b,
        destination_color.a);

    gl_pass::bindTexture2D(gl_pass::kSourceTextureUnit, source_texture_id);
    gl_pass::bindTexture2D(
        gl_pass::kScratchTextureUnit,
        destination_texture ? destination_texture->getID() : source_texture_id);

    const SourceScissorMode scissor_mode =
        use_destination ? SourceScissorMode::None : apply_source_scissor(state, target);
    if (scissor_mode == SourceScissorMode::SkipDraw) {
        return true;
    }
    m_fullscreen_triangle.draw();
    if (scissor_mode == SourceScissorMode::Applied) {
        glDisable(GL_SCISSOR_TEST);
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
    glUniform1i(m_uTintMode, kTintModeLinearColor);
    glUniform4f(m_uDestinationColor, 0.0f, 0.0f, 0.0f, 0.0f);
    glUniform4f(m_uTint, 1.0f, 1.0f, 1.0f, 1.0f);
    return true;
}

} // namespace AnimationAPP
