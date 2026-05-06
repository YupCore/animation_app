#pragma once

#include "rendering/gl/uniform_buffer.h"
#include <cstring>
#include <algorithm>
#include <type_traits>

namespace AnimationAPP {

namespace detail {
    // C++17-compatible check for operator==
    template<typename T, typename = void>
    struct has_equality_operator : std::false_type {};

    template<typename T>
    struct has_equality_operator<T, std::void_t<decltype(std::declval<T>() == std::declval<T>())>> 
        : std::true_type {};
}

/**
 * @brief Type-safe Uniform Buffer Object with automatic dirty range tracking
 * 
 * Template wrapper around UniformBufferObject that:
 * - Stores a cached copy of the struct
 * - Automatically computes minimal dirty byte range on update
 * - Works with any std140-compatible struct that has operator==
 * 
 * Usage:
 *   auto ubo = std::make_shared<TypedUniformBuffer<MyLayout>>();
 *   ubo->update(newData);  // Only uploads changed bytes
 */
template<typename T>
class TypedUniformBuffer : public UniformBufferObject {
    static_assert(std::is_trivially_copyable_v<T>, 
        "TypedUniformBuffer requires a trivially copyable type (std140 struct)");

public:
    TypedUniformBuffer() 
        : UniformBufferObject(sizeof(T)) 
    {
        std::memset(&m_cached, 0, sizeof(T));
        // Force update to initialize GPU memory with zeros.
        // Without this, the GPU buffer contains garbage (glBufferData with nullptr).
        // If our cached 0 matches the intended value (e.g. black color),
        // future updates might be skipped by dirty checking, leaving garbage on GPU.
        forceUpdate(m_cached);
    }

    bool recreate() override {
        if (!UniformBufferObject::recreate()) return false;
        // On valid recreation, the GPU memory is uninitialized (garbage).
        // We must push our cached state back to the GPU.
        forceUpdate(m_cached);
        return true;
    }

    /**
     * @brief Update the buffer with new data, uploading only changed bytes
     * 
     * Compares new data against cached copy byte-by-byte to find the
     * minimal contiguous dirty range. If nothing changed, returns early.
     * 
     * @param newData The new struct data to upload
     */
    void update(const T& newData) {
        // Fast path: if type has operator==, check for early exit
        if constexpr (detail::has_equality_operator<T>::value) {
            if (newData == m_cached) {
                return;  // Nothing changed
            }
        }

        // Compute dirty byte range by comparing memory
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
            // Upload only the dirty range
            UniformBufferObject::update(newBytes + minDirty, maxDirty - minDirty, minDirty);
        }

        // Update cache
        m_cached = newData;
    }

    /**
     * @brief Get the current cached data
     */
    const T& getCached() const { return m_cached; }

    /**
     * @brief Force a full update (bypasses dirty checking)
     */
    void forceUpdate(const T& newData) {
        UniformBufferObject::update(&newData, sizeof(T), 0);
        m_cached = newData;
    }

    /**
     * @brief Reset the cache (forces next update to upload everything)
     */
    void resetCache() {
        std::memset(&m_cached, 0, sizeof(T));
    }

private:
    T m_cached{};
};

} // namespace AnimationAPP
