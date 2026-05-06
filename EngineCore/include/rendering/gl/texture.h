#pragma once

#include "gl_resource.h"
#include <memory>
#include <functional>

namespace AnimationAPP {

    /**
     * @brief Cross-platform texture wrapper with automatic resource management
     * Handles texture creation, updates, and automatic recreation on context loss (Android)
     * Implements IGLResource for centralized resource management.
     * @brief NOTE: This class does not guarantee content persistence, textures can vanish on context loss.
     */
    class Texture2D : public IGLResource, public std::enable_shared_from_this<Texture2D> {
    public:
        Texture2D();
        ~Texture2D() override;

        // Non-copyable but movable
        Texture2D(const Texture2D&) = delete;
        Texture2D& operator=(const Texture2D&) = delete;
        Texture2D(Texture2D&& other) noexcept;
        Texture2D& operator=(Texture2D&& other) noexcept;

        /**
         * @brief Create texture with specified dimensions and format
         * @param width Texture width
         * @param height Texture height
         * @param internalFormat OpenGL internal format (e.g., GL_RGBA8)
         * @param format Pixel data format (e.g., GL_RGBA)
         * @param type Data type (e.g., GL_UNSIGNED_BYTE)
         * @param data Initial pixel data (nullptr for empty texture)
         * @return true if creation successful
         */
        [[nodiscard]] bool create(const std::string& debugName, int width, int height, const void* data = nullptr, GLenum internalFormat = GL_RGBA8,
            GLenum format = GL_RGBA, GLenum type = GL_UNSIGNED_BYTE, bool keepData = false);

        /**
         * @brief Update texture data
         * @param data Pixel data to upload
         * @param x X offset
         * @param y Y offset
         * @param width Update width
         * @param height Update height
         */
        void update(const void* data, int x = 0, int y = 0, int width = -1, int height = -1);

        /**
         * @brief Clear texture to specified color
         */
        void clear(float r = 1.0f, float g = 1.0f, float b = 1.0f, float a = 1.0f);

        /**
         * @brief Read pixel data from the texture
         * @param x X offset (default: 0)
         * @param y Y offset (default: 0)
         * @param width Read width (-1 for full width)
         * @param height Read height (-1 for full height)
         * @return Vector of pixel data (RGBA, unsigned byte), empty on failure
         *
         * @note Uses FBO-based glReadPixels for OpenGL ES 3.0 compatibility.
         */
        [[nodiscard]] std::vector<unsigned char> read(int x = 0, int y = 0, int width = -1, int height = -1) const;

        /**
         * @brief Bind texture to specified texture unit
         */
        void bind(int unit = 0) const;

        void destroy() override;

        /**
         * @brief Recreate texture (for context restoration)
         */
        [[nodiscard]] bool recreate() override;

        // Getters
        GLuint getID() const { return m_textureID; }
        int getWidth() const { return m_width; }
        int getHeight() const { return m_height; }
        int getChannelCount() const;
        [[nodiscard]] bool isValid() const override { return m_textureID != 0; }

        // Filtering and wrapping
        void setParameters(GLenum minFilter, GLenum magFilter, GLenum wrapS, GLenum wrapT);

        uint64_t getMemorySize() const;

        // IGLResource interface
        [[nodiscard]] ResourceType getResourceType() const override { return ResourceType::Texture; }
        [[nodiscard]] std::string getResourceName() const override { return m_name; }
        void setName(const std::string& name) { m_name = name; }

    private:
        GLuint m_textureID;
        int m_width;
        int m_height;
        GLenum m_internalFormat;
        GLenum m_format;
        GLenum m_type;
        GLenum m_minFilter;
        GLenum m_magFilter;
        GLenum m_wrapS;
        GLenum m_wrapT;

        bool m_created;
        std::string m_name;
    };

} // namespace AnimationAPP