#pragma once

#include "gl_resource.h"
#include <vector>
#include <memory>

namespace AnimationAPP {

/**
 * @brief Represents a vertex attribute layout
 */
struct VertexAttribute {
    GLuint index;
    GLint size;
    GLenum type;
    GLboolean normalized;
    GLsizei stride;
    const void* pointer;
    GLuint divisor; // 0 for per-vertex, 1 for per-instance
};

/**
 * @brief Wrapper for VAO, VBO, and EBO
 * 
 * Manages geometry and instancing data.
 * Inherits from IGLResource for automatic recreation on context loss.
 */
class Mesh : public IGLResource, public std::enable_shared_from_this<Mesh> {
public:
    Mesh();
    ~Mesh() override;

    // IGLResource implementation
    bool recreate() override;
    void destroy() override;
    bool isValid() const override { return m_vao != 0; }
    ResourceType getResourceType() const override { return ResourceType::VertexArray; }
    std::string getResourceName() const override { return m_name; }

    void setName(const std::string& name) { m_name = name; }

    /**
     * @brief Bind the VAO
     */
    void bind() const;

    /**
     * @brief Set vertex data (VBO)
     * @param data Pointer to data
     * @param size Size in bytes
     * @param layout List of attributes
     * @param usage GL usage hint
     */
    void setVertexData(const void* data, size_t size, const std::vector<VertexAttribute>& layout, GLenum usage = GL_STATIC_DRAW);

    /**
     * @brief Set index data (EBO)
     * @param data Pointer to data
     * @param count Number of indices
     * @param type Index type (GL_UNSIGNED_INT, etc.)
     * @param usage GL usage hint
     */
    void setIndexData(const void* data, GLsizei count, GLenum type = GL_UNSIGNED_INT, GLenum usage = GL_STATIC_DRAW);

    /**
     * @brief Set instance data (Instanced VBO)
     * @param data Pointer to data
     * @param size Size in bytes
     * @param layout List of attributes (divisor should be 1)
     * @param usage GL usage hint
     */
    void setInstanceData(const void* data, size_t size, const std::vector<VertexAttribute>& layout, GLenum usage = GL_DYNAMIC_DRAW);

    /**
     * @brief Update instance data without re-specifying layout
     */
    void updateInstanceData(const void* data, size_t size);

    /**
     * @brief Draw the mesh
     * @param primitiveType (GL_TRIANGLES, etc.)
     * @param vertexCount typically useless if indexed, used if not indexed
     */
    void draw(GLenum primitiveType = GL_TRIANGLES, GLsizei vertexCount = 0);

    /**
     * @brief Draw instanced
     * @param primitiveType (GL_TRIANGLE_STRIP, etc.)
     * @param vertexCount Vertices per instance (if not indexed) or ignored if indexed
     * @param instanceCount Number of instances
     */
    void drawInstanced(GLenum primitiveType, GLsizei vertexCount, GLsizei instanceCount);

private:
    GLuint m_vao = 0;
    GLuint m_vbo = 0;
    GLuint m_ebo = 0;
    GLuint m_instanceVbo = 0;

    GLsizei m_indexCount = 0;
    GLenum m_indexType = GL_UNSIGNED_INT;

    std::string m_name;
    bool m_registered = false;  // Tracks if auto-registered with GLResourceManager

    // Buffer configuration for potential recreation
    struct BufferConfig {
        std::vector<VertexAttribute> layout;
        GLenum usage = GL_STATIC_DRAW;
        size_t size = 0;
        bool active = false;
    };

    BufferConfig m_vboConfig;
    BufferConfig m_eboConfig; // No layout for EBO
    BufferConfig m_instanceConfig;

    void applyLayout(const std::vector<VertexAttribute>& layout);
    void ensureInstanceBufferCapacity(size_t size);
};

} // namespace AnimationAPP
