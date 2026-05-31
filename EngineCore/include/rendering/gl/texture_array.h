#pragma once

#include "core/gl_includes.h"
#include "rendering/gl/texture_desc.h"

#include <string>
#include <vector>

namespace AnimationAPP {

struct TextureArrayDesc {
    GLenum target = GL_TEXTURE_2D_ARRAY;
    int width = 0;
    int height = 0;
    int layer_count = 0;
    GLenum internal_format = GL_RGBA8;
    GLenum format = GL_RGBA;
    GLenum type = GL_UNSIGNED_BYTE;
    TextureSamplerDesc sampler;
    ResourceUsageIntent usage_intent = ResourceUsageIntent::SourceTexture;

    [[nodiscard]] bool isValid() const
    {
        return target == GL_TEXTURE_2D_ARRAY &&
            width > 0 &&
            height > 0 &&
            layer_count > 0;
    }

    [[nodiscard]] bool isStorageCompatibleWith(const TextureArrayDesc& other) const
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

/**
 * @brief 2D Texture Array for animated brush tips
 * 
 * Uses GL_TEXTURE_2D_ARRAY to store multiple brush textures in a single GPU resource.
 * Each layer can be selected per-stamp based on various criteria (random, pressure, etc.)
 */
class Texture2DArray {
public:
    Texture2DArray();
    ~Texture2DArray();

    // Non-copyable but movable
    Texture2DArray(const Texture2DArray&) = delete;
    Texture2DArray& operator=(const Texture2DArray&) = delete;
    Texture2DArray(Texture2DArray&& other) noexcept;
    Texture2DArray& operator=(Texture2DArray&& other) noexcept;

    /**
     * @brief Create texture array from explicit descriptor and contiguous layer-major data
     */
    [[nodiscard]] bool create(const TextureArrayDesc& desc, const void* data);

    /**
     * @brief Bind texture array to specified texture unit
     */
    void bind(int unit = 0) const;

    void destroy();

    /**
     * @brief Recreate texture (for context restoration)
     */
    [[nodiscard]] bool recreate();

    // Accessors
    GLuint getID() const { return m_textureID; }
    int getWidth() const { return m_desc.width; }
    int getHeight() const { return m_desc.height; }
    int getLayerCount() const { return m_desc.layer_count; }
    const TextureArrayDesc& getDesc() const { return m_desc; }
    [[nodiscard]] bool isValid() const { return m_textureID != 0; }

    int getChannelCount() const {
        if (m_desc.format == GL_RGB) return 3;
        if (m_desc.format == GL_RED) return 1;
        return 4; // Default RGBA
    }

    /**
     * @brief Read back all texture layers as a single flat buffer
     * Data is arranged layer by layer (Layer 0, Layer 1, ...)
     */
    std::vector<uint8_t> read() const;

    // Filtering and wrapping
    void setParameters(GLenum minFilter, GLenum magFilter, GLenum wrapS, GLenum wrapT);

    void setName(const std::string& name);

private:
    GLuint m_textureID = 0;
    TextureArrayDesc m_desc;

    std::string m_name;
    std::vector<uint8_t> m_backupData; // For context loss recovery
};

} // namespace AnimationAPP
