#pragma once

#include "rendering/gl/framebuffer.h"
#include "rendering/gl/fullscreen_triangle.h"
#include "rendering/gl/shader.h"

#include <cstdint>

#include <glm.hpp>

namespace AnimationAPP {

struct LayerCompositeState {
    glm::mat3 composition_to_layer = glm::mat3(1.0f);
    float opacity = 1.0f;
    std::uint32_t source_width = 0u;
    std::uint32_t source_height = 0u;
    std::uint32_t layer_id = 0u;
};

class LayerCompositePass {
public:
    bool initialize();
    bool recreate();
    void shutdown();

    void beginCompositionTarget(
        Framebuffer& target,
        const glm::vec4& background_rgba);
    bool compositeRasterLayer(
        const LayerCompositeState& state,
        GLuint source_texture_id,
        Framebuffer& target);

private:
    bool loadShader();

    Shader m_shader;
    GLint m_uLayerTexture = -1;
    GLint m_uCompositionToLayer = -1;
    GLint m_uLayerSize = -1;
    GLint m_uOpacity = -1;
    FullscreenTriangle m_fullscreen_triangle;
};

} // namespace AnimationAPP
