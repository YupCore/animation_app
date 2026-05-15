#include "rendering/gl/mesh.h"
#include <cstring>
#include "platform/log.h"

namespace AnimationAPP {

Mesh::Mesh()
{
    recreate();
}

Mesh::~Mesh()
{
    destroy();
}

bool Mesh::recreate()
{
    if (m_vao != 0) {
        destroy();
    }

    glGenVertexArrays(1, &m_vao);
    if (m_vao == 0) {
        return false;
    }

    glBindVertexArray(m_vao);

    if (m_vboConfig.active) {
        glGenBuffers(1, &m_vbo);
        if (m_vbo == 0) {
            glBindVertexArray(0);
            return false;
        }
        glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
        glBufferData(GL_ARRAY_BUFFER, m_vboConfig.size, nullptr, m_vboConfig.usage);
        applyLayout(m_vboConfig.layout);
    }

    if (m_instanceConfig.active) {
        glGenBuffers(1, &m_instanceVbo);
        if (m_instanceVbo == 0) {
            glBindVertexArray(0);
            return false;
        }
        glBindBuffer(GL_ARRAY_BUFFER, m_instanceVbo);
        glBufferData(
            GL_ARRAY_BUFFER,
            m_instanceConfig.size,
            nullptr,
            m_instanceConfig.usage);
        applyLayout(m_instanceConfig.layout);
    }

    if (m_eboConfig.active) {
        glGenBuffers(1, &m_ebo);
        if (m_ebo == 0) {
            glBindVertexArray(0);
            return false;
        }
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_ebo);
        glBufferData(
            GL_ELEMENT_ARRAY_BUFFER,
            m_eboConfig.size,
            nullptr,
            m_eboConfig.usage);
    }

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    return true;
}

void Mesh::destroy()
{
    if (m_instanceVbo != 0) glDeleteBuffers(1, &m_instanceVbo);
    if (m_ebo != 0) glDeleteBuffers(1, &m_ebo);
    if (m_vbo != 0) glDeleteBuffers(1, &m_vbo);
    if (m_vao != 0) glDeleteVertexArrays(1, &m_vao);

    m_instanceVbo = 0;
    m_ebo = 0;
    m_vbo = 0;
    m_vao = 0;
}

void Mesh::bind() const
{
    if (isValid()) glBindVertexArray(m_vao);
}

void Mesh::applyLayout(const std::vector<VertexAttribute>& layout)
{
    for (const auto& attr : layout) {
        glEnableVertexAttribArray(attr.index);
        // Polezno
        bool isIntegerType = (attr.type == GL_UNSIGNED_INT || 
                              attr.type == GL_INT ||
                              attr.type == GL_UNSIGNED_SHORT ||
                              attr.type == GL_SHORT) && 
                             attr.normalized == GL_FALSE;
        
        if (isIntegerType) {
            glVertexAttribIPointer(attr.index, attr.size, attr.type, attr.stride, attr.pointer);
        } else {
            glVertexAttribPointer(attr.index, attr.size, attr.type, attr.normalized, attr.stride, attr.pointer);
        }
        
        glVertexAttribDivisor(attr.index, attr.divisor);
    }
}

void Mesh::setVertexData(const void* data, size_t size, const std::vector<VertexAttribute>& layout, GLenum usage)
{
    if (!isValid()) return;

    if (m_vbo == 0) glGenBuffers(1, &m_vbo);

    glBindVertexArray(m_vao);
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    glBufferData(GL_ARRAY_BUFFER, size, data, usage);

    applyLayout(layout);
    
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    m_vboConfig.layout = layout;
    m_vboConfig.usage = usage;
    m_vboConfig.size = size;
    m_vboConfig.active = true;
}

void Mesh::setIndexData(const void* data, GLsizei count, GLenum type, GLenum usage)
{
    if (!isValid()) return;

    if (m_ebo == 0) glGenBuffers(1, &m_ebo);

    m_indexCount = count;
    m_indexType = type;

    // Calculate bytes per index based on type
    size_t bytesPerIndex = (type == GL_UNSIGNED_INT) ? 4 : (type == GL_UNSIGNED_SHORT) ? 2 : 1;
    size_t bufferSize = count * bytesPerIndex;

    glBindVertexArray(m_vao);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, bufferSize, data, usage);

    glBindVertexArray(0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    
    m_eboConfig.usage = usage;
    m_eboConfig.active = true;
    m_eboConfig.size = bufferSize;
}

void Mesh::setInstanceData(const void* data, size_t size, const std::vector<VertexAttribute>& layout, GLenum usage)
{
    if (!isValid()) return;

    if (m_instanceVbo == 0) glGenBuffers(1, &m_instanceVbo);

    glBindVertexArray(m_vao);
    glBindBuffer(GL_ARRAY_BUFFER, m_instanceVbo);
    glBufferData(GL_ARRAY_BUFFER, size, data, usage);

    applyLayout(layout);

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    m_instanceConfig.layout = layout;
    m_instanceConfig.usage = usage;
    m_instanceConfig.size = size;
    m_instanceConfig.active = true;

}

void Mesh::updateInstanceData(const void* data, size_t size)
{
    if (!isValid() || m_instanceVbo == 0) return;

    glBindBuffer(GL_ARRAY_BUFFER, m_instanceVbo);
    ensureInstanceBufferCapacity(size);
    if (size > 0) {
        glBufferSubData(GL_ARRAY_BUFFER, 0, size, data);
    }
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void Mesh::ensureInstanceBufferCapacity(size_t size)
{
    if (size <= m_instanceConfig.size) {
        return;
    }

    size_t newSize = m_instanceConfig.size > 0 ? m_instanceConfig.size : 1024;
    while (newSize < size) {
        newSize *= 2;
    }

    glBufferData(GL_ARRAY_BUFFER, newSize, nullptr, m_instanceConfig.usage);
    m_instanceConfig.size = newSize;
}

void Mesh::draw(GLenum primitiveType, GLsizei vertexCount)
{
    if (!isValid()) return;

    glBindVertexArray(m_vao);
    if (m_ebo != 0 && m_indexCount > 0) {
        glDrawElements(primitiveType, m_indexCount, m_indexType, nullptr);
    } else {
        glDrawArrays(primitiveType, 0, vertexCount);
    }
    glBindVertexArray(0);
}

void Mesh::drawInstanced(GLenum primitiveType, GLsizei vertexCount, GLsizei instanceCount)
{
    if (!isValid()) return;

    glBindVertexArray(m_vao);
    if (m_ebo != 0 && m_indexCount > 0) {
        glDrawElementsInstanced(primitiveType, m_indexCount, m_indexType, nullptr, instanceCount);
    } else {
        glDrawArraysInstanced(primitiveType, 0, vertexCount, instanceCount);
    }
    glBindVertexArray(0);
}

} // namespace AnimationAPP
