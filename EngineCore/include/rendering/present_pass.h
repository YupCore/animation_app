#pragma once

#include "rendering/gl/framebuffer.h"
#include "rendering/gl/shader.h"

namespace AnimationAPP {

class PresentPass {
public:
    bool initialize();
    bool recreate();
    void shutdown();

    bool presentTextureToOutput(
        GLuint source_texture_id,
        Framebuffer& output_target);

    bool presentToOutput(
        const Framebuffer& composition_output,
        Framebuffer& output_target);

private:
    bool loadShader();

    Shader m_shader;
    GLint m_uCanvas = -1;
    GLuint m_vao = 0;
};

} // namespace AnimationAPP
