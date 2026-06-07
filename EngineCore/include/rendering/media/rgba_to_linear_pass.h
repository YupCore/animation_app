#pragma once

#include "gpu/framebuffer.h"
#include "gpu/fullscreen_triangle.h"
#include "gpu/shader.h"
#include "io/media/media_decode_session.h"

namespace AnimationAPP {

class RgbaToLinearPass {
public:
    [[nodiscard]] bool initialize();
    void shutdown();
    [[nodiscard]] bool recreate();
    [[nodiscard]] bool reloadShaders();

    [[nodiscard]] bool isInitialized() const {
        return m_triangle.isValid() && m_shader.isValid();
    }

    [[nodiscard]] bool convert(
        GLuint rgba_texture,
        MediaColorTransfer transfer,
        bool flip_y,
        const Framebuffer& dst);

private:
    [[nodiscard]] bool loadShaders();
    [[nodiscard]] bool refreshUniformLocations(const char* context);

    Shader m_shader;
    FullscreenTriangle m_triangle;
    GLint m_u_rgba_texture = -1;
    GLint m_u_color_transfer = -1;
    GLint m_u_flip_y = -1;
};

} // namespace AnimationAPP
