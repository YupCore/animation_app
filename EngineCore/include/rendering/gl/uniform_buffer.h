#pragma once

#include "gl_resource.h"
#include <vector>

namespace AnimationAPP {

/**
 * @brief Wrapper for OpenGL Uniform Buffer Objects (UBO)
 * 
 * Manages UBO creation, updates, and binding.
 * Inherits from IGLResource for automatic recreation on context loss.
 */
class UniformBufferObject : public IGLResource, public std::enable_shared_from_this<UniformBufferObject> {
public:
    /**
     * @brief Create a UBO with specified size
     * @param size Size in bytes
     * @param usage GL usage hint (e.g. GL_DYNAMIC_DRAW)
     */
    UniformBufferObject(size_t size, GLenum usage = GL_DYNAMIC_DRAW);
    ~UniformBufferObject() override;

    // IGLResource implementation
    bool recreate() override;
    void destroy() override;
    bool isValid() const override { return m_rendererID != 0; }
    ResourceType getResourceType() const override { return ResourceType::Buffer; }
    std::string getResourceName() const override { return m_name; }

    /**
     * @brief Set debug name
     */
    void setName(const std::string& name) { m_name = name; }

    /**
     * @brief Bind this UBO to a specific binding point
     * @param bindingPoint The binding point index
     */
    void bindBase(GLuint bindingPoint) const;

    /**
     * @brief Bind this UBO to GL_UNIFORM_BUFFER target
     */
    void bind() const;

    /**
     * @brief Unbind GL_UNIFORM_BUFFER
     */
    void unbind() const;

    /**
     * @brief Update buffer data
     * @param data Pointer to data
     * @param size Size of data in bytes
     * @param offset Offset in bytes
     */
    void update(const void* data, size_t size, size_t offset = 0);

    /**
     * @brief Get the GL ID
     */
    GLuint getID() const { return m_rendererID; }

private:
    GLuint m_rendererID = 0;
    size_t m_size = 0;
    GLenum m_usage = GL_DYNAMIC_DRAW;
    std::string m_name;
    mutable bool m_registered = false;  // Tracks if auto-registered with GLResourceManager
};

} // namespace AnimationAPP
