#include "rendering/gl/uniform_buffer.h"
#include "platform/log.h"

namespace AnimationAPP {

UniformBufferObject::UniformBufferObject(size_t size, GLenum usage)
    : m_size(size), m_usage(usage)
{
    recreate();
}

UniformBufferObject::~UniformBufferObject()
{
    destroy();
}

bool UniformBufferObject::recreate()
{
    if (m_rendererID != 0) {
        destroy();
    }

    glGenBuffers(1, &m_rendererID);
    glBindBuffer(GL_UNIFORM_BUFFER, m_rendererID);
    glBufferData(GL_UNIFORM_BUFFER, m_size, nullptr, m_usage);
    glBindBuffer(GL_UNIFORM_BUFFER, 0);

    return m_rendererID != 0;
}

void UniformBufferObject::destroy()
{
    if (m_rendererID != 0) {
        glDeleteBuffers(1, &m_rendererID);
        m_rendererID = 0;
    }
}

void UniformBufferObject::bindBase(GLuint bindingPoint) const
{
    if (isValid()) {
        glBindBufferBase(GL_UNIFORM_BUFFER, bindingPoint, m_rendererID);
    }
}

void UniformBufferObject::bind() const
{
    if (isValid()) {
        glBindBuffer(GL_UNIFORM_BUFFER, m_rendererID);
    }
}

void UniformBufferObject::unbind() const
{
    glBindBuffer(GL_UNIFORM_BUFFER, 0);
}

void UniformBufferObject::update(const void* data, size_t size, size_t offset)
{
    if (!isValid()) return;

    if (offset + size > m_size) {
        ENGINE_LOG("UniformBufferObject::update - Error: Update range out of bounds");
        return;
    }

    glBindBuffer(GL_UNIFORM_BUFFER, m_rendererID);
    glBufferSubData(GL_UNIFORM_BUFFER, offset, size, data);
    glBindBuffer(GL_UNIFORM_BUFFER, 0);
}

} // namespace AnimationAPP
