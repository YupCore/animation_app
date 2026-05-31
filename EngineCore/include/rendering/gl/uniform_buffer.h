#pragma once

#include "core/gl_includes.h"
#include <string>
#include <vector>

namespace AnimationAPP {

struct UniformBufferDesc {
    size_t size = 0;
    GLenum usage = GL_DYNAMIC_DRAW;

    [[nodiscard]] bool isValid() const
    {
        return size > 0;
    }
};

/**
 * @brief Wrapper for OpenGL Uniform Buffer Objects (UBO)
 * 
 * Manages UBO allocation, updates, and binding.
 * Base class does not own CPU-side contents for context restore.
 */
class UniformBufferObject {
public:
    /**
     * @brief Create a UBO with specified size
     * @param size Size in bytes
     * @param usage GL usage hint (e.g. GL_DYNAMIC_DRAW)
     */
    UniformBufferObject(size_t size, GLenum usage = GL_DYNAMIC_DRAW);
    explicit UniformBufferObject(const UniformBufferDesc& desc);
    virtual ~UniformBufferObject();

    UniformBufferObject(const UniformBufferObject&) = delete;
    UniformBufferObject& operator=(const UniformBufferObject&) = delete;
    UniformBufferObject(UniformBufferObject&& other) noexcept;
    UniformBufferObject& operator=(UniformBufferObject&& other) noexcept;

    virtual bool recreate();
    virtual void destroy();
    bool isValid() const { return m_rendererID != 0; }

    /**
     * @brief Set debug name
     */
    void setName(const std::string& name);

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
    const UniformBufferDesc& getDesc() const { return m_desc; }

protected:
    [[nodiscard]] bool allocateStorage();

private:
    GLuint m_rendererID = 0;
    UniformBufferDesc m_desc;
    std::string m_name;
};

} // namespace AnimationAPP
