#pragma once

#include "rendering/gl/framebuffer.h"
#include "rendering/gl/fullscreen_triangle.h"
#include "rendering/gl/shader.h"

namespace AnimationAPP {

class PresentPass {
public:
    bool initialize();
    bool recreate();
    void shutdown();

    bool presentToOutput(
        const Framebuffer& composition_output,
        Framebuffer& output_target);

private:
    bool loadShader();

    Shader m_shader;
    GLint m_uCanvas = -1;
    FullscreenTriangle m_fullscreen_triangle;
};

} // namespace AnimationAPP
