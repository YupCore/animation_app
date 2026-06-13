#pragma once

#include "gpu/gl_includes.h"
#include "gpu/resource_restore_policy.h"

#include <cstdint>
#include <limits>

namespace AnimationAPP {

enum class ResourceUsageIntent {
    SourceTexture,
    TransientRenderTarget,
    ReadbackTarget,
    MaskTarget,
    WorkspaceScratch,
};

struct TextureSamplerDesc {
    GLint min_filter = GL_LINEAR;
    GLint mag_filter = GL_LINEAR;
    GLint wrap_s = GL_CLAMP_TO_EDGE;
    GLint wrap_t = GL_CLAMP_TO_EDGE;

    [[nodiscard]] bool operator==(const TextureSamplerDesc& other) const
    {
        return min_filter == other.min_filter &&
            mag_filter == other.mag_filter &&
            wrap_s == other.wrap_s &&
            wrap_t == other.wrap_t;
    }
};

struct TextureDesc {
    GLenum target = GL_TEXTURE_2D;
    int width = 0;
    int height = 0;
    int layer_count = 1;
    GLenum internal_format = GL_RGBA8;
    GLenum format = GL_RGBA;
    GLenum type = GL_UNSIGNED_BYTE;
    TextureSamplerDesc sampler;
    ResourceUsageIntent usage_intent = ResourceUsageIntent::SourceTexture;
    GpuResourceRestorePolicy restore_policy = GpuResourceRestorePolicy::Transient;

    [[nodiscard]] bool isValid() const
    {
        if (target == GL_TEXTURE_2D) {
            return width > 0 && height > 0 && layer_count == 1;
        }
        if (target == GL_TEXTURE_2D_ARRAY) {
            return width > 0 && height > 0 && layer_count > 0;
        }
        return false;
    }

    [[nodiscard]] bool isStorageCompatibleWith(const TextureDesc& other) const
    {
        return target == other.target &&
            width == other.width &&
            height == other.height &&
            layer_count == other.layer_count &&
            internal_format == other.internal_format &&
            format == other.format &&
            type == other.type;
    }
};

[[nodiscard]] inline std::uint64_t texture_desc_storage_bytes_per_pixel(
    const TextureDesc& desc) {
    switch (desc.internal_format) {
    case GL_R8:
        return 1u;
    case GL_RG8:
        return 2u;
    case GL_RGB8:
        return 3u;
    case GL_RGBA8:
        return 4u;
#ifdef GL_R16
    case GL_R16:
        return 2u;
#endif
#ifdef GL_RG16
    case GL_RG16:
        return 4u;
#endif
#ifdef GL_RGB16
    case GL_RGB16:
        return 6u;
#endif
#ifdef GL_RGBA16
    case GL_RGBA16:
        return 8u;
#endif
    case GL_R16F:
        return 2u;
    case GL_RG16F:
        return 4u;
    case GL_RGB16F:
        return 6u;
    case GL_RGBA16F:
        return 8u;
    case GL_R32F:
        return 4u;
    case GL_RG32F:
        return 8u;
    case GL_RGB32F:
        return 12u;
    case GL_RGBA32F:
        return 16u;
    default:
        return 0u;
    }
}

[[nodiscard]] inline std::uint64_t texture_desc_storage_byte_size(
    const TextureDesc& desc) {
    if (!desc.isValid()) {
        return 0u;
    }
    const std::uint64_t bytes_per_pixel =
        texture_desc_storage_bytes_per_pixel(desc);
    if (bytes_per_pixel == 0u) {
        return 0u;
    }
    const std::uint64_t width = static_cast<std::uint64_t>(desc.width);
    const std::uint64_t height = static_cast<std::uint64_t>(desc.height);
    const std::uint64_t layers = static_cast<std::uint64_t>(desc.layer_count);
    const std::uint64_t max = (std::numeric_limits<std::uint64_t>::max)();
    if (width > max / height) {
        return 0u;
    }
    const std::uint64_t pixels = width * height;
    if (pixels > max / layers) {
        return 0u;
    }
    const std::uint64_t texels = pixels * layers;
    if (texels > max / bytes_per_pixel) {
        return 0u;
    }
    return texels * bytes_per_pixel;
}

} // namespace AnimationAPP
