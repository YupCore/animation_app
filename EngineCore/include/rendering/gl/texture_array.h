#pragma once

#include "gl_resource.h"
#include <vector>
#include <memory>
#include <string>

namespace AnimationAPP {

/**
 * @brief 2D Texture Array for animated brush tips
 * 
 * Uses GL_TEXTURE_2D_ARRAY to store multiple brush textures in a single GPU resource.
 * Each layer can be selected per-stamp based on various criteria (random, pressure, etc.)
 */
class Texture2DArray : public IGLResource, public std::enable_shared_from_this<Texture2DArray> {
public:
    Texture2DArray();
    ~Texture2DArray() override;

    // Non-copyable but movable
    Texture2DArray(const Texture2DArray&) = delete;
    Texture2DArray& operator=(const Texture2DArray&) = delete;
    Texture2DArray(Texture2DArray&& other) noexcept;
    Texture2DArray& operator=(Texture2DArray&& other) noexcept;

    /**
     * @brief Create texture array from individual layer data
     * @param width Width of each layer
     * @param height Height of each layer
     * @param layers Number of layers
     * @param layerData Vector of pointers to pixel data for each layer
     * @param internalFormat OpenGL internal format (e.g., GL_RGBA8)
     * @param format Pixel data format (e.g., GL_RGBA)
     * @param type Data type (e.g., GL_UNSIGNED_BYTE)
     * @return true if creation successful
     */
    [[nodiscard]] bool create(int width, int height, int layers,
                              const std::vector<const void*>& layerData,
                              GLenum internalFormat = GL_RGBA8,
                              GLenum format = GL_RGBA,
                              GLenum type = GL_UNSIGNED_BYTE);

    /**
     * @brief Create texture array from a single atlas image
     * Atlas is assumed to be arranged as a grid of cells
     * @param atlasData Full atlas pixel data
     * @param atlasWidth Total atlas width
     * @param atlasHeight Total atlas height
     * @param cellWidth Width of each cell
     * @param cellHeight Height of each cell
     * @param cols Number of columns in the grid
     * @param rows Number of rows in the grid
     * @param format Pixel format
     * @param type Data type
     * @return true if creation successful
     */
    [[nodiscard]] bool createFromAtlas(const void* atlasData,
                                       int atlasWidth, int atlasHeight,
                                       int cellWidth, int cellHeight,
                                       int cols, int rows,
                                       GLenum internalFormat = GL_RGBA8,
                                       GLenum format = GL_RGBA,
                                       GLenum type = GL_UNSIGNED_BYTE);

    /**
     * @brief Create texture array from a single contiguous buffer
     * Data is assumed to be arranged layer by layer (all pixels of layer 0, then layer 1, etc.)
     * This is more efficient than individual layer pointers as it avoids intermediate copies.
     * @param data Contiguous pixel data for all layers
     * @param width Width of each layer
     * @param height Height of each layer
     * @param layers Number of layers
     * @param internalFormat OpenGL internal format
     * @param format Pixel data format  
     * @param type Data type
     * @return true if creation successful
     */
    [[nodiscard]] bool createFromContiguousBuffer(const void* data,
                                                   int width, int height, int layers,
                                                   GLenum internalFormat = GL_RGBA8,
                                                   GLenum format = GL_RGBA,
                                                   GLenum type = GL_UNSIGNED_BYTE);

    /**
     * @brief Bind texture array to specified texture unit
     */
    void bind(int unit = 0) const;

    void destroy() override;

    /**
     * @brief Recreate texture (for context restoration)
     */
    [[nodiscard]] bool recreate() override;

    // Accessors
    GLuint getID() const { return m_textureID; }
    int getWidth() const { return m_width; }
    int getHeight() const { return m_height; }
    int getLayerCount() const { return m_layerCount; }
    [[nodiscard]] bool isValid() const override { return m_textureID != 0; }

    int getChannelCount() const {
        if (m_format == GL_RGB) return 3;
        if (m_format == GL_RED) return 1;
        return 4; // Default RGBA
    }

    /**
     * @brief Read back all texture layers as a single flat buffer
     * Data is arranged layer by layer (Layer 0, Layer 1, ...)
     */
    std::vector<uint8_t> read() const;

    // Filtering and wrapping
    void setParameters(GLenum minFilter, GLenum magFilter, GLenum wrapS, GLenum wrapT);

    // IGLResource interface
    [[nodiscard]] ResourceType getResourceType() const override { return ResourceType::Texture; }
    [[nodiscard]] std::string getResourceName() const override { return m_name; }
    void setName(const std::string& name) { m_name = name; }

private:
    GLuint m_textureID = 0;
    int m_width = 0;
    int m_height = 0;
    int m_layerCount = 0;
    GLenum m_internalFormat = GL_RGBA8;
    GLenum m_format = GL_RGBA;
    GLenum m_type = GL_UNSIGNED_BYTE;
    GLenum m_minFilter = GL_LINEAR;
    GLenum m_magFilter = GL_LINEAR;
    GLenum m_wrapS = GL_CLAMP_TO_EDGE;
    GLenum m_wrapT = GL_CLAMP_TO_EDGE;

    std::string m_name;
    std::vector<uint8_t> m_backupData; // For context loss recovery
};

} // namespace AnimationAPP
