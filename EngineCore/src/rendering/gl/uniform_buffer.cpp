#include "rendering/gl/uniform_buffer.h"
#include "platform/log.h"
#include "rendering/render_debug.h"

#include <utility>

namespace AnimationAPP {

UniformBufferObject::UniformBufferObject(size_t size, GLenum usage)
    : UniformBufferObject(UniformBufferDesc{size, usage})
{
}

UniformBufferObject::UniformBufferObject(const UniformBufferDesc& desc)
    : m_desc(desc)
{
    const bool allocated = allocateStorage();
    (void)allocated;
}

UniformBufferObject::~UniformBufferObject()
{
    destroy();
}

UniformBufferObject::UniformBufferObject(UniformBufferObject&& other) noexcept
    : m_rendererID(std::exchange(other.m_rendererID, 0))
    , m_desc(other.m_desc)
    , m_name(std::move(other.m_name))
{
    other.m_desc = UniformBufferDesc{};
}

UniformBufferObject& UniformBufferObject::operator=(UniformBufferObject&& other) noexcept
{
    if (this != &other) {
        destroy();
        m_rendererID = std::exchange(other.m_rendererID, 0);
        m_desc = other.m_desc;
        m_name = std::move(other.m_name);
        other.m_desc = UniformBufferDesc{};
    }
    return *this;
}

bool UniformBufferObject::recreate()
{
    ENGINE_LOG(
        "UniformBufferObject::recreate - Base UBO does not own CPU payload and cannot restore [%s]",
        m_name.c_str());
    return false;
}

bool UniformBufferObject::allocateStorage()
{
    if (!m_desc.isValid()) {
        ENGINE_LOG("UniformBufferObject::recreate - Invalid descriptor [%s]", m_name.c_str());
        return false;
    }

    if (m_rendererID != 0) {
        destroy();
    }

    glGenBuffers(1, &m_rendererID);
    if (m_rendererID == 0) {
        ENGINE_LOG("UniformBufferObject::recreate - Failed to generate UBO [%s]", m_name.c_str());
        return false;
    }
    glBindBuffer(GL_UNIFORM_BUFFER, m_rendererID);
    glBufferData(GL_UNIFORM_BUFFER, m_desc.size, nullptr, m_desc.usage);
    if (!m_name.empty()) {
        render_debug_label_gl_object(GL_BUFFER, m_rendererID, m_name.c_str());
    }
    glBindBuffer(GL_UNIFORM_BUFFER, 0);

    return m_rendererID != 0;
}

void UniformBufferObject::setName(const std::string& name)
{
    m_name = name;
    if (m_rendererID != 0) {
        render_debug_label_gl_object(GL_BUFFER, m_rendererID, m_name.c_str());
    }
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

    if (offset + size > m_desc.size) {
        ENGINE_LOG("UniformBufferObject::update - Error: Update range out of bounds");
        return;
    }

    glBindBuffer(GL_UNIFORM_BUFFER, m_rendererID);
    glBufferSubData(GL_UNIFORM_BUFFER, offset, size, data);
    glBindBuffer(GL_UNIFORM_BUFFER, 0);
}

} // namespace AnimationAPP
