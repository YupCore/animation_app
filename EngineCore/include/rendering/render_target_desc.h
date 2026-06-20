#pragma once

#include "gpu/framebuffer_desc.h"
#include "project/effect_package.h"

namespace AnimationAPP {

inline TextureDesc make_texture_desc(
    int width,
    int height,
    GLenum internal_format,
    GLenum format,
    GLenum type,
    GLint filter,
    GLint wrap = GL_CLAMP_TO_EDGE,
    ResourceUsageIntent usage_intent = ResourceUsageIntent::TransientRenderTarget) {
    TextureDesc desc;
    desc.target = GL_TEXTURE_2D;
    desc.width = width;
    desc.height = height;
    desc.internal_format = internal_format;
    desc.format = format;
    desc.type = type;
    desc.sampler.min_filter = filter;
    desc.sampler.mag_filter = filter;
    desc.sampler.wrap_s = wrap;
    desc.sampler.wrap_t = wrap;
    desc.usage_intent = usage_intent;
    return desc;
}

inline FramebufferDesc make_framebuffer_desc(
    const TextureDesc& color,
    bool with_depth = false) {
    FramebufferDesc desc;
    desc.with_depth = with_depth;
    desc.color = color;
    return desc;
}

// 8-bit sRGB-encoded output descriptor. The present pass writes sRGB
// values here (the shader applies linearToSrgb), so a bitwise blit to
// the sRGB swap chain and a bitwise 8-bit readback both return correct
// sRGB bytes. 8-bit precision in dark frames is the bottleneck for
// visible banding, but moving the present target to a linear float
// format breaks the blit-to-sRGB-write control path: the blit from a
// float source to an sRGB destination is *not* guaranteed to apply
// sRGB encoding on every driver, and the WGL test suite confirms at
// least one driver skips it. Until we add a sRGB intermediate blit
// in the readback path or move the engine API readback to floats,
// keep this as the 8-bit sRGB-encoded UNORM the rest of the codebase
// (disk frame cache, thumbnail, integration tests) assumes.
inline FramebufferDesc make_output_rgba8_desc(int width, int height) {
    return make_framebuffer_desc(make_texture_desc(
        width,
        height,
        GL_RGBA8,
        GL_RGBA,
        GL_UNSIGNED_BYTE,
        GL_LINEAR,
        GL_CLAMP_TO_EDGE,
        ResourceUsageIntent::ReadbackTarget));
}

inline FramebufferDesc make_composition_output_desc(int width, int height) {
    return make_framebuffer_desc(make_texture_desc(
        width,
        height,
        GL_RGBA16F,
        GL_RGBA,
        GL_FLOAT,
        GL_LINEAR,
        GL_CLAMP_TO_EDGE,
        ResourceUsageIntent::TransientRenderTarget));
}

inline FramebufferDesc make_preview_cache_rgba8_desc(int width, int height) {
    return make_framebuffer_desc(make_texture_desc(
        width,
        height,
        GL_RGBA8,
        GL_RGBA,
        GL_UNSIGNED_BYTE,
        GL_LINEAR,
        GL_CLAMP_TO_EDGE,
        ResourceUsageIntent::TransientRenderTarget));
}

inline FramebufferDesc make_linear_canvas_desc(int width, int height) {
    return make_framebuffer_desc(make_texture_desc(
        width,
        height,
        GL_RGBA16F,
        GL_RGBA,
        GL_FLOAT,
        GL_NEAREST,
        GL_CLAMP_TO_EDGE,
        ResourceUsageIntent::WorkspaceScratch));
}

inline FramebufferDesc make_scratch_desc(int width, int height, bool stores_color) {
    return make_framebuffer_desc(make_texture_desc(
        width,
        height,
        stores_color ? GL_RGBA16F : GL_R16F,
        stores_color ? GL_RGBA : GL_RED,
        GL_FLOAT,
        GL_NEAREST,
        GL_CLAMP_TO_EDGE,
        ResourceUsageIntent::WorkspaceScratch));
}

inline FramebufferDesc make_filter_scratch_desc(int width, int height) {
    FramebufferDesc desc = make_framebuffer_desc(make_texture_desc(
        width,
        height,
        GL_RGBA16F,
        GL_RGBA,
        GL_FLOAT,
        GL_NEAREST,
        GL_CLAMP_TO_EDGE,
        ResourceUsageIntent::TransientRenderTarget));
    desc.additional_color_attachments.push_back(
        make_texture_desc(
            width,
            height,
            GL_R16F,
            GL_RED,
            GL_FLOAT,
            GL_NEAREST,
            GL_CLAMP_TO_EDGE,
            ResourceUsageIntent::MaskTarget));
    return desc;
}

inline FramebufferDesc make_effect_scratch_desc(
    int width,
    int height,
    EffectScratchFormat format) {
    switch (format) {
    case EffectScratchFormat::Rgba8:
        return make_framebuffer_desc(make_texture_desc(
            width,
            height,
            GL_RGBA8,
            GL_RGBA,
            GL_UNSIGNED_BYTE,
            GL_LINEAR,
            GL_CLAMP_TO_EDGE,
            ResourceUsageIntent::TransientRenderTarget));
    case EffectScratchFormat::R8:
        return make_framebuffer_desc(make_texture_desc(
            width,
            height,
            GL_R8,
            GL_RED,
            GL_UNSIGNED_BYTE,
            GL_NEAREST,
            GL_CLAMP_TO_EDGE,
            ResourceUsageIntent::TransientRenderTarget));
    case EffectScratchFormat::R16f:
        return make_framebuffer_desc(make_texture_desc(
            width,
            height,
            GL_R16F,
            GL_RED,
            GL_FLOAT,
            GL_NEAREST,
            GL_CLAMP_TO_EDGE,
            ResourceUsageIntent::TransientRenderTarget));
    case EffectScratchFormat::Rgba16f:
    default:
        return make_framebuffer_desc(make_texture_desc(
            width,
            height,
            GL_RGBA16F,
            GL_RGBA,
            GL_FLOAT,
            GL_LINEAR,
            GL_CLAMP_TO_EDGE,
            ResourceUsageIntent::TransientRenderTarget));
    }
}

} // namespace AnimationAPP
