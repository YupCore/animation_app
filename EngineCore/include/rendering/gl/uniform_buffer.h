#pragma once

#include "core/gl_includes.h"
#include "rendering/gl/resource_restore_policy.h"
#include "rendering/gl/gl_render_device.h"
#include "platform/log.h"

#include <algorithm>
#include <cstring>
#include <string>
#include <type_traits>
#include <utility>

namespace AnimationAPP {

struct UniformBufferDesc {
    size_t size = 0;
    GLenum usage = GL_DYNAMIC_DRAW;
    GpuResourceRestorePolicy restore_policy = GpuResourceRestorePolicy::CpuPayload;

    [[nodiscard]] bool isValid() const
    {
        return size > 0;
    }
};

namespace detail {
    template<typename T, typename = void>
    struct has_equality_operator : std::false_type {};

    template<typename T>
    struct has_equality_operator<T, std::void_t<decltype(std::declval<T>() == std::declval<T>())>>
        : std::true_type {};
}

template<typename T>
class UniformBuffer {
    static_assert(
        std::is_trivially_copyable_v<T>,
        "UniformBuffer requires a trivially copyable std140-compatible layout");

public:
    explicit UniformBuffer(GLenum usage = GL_DYNAMIC_DRAW)
        : m_desc{sizeof(T), usage}
    {
        std::memset(&m_cached, 0, sizeof(T));
        if (allocateStorage()) {
            forceUpdate(m_cached);
        }
    }

    ~UniformBuffer()
    {
        destroy();
    }

    UniformBuffer(const UniformBuffer&) = delete;
    UniformBuffer& operator=(const UniformBuffer&) = delete;

    UniformBuffer(UniformBuffer&& other) noexcept
        : m_rendererID(std::exchange(other.m_rendererID, 0))
        , m_desc(other.m_desc)
        , m_name(std::move(other.m_name))
        , m_cached(other.m_cached)
        , m_cacheValid(other.m_cacheValid)
    {
        other.m_desc = UniformBufferDesc{};
        other.m_cacheValid = false;
    }

    UniformBuffer& operator=(UniformBuffer&& other) noexcept
    {
        if (this != &other) {
            destroy();
            m_rendererID = std::exchange(other.m_rendererID, 0);
            m_desc = other.m_desc;
            m_name = std::move(other.m_name);
            m_cached = other.m_cached;
            m_cacheValid = other.m_cacheValid;
            other.m_desc = UniformBufferDesc{};
            other.m_cacheValid = false;
        }
        return *this;
    }

    [[nodiscard]] bool recreate()
    {
        if (!allocateStorage()) {
            return false;
        }
        forceUpdate(m_cached);
        return true;
    }

    void destroy()
    {
        if (m_rendererID != 0) {
            glDeleteBuffers(1, &m_rendererID);
            m_rendererID = 0;
        }
    }

    [[nodiscard]] bool isValid() const { return m_rendererID != 0; }

    void setName(const std::string& name)
    {
        m_name = name;
        if (m_rendererID != 0) {
            GlRenderDevice::labelObject(GL_BUFFER, m_rendererID, m_name.c_str());
        }
    }

    void bindBase(GLuint bindingPoint) const
    {
        if (isValid()) {
            glBindBufferBase(GL_UNIFORM_BUFFER, bindingPoint, m_rendererID);
        }
    }

    void bind() const
    {
        if (isValid()) {
            glBindBuffer(GL_UNIFORM_BUFFER, m_rendererID);
        }
    }

    void unbind() const
    {
        glBindBuffer(GL_UNIFORM_BUFFER, 0);
    }

    void update(const T& newData)
    {
        if (!m_cacheValid) {
            forceUpdate(newData);
            return;
        }

        if constexpr (detail::has_equality_operator<T>::value) {
            if (newData == m_cached) {
                return;
            }
        }

        const unsigned char* newBytes = reinterpret_cast<const unsigned char*>(&newData);
        const unsigned char* oldBytes = reinterpret_cast<const unsigned char*>(&m_cached);

        size_t minDirty = sizeof(T);
        size_t maxDirty = 0;

        for (size_t i = 0; i < sizeof(T); ++i) {
            if (newBytes[i] != oldBytes[i]) {
                minDirty = (std::min)(minDirty, i);
                maxDirty = (std::max)(maxDirty, i + 1);
            }
        }

        if (maxDirty > minDirty) {
            updateBytes(newBytes + minDirty, maxDirty - minDirty, minDirty);
        }

        m_cached = newData;
        m_cacheValid = true;
    }

    const T& getCached() const { return m_cached; }

    void forceUpdate(const T& newData)
    {
        updateBytes(&newData, sizeof(T), 0);
        m_cached = newData;
        m_cacheValid = true;
    }

    void resetCache()
    {
        m_cacheValid = false;
    }

    GLuint getID() const { return m_rendererID; }
    const UniformBufferDesc& getDesc() const { return m_desc; }
    GpuResourceRestorePolicy getRestorePolicy() const { return m_desc.restore_policy; }
    std::size_t cpuMirrorBytes() const { return sizeof(T); }

private:
    [[nodiscard]] bool allocateStorage()
    {
        if (!m_desc.isValid()) {
            ENGINE_LOG("UniformBuffer::allocateStorage - Invalid descriptor [%s]", m_name.c_str());
            return false;
        }

        if (m_rendererID != 0) {
            destroy();
        }

        glGenBuffers(1, &m_rendererID);
        if (m_rendererID == 0) {
            ENGINE_LOG("UniformBuffer::allocateStorage - Failed to generate UBO [%s]", m_name.c_str());
            return false;
        }

        glBindBuffer(GL_UNIFORM_BUFFER, m_rendererID);
        glBufferData(GL_UNIFORM_BUFFER, m_desc.size, nullptr, m_desc.usage);
        if (!m_name.empty()) {
            GlRenderDevice::labelObject(GL_BUFFER, m_rendererID, m_name.c_str());
        }
        glBindBuffer(GL_UNIFORM_BUFFER, 0);

        return true;
    }

    void updateBytes(const void* data, size_t size, size_t offset)
    {
        if (!isValid()) {
            return;
        }

        if (offset + size > m_desc.size) {
            ENGINE_LOG("UniformBuffer::updateBytes - Update range out of bounds");
            return;
        }

        glBindBuffer(GL_UNIFORM_BUFFER, m_rendererID);
        glBufferSubData(GL_UNIFORM_BUFFER, offset, size, data);
        glBindBuffer(GL_UNIFORM_BUFFER, 0);
    }

    GLuint m_rendererID = 0;
    UniformBufferDesc m_desc;
    std::string m_name;
    T m_cached{};
    bool m_cacheValid = false;
};

} // namespace AnimationAPP
