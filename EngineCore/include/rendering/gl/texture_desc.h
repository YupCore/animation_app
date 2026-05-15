#pragma once

#include "core/gl_includes.h"

namespace AnimationAPP {

struct TextureDesc {
    GLenum target = GL_TEXTURE_2D;
    int width = 0;
    int height = 0;
    GLenum internal_format = GL_RGBA8;
    GLenum format = GL_RGBA;
    GLenum type = GL_UNSIGNED_BYTE;
    GLint min_filter = GL_LINEAR;
    GLint mag_filter = GL_LINEAR;
    GLint wrap_s = GL_CLAMP_TO_EDGE;
    GLint wrap_t = GL_CLAMP_TO_EDGE;
};

} // namespace AnimationAPP
