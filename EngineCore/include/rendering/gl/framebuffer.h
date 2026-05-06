#pragma once

#include "core/gl_includes.h"
#include "rendering/gl/texture.h"
#include <memory>

namespace AnimationAPP {

/**
 * @brief Framebuffer Object wrapper for render-to-texture operations
 * Handles automatic recreation on context loss for cross-platform stability.
 * Implements IGLResource for centralized resource management.
 */
class Framebuffer : public IGLResource, public std::enable_shared_from_this<Framebuffer> {
public:
    Framebuffer();
    ~Framebuffer() override;

    // Non-copyable but movable
    Framebuffer(const Framebuffer&) = delete;
    Framebuffer& operator=(const Framebuffer&) = delete;
    Framebuffer(Framebuffer&& other) noexcept;
    Framebuffer& operator=(Framebuffer&& other) noexcept;

    /**
     * @brief Create framebuffer with customizable color attachment
	 * @param debugName Name for debugging purposes
     * @param width Framebuffer width
     * @param height Framebuffer height
     * @param withDepth Whether to attach depth buffer
     * @param internalFormat OpenGL internal format (e.g., GL_RGBA8, GL_RGBA16F)
     * @param format OpenGL format (e.g., GL_RGBA)
     * @param dataType Data type of the pixel data (e.g., GL_UNSIGNED_BYTE, GL_FLOAT)
     * @param filter Min/Mag filter mode (e.g., GL_LINEAR, GL_NEAREST)
     * @param wrap Wrap mode (e.g., GL_CLAMP_TO_EDGE, GL_REPEAT)
     * @return true if creation successful
     */
    [[nodiscard]] bool create(const std::string& debugName, int width, int height,
        bool withDepth = false,
        GLint internalFormat = GL_RGBA8,
        GLenum format = GL_RGBA,
        GLenum dataType = GL_UNSIGNED_BYTE,
        GLint filter = GL_LINEAR,
        GLint wrap = GL_CLAMP_TO_EDGE);

    /**
     * @brief Bind framebuffer for rendering
     * @param setViewport If true, sets glViewport to framebuffer dimensions
	 * @param bindMode Framebuffer bind mode (GL_FRAMEBUFFER, GL_DRAW_FRAMEBUFFER, GL_READ_FRAMEBUFFER)
     */
    void bind(bool setViewport = true, int bindMode = GL_FRAMEBUFFER) const;

    /**
     * @brief Bind the default framebuffer (0)
     */
    static void bindDefault();

    /**
     * @brief Clear framebuffer
     */
    void clear(float r = 0.0f, float g = 0.0f, float b = 0.0f, float a = 0.0f);

    /**
     * @brief Free GPU resources
     */
    void destroy() override;

    /**
     * @brief Recreate framebuffer (for context restoration)
     */
    [[nodiscard]] bool recreate() override;

    // Getters
    GLuint getID() const { return m_fboID; }
    Texture2D* getColorTexture() { return &m_colorTexture; }
    const Texture2D* getColorTexture() const { return &m_colorTexture; }
    int getWidth() const { return m_width; }
    int getHeight() const { return m_height; }
    [[nodiscard]] bool isValid() const override { return m_fboID != 0 && m_colorTexture.isValid(); }

    // IGLResource interface
    [[nodiscard]] ResourceType getResourceType() const override { return ResourceType::Framebuffer; }
    [[nodiscard]] std::string getResourceName() const override { return m_name; }
    void setName(const std::string& name) { m_name = name; }

private:
    GLuint m_fboID;
    GLuint m_depthRBO;
    Texture2D m_colorTexture;
    int m_width;
    int m_height;
    bool m_hasDepth;
    bool m_created;

    // Format storage for recreation
    GLint m_internalFormat = GL_RGBA8;
    GLenum m_format = GL_RGBA;
    GLenum m_type = GL_UNSIGNED_BYTE;
    GLint m_filter = GL_LINEAR;
    GLint m_wrap = GL_CLAMP_TO_EDGE;

    bool checkStatus() const;

    std::string m_name;
};

} // namespace AnimationAPP
