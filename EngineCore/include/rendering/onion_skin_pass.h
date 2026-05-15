#pragma once

#include "rendering/gl/framebuffer.h"
#include "rendering/gl/fullscreen_triangle.h"
#include "rendering/gl/shader.h"

#include <glm.hpp>

namespace AnimationAPP {

class OnionSkinPass {
public:
    bool initialize();
    void shutdown();
    bool recreate();

    // Contract: reads source color texture on unit 0 and alpha-composites tinted
    // overlay into target. Sets target viewport, disables scissor/depth/cull and
    // framebuffer sRGB, then establishes straight-alpha over blending.
    bool compositeTinted(
        const Framebuffer& source,
        Framebuffer& target,
        const glm::vec4& tint,
        float opacity);

private:
    bool loadShader();

    Shader m_shader;
    GLint m_uSourceTexture = -1;
    GLint m_uTint = -1;
    GLint m_uOpacity = -1;
    FullscreenTriangle m_fullscreen_triangle;
};

} // namespace AnimationAPP
