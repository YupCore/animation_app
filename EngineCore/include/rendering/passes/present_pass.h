#pragma once

#include "rendering/gl/framebuffer.h"
#include "rendering/gl/fullscreen_triangle.h"
#include "rendering/gl/shader.h"

namespace AnimationAPP {

enum class ViewportSamplingMode {
    Pixelated = 0,
    Filtered = 1,
};

enum class TransparencyBackgroundMode {
    Checker = 0,
    Solid = 1,
};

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

    bool isInitialized() const { return m_triangle.isValid() && m_shader.isValid(); }
    GLuint debugTriangleVaoForTest() const { return m_triangle.id(); }

    // Contract: encodes composition_output color texture to output_target using
    // overwrite drawing. Sets target viewport, disables blend/scissor/depth/cull
    // and framebuffer sRGB. Readback owns later GL_READ_FRAMEBUFFER state.
    bool presentToOutput(
        const Framebuffer& composition_output,
        Framebuffer& output_target,
        const PresentOutputRect* output_rect = nullptr);
    bool presentToScreen(
        const Framebuffer& source_output,
        int screen_width,
        int screen_height);

    void setSamplingMode(ViewportSamplingMode mode) { m_sampling_mode = mode; }
    ViewportSamplingMode samplingMode() const { return m_sampling_mode; }
    void setTransparencyBackground(
        TransparencyBackgroundMode mode,
        float r,
        float g,
        float b);

private:
    bool loadShader();
    bool refreshUniformLocations(const char* context);

    Shader m_shader;
    FullscreenTriangle m_triangle;
    GLint m_uCanvas = -1;
    GLint m_uSourceSize = -1;
    GLint m_uDestRect = -1;
    GLint m_uSamplingMode = -1;
    GLint m_uTransparencyBackgroundMode = -1;
    GLint m_uTransparencyBackgroundColor = -1;
    ViewportSamplingMode m_sampling_mode = ViewportSamplingMode::Pixelated;
    TransparencyBackgroundMode m_transparency_background_mode =
        TransparencyBackgroundMode::Checker;
    float m_transparency_background_color[3] = {0.78f, 0.80f, 0.86f};
};

} // namespace AnimationAPP
