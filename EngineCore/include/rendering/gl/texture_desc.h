#pragma once

#include "core/gl_includes.h"
#include "rendering/gl/resource_restore_policy.h"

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

} // namespace AnimationAPP
