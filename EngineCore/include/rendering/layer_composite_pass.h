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

    // Contract: draws source texture unit 0 into target using fixed-function
    // alpha-over. Kept for legacy direct-pass tests and opaque composition paths.
    // Returns false for invalid resources or missing source state.
    bool compositeRasterLayer(
        const LayerCompositeState& state,
        GLuint source_texture_id,
        Framebuffer& target);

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
    bool compositeRasterLayerInternal(
        const LayerCompositeState& state,
        GLuint source_texture_id,
        const glm::vec4& tint,
        int tint_mode,
        bool use_destination,
        const Framebuffer* destination,
        const glm::vec4& destination_color,
        Framebuffer& target);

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
