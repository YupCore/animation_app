#pragma once

#include "core/gl_includes.h"
#include "rendering/gl/framebuffer_desc.h"
#include "rendering/gl/texture.h"
#include <string>
#include <vector>

namespace AnimationAPP {

/**
 * @brief Framebuffer Object wrapper for render-to-texture operations
 * Stores its attachment descriptor for explicit owner-driven recreation.
 */
class Framebuffer {
public:
    Framebuffer();
    ~Framebuffer();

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
    [[nodiscard]] bool create(const std::string& debugName, const FramebufferDesc& desc);

    void destroy();
    [[nodiscard]] bool recreate();

    // Getters
    GLuint getID() const { return m_fboID; }

    /**
     * @brief Get the FBO's primary color attachment.
     *
     * Pointer stability: the returned Texture* is stable across
     * recreate() / create() / destroy() cycles. The Texture is held by
     * value inside the Framebuffer, so its address does not change. The
     * underlying GL handle inside the Texture does change, but pointers
     * to the Texture object itself stay valid as long as the Framebuffer
     * lives.
     */
    Texture* getColorTexture() { return &m_colorTexture; }
    const Texture* getColorTexture() const { return &m_colorTexture; }
    Texture* getColorTexture(size_t attachmentIndex);
    const Texture* getColorTexture(size_t attachmentIndex) const;
    size_t getColorAttachmentCount() const { return 1 + m_additionalColorTextures.size(); }
    int getWidth() const { return m_desc.color.width; }
    int getHeight() const { return m_desc.color.height; }
    const FramebufferDesc& getDesc() const { return m_desc; }
    [[nodiscard]] bool isValid() const;
    void setName(const std::string& name) { m_name = name; }

private:
    GLuint m_fboID;
    GLuint m_depthRBO;
    Texture m_colorTexture;
    std::vector<Texture> m_additionalColorTextures;

    FramebufferDesc m_desc;

    bool checkStatus() const;

    std::string m_name;
};

} // namespace AnimationAPP

