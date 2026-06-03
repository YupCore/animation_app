#pragma once

#include "rendering/gl/framebuffer.h"
#include "rendering/gl/fullscreen_triangle.h"
#include "rendering/gl/shader.h"

#include <vector>

namespace AnimationAPP {

struct AlphaBoundsRect {
    int min_x = 0;
    int min_y = 0;
    int max_x_exclusive = 0;
    int max_y_exclusive = 0;
    bool has_pixels = false;
};

class AlphaBoundsGpuReducer {
public:
    void shutdown();
    void reloadShaders();

    bool findAlphaBounds(
        const Framebuffer& source_framebuffer,
        AlphaBoundsRect* out_bounds);

private:
    bool ensureResources(int source_width, int source_height);

    std::vector<Framebuffer> m_boundsFBOs;
    FullscreenTriangle m_triangle;
    Shader m_boundsInitShader;
    Shader m_boundsReduceShader;
    GLint m_boundsInitCanvasUniform = -1;
    GLint m_boundsInitSourceSizeUniform = -1;
    GLint m_boundsReduceSourceUniform = -1;
    GLint m_boundsReduceSourceSizeUniform = -1;
};

} // namespace AnimationAPP
