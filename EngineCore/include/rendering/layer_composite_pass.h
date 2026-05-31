#pragma once

#include "rendering/gl/framebuffer.h"
#include "rendering/gl/fullscreen_triangle.h"
#include "rendering/gl/shader.h"
#include "rendering/raster_tile.h"

#include <cstdint>

#include <glm.hpp>

namespace AnimationAPP {

struct LayerCompositeState {
    glm::mat3 composition_to_layer = glm::mat3(1.0f);
    float opacity = 1.0f;
    std::uint32_t source_width = 0u;
    std::uint32_t source_height = 0u;
    glm::vec2 source_origin = glm::vec2(0.0f);
    std::uint32_t source_texture_width = 0u;
    std::uint32_t source_texture_height = 0u;
    RasterIntRect source_clip_rect;
    std::uint32_t layer_id = 0u;
};

enum class LayerCompositeTintMode : int {
    LinearColor = -1,
    Color = 0,
    HalfColor = 1,
    Monochrome = 2,
};

enum class LayerCompositeDestinationMode : std::uint8_t {
    Framebuffer = 0,
    SolidColor = 1,
};

class LayerCompositeRequest {
public:
    static LayerCompositeRequest overFramebuffer(
        const LayerCompositeState& state,
        GLuint source_texture_id,
        const Framebuffer& destination,
        Framebuffer& target,
        const glm::vec4& tint = glm::vec4(1.0f),
        LayerCompositeTintMode tint_mode = LayerCompositeTintMode::LinearColor);

    static LayerCompositeRequest overColor(
        const LayerCompositeState& state,
        GLuint source_texture_id,
        const glm::vec4& destination_color,
        Framebuffer& target,
        const glm::vec4& tint = glm::vec4(1.0f),
        LayerCompositeTintMode tint_mode = LayerCompositeTintMode::LinearColor);

    const LayerCompositeState* state() const { return m_state; }
    GLuint sourceTextureId() const { return m_source_texture_id; }
    LayerCompositeDestinationMode destinationMode() const { return m_destination_mode; }
    const Framebuffer* destinationFramebuffer() const { return m_destination_framebuffer; }
    const glm::vec4& destinationColor() const { return m_destination_color; }
    const glm::vec4& tint() const { return m_tint; }
    LayerCompositeTintMode tintMode() const { return m_tint_mode; }
    Framebuffer* target() const { return m_target; }

private:
    LayerCompositeRequest(
        const LayerCompositeState& state,
        GLuint source_texture_id,
        LayerCompositeDestinationMode destination_mode,
        const Framebuffer* destination_framebuffer,
        const glm::vec4& destination_color,
        const glm::vec4& tint,
        LayerCompositeTintMode tint_mode,
        Framebuffer& target);

    const LayerCompositeState* m_state = nullptr;
    GLuint m_source_texture_id = 0u;
    LayerCompositeDestinationMode m_destination_mode =
        LayerCompositeDestinationMode::SolidColor;
    const Framebuffer* m_destination_framebuffer = nullptr;
    glm::vec4 m_destination_color = glm::vec4(0.0f);
    glm::vec4 m_tint = glm::vec4(1.0f);
    LayerCompositeTintMode m_tint_mode = LayerCompositeTintMode::LinearColor;
    Framebuffer* m_target = nullptr;
};

class LayerCompositePass {
public:
    bool initialize();
    bool recreate();
    void shutdown();

    // Contract: binds target for draw, sets viewport, clears to background,
    // disables blend/scissor/depth/cull and framebuffer sRGB.
    void beginCompositionTarget(
        Framebuffer& target,
        const glm::vec4& background_rgba);

    bool composite(const LayerCompositeRequest& request);

    // Contract: reads destination, computes straight-alpha over in shader, and
    // overwrites target. destination and target must be different framebuffers.
    bool compositeRasterLayerStraight(
        const LayerCompositeState& state,
        GLuint source_texture_id,
        const Framebuffer& destination,
        Framebuffer& target);
    bool compositeRasterLayerOverColor(
        const LayerCompositeState& state,
        GLuint source_texture_id,
        const glm::vec4& destination_color,
        Framebuffer& target);
    bool compositeTintedRasterLayerStraight(
        const LayerCompositeState& state,
        GLuint source_texture_id,
        const glm::vec4& tint,
        const Framebuffer& destination,
        Framebuffer& target);
    bool compositeTintedRasterLayerOverColor(
        const LayerCompositeState& state,
        GLuint source_texture_id,
        const glm::vec4& tint,
        const glm::vec4& destination_color,
        Framebuffer& target);
    bool compositeOnionRasterLayerStraight(
        const LayerCompositeState& state,
        GLuint source_texture_id,
        const glm::vec4& tint,
        int tint_mode,
        const Framebuffer& destination,
        Framebuffer& target);
    bool compositeOnionRasterLayerOverColor(
        const LayerCompositeState& state,
        GLuint source_texture_id,
        const glm::vec4& tint,
        int tint_mode,
        const glm::vec4& destination_color,
        Framebuffer& target);

private:
    bool loadShader();
    bool compositeRasterLayerInternal(const LayerCompositeRequest& request);

    Shader m_shader;
    GLint m_uLayerTexture = -1;
    GLint m_uDestinationTexture = -1;
    GLint m_uCompositionToLayer = -1;
    GLint m_uTargetSize = -1;
    GLint m_uLayerSize = -1;
    GLint m_uSourceOrigin = -1;
    GLint m_uSourceTextureSize = -1;
    GLint m_uOpacity = -1;
    GLint m_uUseDestination = -1;
    GLint m_uDestinationColor = -1;
    GLint m_uTintMode = -1;
    GLint m_uTint = -1;
    FullscreenTriangle m_fullscreen_triangle;
};

} // namespace AnimationAPP
