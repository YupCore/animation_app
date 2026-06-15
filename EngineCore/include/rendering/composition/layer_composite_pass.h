#pragma once

#include "common/blend_mode.h"
#include "gpu/framebuffer.h"
#include "gpu/fullscreen_triangle.h"
#include "gpu/shader.h"
#include "rendering/layer_composite_types.h"
#include "rendering/visual_transform.h"

#include <cstdint>

namespace AnimationAPP {

enum class LayerCompositeDestinationMode : std::uint8_t {
    Framebuffer = 0,
    SolidColor = 1,
};

class LayerCompositeRequest {
public:
    static LayerCompositeRequest overFramebuffer(
        const LayerRenderTransform& state,
        BlendMode blend_mode,
        GLuint source_texture_id,
        const Framebuffer& destination,
        Framebuffer& target,
        const glm::vec4& tint = glm::vec4(1.0f),
        LayerCompositeTintMode tint_mode = LayerCompositeTintMode::LinearColor,
        const glm::mat3& target_to_composition = glm::mat3(1.0f));

    static LayerCompositeRequest overColor(
        const LayerRenderTransform& state,
        BlendMode blend_mode,
        GLuint source_texture_id,
        const glm::vec4& destination_color,
        Framebuffer& target,
        const glm::vec4& tint = glm::vec4(1.0f),
        LayerCompositeTintMode tint_mode = LayerCompositeTintMode::LinearColor,
        const glm::mat3& target_to_composition = glm::mat3(1.0f));

    const LayerRenderTransform* state() const { return m_state; }
    BlendMode blendMode() const { return m_blend_mode; }
    GLuint sourceTextureId() const { return m_source_texture_id; }
    LayerCompositeDestinationMode destinationMode() const { return m_destination_mode; }
    const Framebuffer* destinationFramebuffer() const { return m_destination_framebuffer; }
    const glm::vec4& destinationColor() const { return m_destination_color; }
    const glm::vec4& tint() const { return m_tint; }
    LayerCompositeTintMode tintMode() const { return m_tint_mode; }
    const glm::mat3& targetToComposition() const { return m_target_to_composition; }
    Framebuffer* target() const { return m_target; }

private:
    LayerCompositeRequest(
        const LayerRenderTransform& state,
        BlendMode blend_mode,
        GLuint source_texture_id,
        LayerCompositeDestinationMode destination_mode,
        const Framebuffer* destination_framebuffer,
        const glm::vec4& destination_color,
        const glm::vec4& tint,
        LayerCompositeTintMode tint_mode,
        const glm::mat3& target_to_composition,
        Framebuffer& target);

    const LayerRenderTransform* m_state = nullptr;
    BlendMode m_blend_mode = BlendMode::Normal;
    GLuint m_source_texture_id = 0u;
    LayerCompositeDestinationMode m_destination_mode =
        LayerCompositeDestinationMode::SolidColor;
    const Framebuffer* m_destination_framebuffer = nullptr;
    glm::vec4 m_destination_color = glm::vec4(0.0f);
    glm::vec4 m_tint = glm::vec4(1.0f);
    LayerCompositeTintMode m_tint_mode = LayerCompositeTintMode::LinearColor;
    glm::mat3 m_target_to_composition = glm::mat3(1.0f);
    Framebuffer* m_target = nullptr;
};

class LayerCompositePass {
public:
    bool initialize();
    bool recreate();
    bool reloadShaders();
    void shutdown();

    bool isInitialized() const { return m_triangle.isValid() && m_shader.isValid(); }
    GLuint debugTriangleVaoForTest() const { return m_triangle.id(); }

    // Contract: binds target for draw, sets viewport, clears to premultiplied
    // background, disables blend/scissor/depth/cull and framebuffer sRGB.
    void beginCompositionTarget(
        Framebuffer& target,
        const glm::vec4& background_rgba);

    bool composite(const LayerCompositeRequest& request);

    // Contract: reads premultiplied destination, computes premultiplied
    // composition in shader, and overwrites target. destination and target
    // must be different framebuffers.
    bool compositeRasterLayer(
        const LayerRenderTransform& state,
        GLuint source_texture_id,
        const Framebuffer& destination,
        Framebuffer& target);
    bool compositeRasterLayerOverColor(
        const LayerRenderTransform& state,
        GLuint source_texture_id,
        const glm::vec4& destination_color,
        Framebuffer& target);
    bool compositeTintedRasterLayer(
        const LayerRenderTransform& state,
        GLuint source_texture_id,
        const glm::vec4& tint,
        const Framebuffer& destination,
        Framebuffer& target);
    bool compositeTintedRasterLayerOverColor(
        const LayerRenderTransform& state,
        GLuint source_texture_id,
        const glm::vec4& tint,
        const glm::vec4& destination_color,
        Framebuffer& target);
    bool compositeOnionRasterLayer(
        const LayerRenderTransform& state,
        GLuint source_texture_id,
        const glm::vec4& tint,
        int tint_mode,
        const Framebuffer& destination,
        Framebuffer& target);
    bool compositeOnionRasterLayerOverColor(
        const LayerRenderTransform& state,
        GLuint source_texture_id,
        const glm::vec4& tint,
        int tint_mode,
        const glm::vec4& destination_color,
        Framebuffer& target);

private:
    bool loadShader();
    bool refreshUniformLocations(const char* context);
    bool compositeLayerInternal(const LayerCompositeRequest& request);

    Shader m_shader;
    FullscreenTriangle m_triangle;
    GLint m_uLayerTexture = -1;
    GLint m_uDestinationTexture = -1;
    GLint m_uCompositionToLayer = -1;
    GLint m_uTargetToComposition = -1;
    GLint m_uTargetSize = -1;
    GLint m_uLayerSize = -1;
    GLint m_uSourceOrigin = -1;
    GLint m_uSourceTextureSize = -1;
    GLint m_uOpacity = -1;
    GLint m_uUseDestination = -1;
    GLint m_uDestinationColor = -1;
    GLint m_uBlendMode = -1;
    GLint m_uTintMode = -1;
    GLint m_uTint = -1;
};

} // namespace AnimationAPP
