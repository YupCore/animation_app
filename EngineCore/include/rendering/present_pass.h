#pragma once

#include "rendering/gl/framebuffer.h"
#include "rendering/gl/fullscreen_triangle.h"
#include "rendering/gl/shader.h"

namespace AnimationAPP {

struct PresentOutputRect {
    int left = 0;
    int bottom = 0;
    int width = 0;
    int height = 0;

    bool isValid() const { return width > 0 && height > 0; }
};

class PresentPass {
public:
    bool initialize();
    bool recreate();
    void shutdown();

    // Contract: encodes composition_output color texture to output_target using
    // overwrite drawing. Sets target viewport, disables blend/scissor/depth/cull
    // and framebuffer sRGB. Readback owns later GL_READ_FRAMEBUFFER state.
    bool presentToOutput(
        const Framebuffer& composition_output,
        Framebuffer& output_target,
        const PresentOutputRect* output_rect = nullptr);

private:
    bool loadShader();

    Shader m_shader;
    GLint m_uCanvas = -1;
    GLint m_uSourceSize = -1;
    GLint m_uDestRect = -1;
    FullscreenTriangle m_fullscreen_triangle;
};

} // namespace AnimationAPP
