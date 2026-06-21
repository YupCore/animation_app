#include "gpu/mesh.h"
#include <algorithm>
#include <cstring>
#include <utility>
#include <cstdint>
#include "common/log.h"
#include "gpu/gl_helpers.h"
#include "rendering/render_debug.h"

namespace AnimationAPP {

namespace {

void log_large_mesh_cpu_mirror(
    const std::string& name,
    GpuResourceRestorePolicy policy,
    std::size_t bytes)
{
    if (bytes > kLargeCpuMirrorWarningBytes &&
        policy != GpuResourceRestorePolicy::PlatformBackup) {
        ENGINE_LOG(
            "Mesh - CPU mirror for %s is large (%zu bytes, policy=%s)",
            name.c_str(),
            bytes,
            restore_policy_name(policy));
    }
}

std::size_t minimum_instance_storage_size(
    std::size_t requested_size,
    const std::vector<VertexAttribute>& layout)
{
    if (requested_size > 0) {
        return requested_size;
    }
    GLsizei stride = 0;
    for (const VertexAttribute& attr : layout) {
        if (attr.divisor != 0) {
            stride = std::max(stride, attr.stride);
        }
    }
    return stride > 0 ? static_cast<std::size_t>(stride) : 1u;
}

} // namespace

Mesh::Mesh()
{
    recreate();
}

Mesh::~Mesh()
{
    destroy();
}

Mesh::Mesh(Mesh&& other) noexcept
    : m_vao(std::exchange(other.m_vao, 0))
    , m_vbo(std::exchange(other.m_vbo, 0))
    , m_ebo(std::exchange(other.m_ebo, 0))
    , m_instanceVbo(std::exchange(other.m_instanceVbo, 0))
    , m_name(std::move(other.m_name))
    , m_desc(std::move(other.m_desc))
    , m_vertexBackupData(std::move(other.m_vertexBackupData))
    , m_indexBackupData(std::move(other.m_indexBackupData))
    , m_instanceBackupData(std::move(other.m_instanceBackupData))
    , m_instanceRingWriteOffset(std::exchange(other.m_instanceRingWriteOffset, 0))
    , m_instanceLastUploadOffset(std::exchange(other.m_instanceLastUploadOffset, 0))
    , m_instanceRingAlignment(other.m_instanceRingAlignment)
{
}

Mesh& Mesh::operator=(Mesh&& other) noexcept
{
    if (this != &other) {
        destroy();

        m_vao = std::exchange(other.m_vao, 0);
        m_vbo = std::exchange(other.m_vbo, 0);
        m_ebo = std::exchange(other.m_ebo, 0);
        m_instanceVbo = std::exchange(other.m_instanceVbo, 0);
        m_name = std::move(other.m_name);
        m_desc = std::move(other.m_desc);
        m_vertexBackupData = std::move(other.m_vertexBackupData);
        m_indexBackupData = std::move(other.m_indexBackupData);
        m_instanceBackupData = std::move(other.m_instanceBackupData);
        m_instanceRingWriteOffset = std::exchange(other.m_instanceRingWriteOffset, 0);
        m_instanceLastUploadOffset = std::exchange(other.m_instanceLastUploadOffset, 0);
        m_instanceRingAlignment = other.m_instanceRingAlignment;
    }
    return *this;
}

bool Mesh::recreate()
{
    if (m_vao != 0) {
        destroy();
    }

    glGenVertexArrays(1, &m_vao);
    if (m_vao == 0) {
        ENGINE_LOG("Mesh::recreate - failed to generate VAO for %s", m_name.c_str());
        return false;
    }
    if (!m_name.empty()) {
        GlHelpers::labelObject(GL_VERTEX_ARRAY, m_vao, m_name.c_str());
    }

    glBindVertexArray(m_vao);

    if (m_desc.vertex.isActive()) {
        glGenBuffers(1, &m_vbo);
        if (m_vbo == 0) {
            ENGINE_LOG("Mesh::recreate - failed to generate VBO for %s", m_name.c_str());
            glBindVertexArray(0);
            destroy();
            return false;
        }
        {
            const ScopedBufferBinding array_buffer(GL_ARRAY_BUFFER, m_vbo);
            glBufferData(
                GL_ARRAY_BUFFER,
                m_desc.vertex.size,
                restore_policy_keeps_cpu_payload(m_desc.restore_policy) && !m_vertexBackupData.empty()
                    ? m_vertexBackupData.data()
                    : nullptr,
                m_desc.vertex.usage);
            applyLayout(m_desc.vertex.layout);
        }
        if (!m_name.empty()) {
            const std::string label = m_name + ".vbo";
            GlHelpers::labelObject(GL_BUFFER, m_vbo, label.c_str());
        }
    }

    if (m_desc.instance.isActive()) {
        glGenBuffers(1, &m_instanceVbo);
        if (m_instanceVbo == 0) {
            ENGINE_LOG("Mesh::recreate - failed to generate instance VBO for %s", m_name.c_str());
            glBindVertexArray(0);
            destroy();
            return false;
        }
        {
            const ScopedBufferBinding array_buffer(GL_ARRAY_BUFFER, m_instanceVbo);
            glBufferData(
                GL_ARRAY_BUFFER,
                m_desc.instance.size,
                nullptr,
                m_desc.instance.usage);
            if (restore_policy_keeps_cpu_payload(m_desc.restore_policy) && !m_instanceBackupData.empty()) {
                glBufferSubData(
                    GL_ARRAY_BUFFER,
                    0,
                    static_cast<GLsizeiptr>(m_instanceBackupData.size()),
                    m_instanceBackupData.data());
            }
            applyLayout(m_desc.instance.layout);
        }
        if (!m_name.empty()) {
            const std::string label = m_name + ".instances";
            GlHelpers::labelObject(GL_BUFFER, m_instanceVbo, label.c_str());
        }
        m_instanceLastUploadOffset = 0;
        m_instanceRingWriteOffset = restore_policy_keeps_cpu_payload(m_desc.restore_policy)
            ? alignInstanceUploadSize(m_instanceBackupData.size())
            : 0;
    }

    if (m_desc.index.isActive()) {
        glGenBuffers(1, &m_ebo);
        if (m_ebo == 0) {
            ENGINE_LOG("Mesh::recreate - failed to generate EBO for %s", m_name.c_str());
            glBindVertexArray(0);
            destroy();
            return false;
        }
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_ebo);
        glBufferData(
            GL_ELEMENT_ARRAY_BUFFER,
            m_desc.index.size,
            restore_policy_keeps_cpu_payload(m_desc.restore_policy) && !m_indexBackupData.empty()
                ? m_indexBackupData.data()
                : nullptr,
            m_desc.index.usage);
        if (!m_name.empty()) {
            const std::string label = m_name + ".ebo";
            GlHelpers::labelObject(GL_BUFFER, m_ebo, label.c_str());
        }
    }

    glBindVertexArray(0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    return true;
}

void Mesh::setRestorePolicy(GpuResourceRestorePolicy policy)
{
    m_desc.restore_policy = policy;
    if (!restore_policy_keeps_cpu_payload(m_desc.restore_policy)) {
        m_vertexBackupData.clear();
        m_indexBackupData.clear();
        m_instanceBackupData.clear();
    }
}

void Mesh::setName(const std::string& name)
{
    m_name = name;
    if (m_vao != 0) {
        GlHelpers::labelObject(GL_VERTEX_ARRAY, m_vao, m_name.c_str());
    }
    if (m_vbo != 0) {
        const std::string label = m_name + ".vbo";
        GlHelpers::labelObject(GL_BUFFER, m_vbo, label.c_str());
    }
    if (m_instanceVbo != 0) {
        const std::string label = m_name + ".instances";
        GlHelpers::labelObject(GL_BUFFER, m_instanceVbo, label.c_str());
    }
    if (m_ebo != 0) {
        const std::string label = m_name + ".ebo";
        GlHelpers::labelObject(GL_BUFFER, m_ebo, label.c_str());
    }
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

void Mesh::applyLayout(const std::vector<VertexAttribute>& layout, std::size_t base_offset)
{
    for (const auto& attr : layout) {
        glEnableVertexAttribArray(attr.index);
        const std::uintptr_t attr_offset =
            reinterpret_cast<std::uintptr_t>(attr.pointer) + base_offset;
        const void* pointer = reinterpret_cast<const void*>(attr_offset);
        // Polezno
        bool isIntegerType = (attr.type == GL_UNSIGNED_INT || 
                              attr.type == GL_INT ||
                              attr.type == GL_UNSIGNED_SHORT ||
                              attr.type == GL_SHORT) && 
                             attr.normalized == GL_FALSE;
        
        if (isIntegerType) {
            glVertexAttribIPointer(attr.index, attr.size, attr.type, attr.stride, pointer);
        } else {
            glVertexAttribPointer(attr.index, attr.size, attr.type, attr.normalized, attr.stride, pointer);
        }
        
        glVertexAttribDivisor(attr.index, attr.divisor);
    }
}

void Mesh::setVertexData(const void* data, size_t size, const std::vector<VertexAttribute>& layout, GLenum usage)
{
    if (!isValid()) return;

    if (m_vbo == 0) {
        glGenBuffers(1, &m_vbo);
    }

    glBindVertexArray(m_vao);
    {
        const ScopedBufferBinding array_buffer(GL_ARRAY_BUFFER, m_vbo);
        glBufferData(GL_ARRAY_BUFFER, size, data, usage);
        if (!m_name.empty()) {
            const std::string label = m_name + ".vbo";
            GlHelpers::labelObject(GL_BUFFER, m_vbo, label.c_str());
        }

        applyLayout(layout);
    }
    glBindVertexArray(0);

    m_desc.vertex.layout = layout;
    m_desc.vertex.usage = usage;
    m_desc.vertex.size = size;
    m_vertexBackupData.clear();
    if (restore_policy_keeps_cpu_payload(m_desc.restore_policy) && data && size > 0) {
        const auto* bytes = static_cast<const unsigned char*>(data);
        m_vertexBackupData.assign(bytes, bytes + size);
        log_large_mesh_cpu_mirror(m_name, m_desc.restore_policy, cpuMirrorBytes());
    }
}

void Mesh::setIndexData(const void* data, GLsizei count, GLenum type, GLenum usage)
{
    if (!isValid()) return;

    if (m_ebo == 0) {
        glGenBuffers(1, &m_ebo);
    }

    m_desc.index.count = count;
    m_desc.index.type = type;

    // Calculate bytes per index based on type
    size_t bytesPerIndex = (type == GL_UNSIGNED_INT) ? 4 : (type == GL_UNSIGNED_SHORT) ? 2 : 1;
    size_t bufferSize = count * bytesPerIndex;

    glBindVertexArray(m_vao);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, bufferSize, data, usage);
    if (!m_name.empty()) {
        const std::string label = m_name + ".ebo";
        GlHelpers::labelObject(GL_BUFFER, m_ebo, label.c_str());
    }

    glBindVertexArray(0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    
    m_desc.index.usage = usage;
    m_desc.index.size = bufferSize;
    m_indexBackupData.clear();
    if (restore_policy_keeps_cpu_payload(m_desc.restore_policy) && data && bufferSize > 0) {
        const auto* bytes = static_cast<const unsigned char*>(data);
        m_indexBackupData.assign(bytes, bytes + bufferSize);
        log_large_mesh_cpu_mirror(m_name, m_desc.restore_policy, cpuMirrorBytes());
    }
}

void Mesh::setInstanceData(const void* data, size_t size, const std::vector<VertexAttribute>& layout, GLenum usage)
{
    if (!isValid()) return;

    if (render_debug_enabled()) {
        ENGINE_LOG(
            "[render.debug] Mesh::setInstanceData begin name=%s vao=%u instance_vbo=%u "
            "size=%zu layout=%zu usage=0x%x data=%p",
            m_name.c_str(),
            m_vao,
            m_instanceVbo,
            size,
            layout.size(),
            usage,
            data);
        render_debug_log_gl_errors("Mesh::setInstanceData begin");
    }

    if (m_instanceVbo == 0) {
        glGenBuffers(1, &m_instanceVbo);
    }

    glBindVertexArray(m_vao);
    {
        const ScopedBufferBinding array_buffer(GL_ARRAY_BUFFER, m_instanceVbo);
        const std::size_t storage_size =
            minimum_instance_storage_size(size, layout);
        glBufferData(
            GL_ARRAY_BUFFER,
            static_cast<GLsizeiptr>(storage_size),
            size > 0 ? data : nullptr,
            usage);
        if (render_debug_enabled()) {
            ENGINE_LOG(
                "[render.debug] Mesh::setInstanceData after glBufferData name=%s instance_vbo=%u upload_size=%zu storage_size=%zu",
                m_name.c_str(),
                m_instanceVbo,
                size,
                storage_size);
            render_debug_log_gl_errors("Mesh::setInstanceData after glBufferData");
        }
        if (!m_name.empty()) {
            const std::string label = m_name + ".instances";
            GlHelpers::labelObject(GL_BUFFER, m_instanceVbo, label.c_str());
        }

        applyLayout(layout);
    }

    glBindVertexArray(0);
    if (render_debug_enabled()) {
        render_debug_log_gl_errors("Mesh::setInstanceData after layout/unbind");
    }

    m_desc.instance.layout = layout;
    m_desc.instance.usage = usage;
    m_desc.instance.size = minimum_instance_storage_size(size, layout);
    m_instanceRingWriteOffset = 0;
    m_instanceLastUploadOffset = 0;
    m_instanceBackupData.clear();
    if (restore_policy_keeps_cpu_payload(m_desc.restore_policy  ) && data && size > 0) {
        const auto* bytes = static_cast<const unsigned char*>(data);
        m_instanceBackupData.assign(bytes, bytes + size);
        log_large_mesh_cpu_mirror(m_name, m_desc.restore_policy, cpuMirrorBytes());
    }

}

void Mesh::updateInstanceData(const void* data, size_t size)
{
    if (!isValid() || m_instanceVbo == 0) return;

    const std::size_t aligned_upload = alignInstanceUploadSize(size);
    const std::size_t needed_capacity =
        std::max<std::size_t>(m_desc.instance.size, aligned_upload * kInstanceRingSegments);

    const ScopedBufferBinding array_buffer(GL_ARRAY_BUFFER, m_instanceVbo);
    if (render_debug_enabled()) {
        ENGINE_LOG(
            "[render.debug] Mesh::updateInstanceData begin name=%s vao=%u instance_vbo=%u "
            "size=%zu aligned=%zu desc_size=%zu needed=%zu write_offset=%zu data=%p",
            m_name.c_str(),
            m_vao,
            m_instanceVbo,
            size,
            aligned_upload,
            m_desc.instance.size,
            needed_capacity,
            m_instanceRingWriteOffset,
            data);
        render_debug_log_gl_errors("Mesh::updateInstanceData after bind");
    }
    ensureInstanceBufferCapacity(needed_capacity);
    if (render_debug_enabled()) {
        ENGINE_LOG(
            "[render.debug] Mesh::updateInstanceData after ensure capacity name=%s desc_size=%zu write_offset=%zu",
            m_name.c_str(),
            m_desc.instance.size,
            m_instanceRingWriteOffset);
        render_debug_log_gl_errors("Mesh::updateInstanceData after ensure capacity");
    }
    if (aligned_upload > 0 && m_instanceRingWriteOffset + aligned_upload > m_desc.instance.size) {
        m_instanceRingWriteOffset = 0;
    }

    if (size > 0 && data) {
        if (restore_policy_keeps_cpu_payload(m_desc.restore_policy)) {
            const auto* bytes = static_cast<const unsigned char*>(data);
            m_instanceBackupData.assign(bytes, bytes + size);
            log_large_mesh_cpu_mirror(m_name, m_desc.restore_policy, cpuMirrorBytes());
        }

        GLbitfield map_flags = GL_MAP_WRITE_BIT;
#ifdef GL_MAP_INVALIDATE_RANGE_BIT
        map_flags |= GL_MAP_INVALIDATE_RANGE_BIT;
#endif
#ifdef GL_MAP_UNSYNCHRONIZED_BIT
        map_flags |= GL_MAP_UNSYNCHRONIZED_BIT;
#endif
        void* mapped = glMapBufferRange(
            GL_ARRAY_BUFFER,
            static_cast<GLintptr>(m_instanceRingWriteOffset),
            static_cast<GLsizeiptr>(size),
            map_flags);
        if (render_debug_enabled()) {
            ENGINE_LOG(
                "[render.debug] Mesh::updateInstanceData glMapBufferRange name=%s mapped=%p "
                "offset=%zu size=%zu flags=0x%x capacity=%zu",
                m_name.c_str(),
                mapped,
                m_instanceRingWriteOffset,
                size,
                static_cast<unsigned>(map_flags),
                m_desc.instance.size);
            render_debug_log_gl_errors("Mesh::updateInstanceData after glMapBufferRange");
        }
        if (mapped) {
            std::memcpy(mapped, data, size);
            glUnmapBuffer(GL_ARRAY_BUFFER);
            if (render_debug_enabled()) {
                render_debug_log_gl_errors("Mesh::updateInstanceData after glUnmapBuffer");
            }
        } else {
            // Fallback when map fails on the driver.
            glBufferSubData(
                GL_ARRAY_BUFFER,
                static_cast<GLintptr>(m_instanceRingWriteOffset),
                static_cast<GLsizeiptr>(size),
                data);
            if (render_debug_enabled()) {
                render_debug_log_gl_errors("Mesh::updateInstanceData after glBufferSubData fallback");
            }
        }
    }

    if (m_instanceLastUploadOffset != m_instanceRingWriteOffset) {
        glBindVertexArray(m_vao);
        applyLayout(m_desc.instance.layout, m_instanceRingWriteOffset);
        glBindVertexArray(0);
        m_instanceLastUploadOffset = m_instanceRingWriteOffset;
        if (render_debug_enabled()) {
            render_debug_log_gl_errors("Mesh::updateInstanceData after layout rebase");
        }
    }
    m_instanceRingWriteOffset += aligned_upload;
}

std::size_t Mesh::alignInstanceUploadSize(std::size_t size) const
{
    if (size == 0) {
        return 0;
    }
    const std::size_t alignment = std::max<std::size_t>(1, m_instanceRingAlignment);
    return ((size + alignment - 1) / alignment) * alignment;
}

void Mesh::ensureInstanceBufferCapacity(size_t size)
{
    if (size <= m_desc.instance.size) {
        return;
    }

    size_t newSize = m_desc.instance.size > 0 ? m_desc.instance.size : 1024;
    while (newSize < size) {
        newSize *= 2;
    }

    glBufferData(GL_ARRAY_BUFFER, newSize, nullptr, m_desc.instance.usage);
    m_desc.instance.size = newSize;
    m_instanceLastUploadOffset = static_cast<std::size_t>(-1);
    if (render_debug_enabled()) {
        ENGINE_LOG(
            "[render.debug] Mesh::ensureInstanceBufferCapacity name=%s new_size=%zu usage=0x%x",
            m_name.c_str(),
            newSize,
            m_desc.instance.usage);
        render_debug_log_gl_errors("Mesh::ensureInstanceBufferCapacity after glBufferData");
    }
}

void Mesh::draw(GLenum primitiveType, GLsizei vertexCount)
{
    if (!isValid()) return;

    glBindVertexArray(m_vao);
    if (m_ebo != 0 && m_desc.index.count > 0) {
        glDrawElements(primitiveType, m_desc.index.count, m_desc.index.type, nullptr);
    } else {
        glDrawArrays(primitiveType, 0, vertexCount);
    }
    glBindVertexArray(0);
}

void Mesh::drawInstanced(GLenum primitiveType, GLsizei vertexCount, GLsizei instanceCount)
{
    if (!isValid()) return;

    if (render_debug_enabled()) {
        ENGINE_LOG(
            "[render.debug] Mesh::drawInstanced name=%s vao=%u instance_vbo=%u primitive=0x%x vertices=%d instances=%d last_offset=%zu",
            m_name.c_str(),
            m_vao,
            m_instanceVbo,
            primitiveType,
            vertexCount,
            instanceCount,
            m_instanceLastUploadOffset);
        render_debug_log_gl_errors("Mesh::drawInstanced before draw");
    }
    glBindVertexArray(m_vao);
    if (m_ebo != 0 && m_desc.index.count > 0) {
        glDrawElementsInstanced(
            primitiveType,
            m_desc.index.count,
            m_desc.index.type,
            nullptr,
            instanceCount);
    } else {
        glDrawArraysInstanced(primitiveType, 0, vertexCount, instanceCount);
    }
    if (render_debug_enabled()) {
        render_debug_log_gl_errors("Mesh::drawInstanced after draw");
    }
    glBindVertexArray(0);
}

std::size_t Mesh::cpuMirrorBytes() const
{
    return m_vertexBackupData.size() +
        m_indexBackupData.size() +
        m_instanceBackupData.size();
}

} // namespace AnimationAPP
