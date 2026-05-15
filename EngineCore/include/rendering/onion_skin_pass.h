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

