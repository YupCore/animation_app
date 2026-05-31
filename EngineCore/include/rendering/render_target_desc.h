#pragma once

#include "rendering/gl/framebuffer_desc.h"

namespace AnimationAPP {

inline TextureDesc make_texture_desc(
    int width,
    int height,
    GLenum internal_format,
    GLenum format,
    GLenum type,
    GLint filter,
    GLint wrap = GL_CLAMP_TO_EDGE) {
    TextureDesc desc;
    desc.target = GL_TEXTURE_2D;
    desc.width = width;
    desc.height = height;
    desc.internal_format = internal_format;
    desc.format = format;
    desc.type = type;
    desc.min_filter = filter;
    desc.mag_filter = filter;
    desc.wrap_s = wrap;
    desc.wrap_t = wrap;
    return desc;
}

inline FramebufferDesc make_output_rgba8_desc(int width, int height) {
    FramebufferDesc desc;
    desc.with_depth = false;
    desc.color = make_texture_desc(
        width,
        height,
        GL_RGBA8,
        GL_RGBA,
        GL_UNSIGNED_BYTE,
        GL_LINEAR);
    return desc;
}

inline FramebufferDesc make_composition_output_desc(int width, int height) {
    FramebufferDesc desc;
    desc.with_depth = false;
    desc.color = make_texture_desc(
        width,
        height,
        GL_RGBA16F,
        GL_RGBA,
        GL_FLOAT,
        GL_LINEAR);
    return desc;
}

inline FramebufferDesc make_linear_canvas_desc(int width, int height) {
    FramebufferDesc desc;
    desc.with_depth = false;
    desc.color = make_texture_desc(
        width,
        height,
        GL_RGBA16F,
        GL_RGBA,
        GL_FLOAT,
        GL_NEAREST);
    return desc;
}

inline FramebufferDesc make_scratch_desc(int width, int height, bool stores_color) {
    FramebufferDesc desc;
    desc.with_depth = false;
    desc.color = make_texture_desc(
        width,
        height,
        stores_color ? GL_RGBA16F : GL_R16F,
        stores_color ? GL_RGBA : GL_RED,
        GL_FLOAT,
        GL_NEAREST);
    return desc;
}

inline TextureDesc make_filter_result_texture_desc(int width, int height) {
    return make_texture_desc(
        width,
        height,
        GL_RGBA16F,
        GL_RGBA,
        GL_FLOAT,
        GL_NEAREST);
}

inline TextureDesc make_mask_texture_desc(int width, int height) {
    return make_texture_desc(
        width,
        height,
        GL_R16F,
        GL_RED,
        GL_FLOAT,
        GL_NEAREST);
}

} // namespace AnimationAPP
