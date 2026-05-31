#pragma once

#include "core/gl_includes.h"
#include "rendering/gl/resource_restore_policy.h"
#include <cstddef>
#include <string>
#include <vector>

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

struct MeshVertexBufferDesc {
    std::vector<VertexAttribute> layout;
    size_t size = 0;
    GLenum usage = GL_STATIC_DRAW;

    [[nodiscard]] bool isActive() const
    {
        return !layout.empty() || size > 0;
    }
};

struct MeshIndexBufferDesc {
    size_t size = 0;
    GLsizei count = 0;
    GLenum type = GL_UNSIGNED_INT;
    GLenum usage = GL_STATIC_DRAW;

    [[nodiscard]] bool isActive() const
    {
        return size > 0;
    }
};

struct MeshInstanceBufferDesc {
    std::vector<VertexAttribute> layout;
    size_t size = 0;
    GLenum usage = GL_DYNAMIC_DRAW;

    [[nodiscard]] bool isActive() const
    {
        return !layout.empty() || size > 0;
    }
};

struct MeshDesc {
    MeshVertexBufferDesc vertex;
    MeshIndexBufferDesc index;
    MeshInstanceBufferDesc instance;
    GpuResourceRestorePolicy restore_policy = GpuResourceRestorePolicy::Rebuildable;
};

/**
 * @brief Wrapper for VAO, VBO, and EBO
 * 
 * Manages geometry and instancing data.
 */
class Mesh {
public:
    Mesh();
    ~Mesh();

    Mesh(const Mesh&) = delete;
    Mesh& operator=(const Mesh&) = delete;
    Mesh(Mesh&& other) noexcept;
    Mesh& operator=(Mesh&& other) noexcept;

    bool recreate();
    void destroy();
    bool isValid() const { return m_vao != 0; }

    void setName(const std::string& name);
    void setRestorePolicy(GpuResourceRestorePolicy policy);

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

    const MeshDesc& getDesc() const { return m_desc; }
    GpuResourceRestorePolicy getRestorePolicy() const { return m_desc.restore_policy; }
    std::size_t cpuMirrorBytes() const;

private:
    GLuint m_vao = 0;
    GLuint m_vbo = 0;
    GLuint m_ebo = 0;
    GLuint m_instanceVbo = 0;

    std::string m_name;
    MeshDesc m_desc;
    std::vector<unsigned char> m_vertexBackupData;
    std::vector<unsigned char> m_indexBackupData;
    std::vector<unsigned char> m_instanceBackupData;
    std::size_t m_instanceRingWriteOffset = 0;
    std::size_t m_instanceLastUploadOffset = 0;
    std::size_t m_instanceRingAlignment = 256;
    static constexpr std::size_t kInstanceRingSegments = 3;

    void applyLayout(const std::vector<VertexAttribute>& layout, std::size_t base_offset = 0);
    std::size_t alignInstanceUploadSize(std::size_t size) const;
    void ensureInstanceBufferCapacity(size_t size);
};

} // namespace AnimationAPP
