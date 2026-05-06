#pragma once

#include "core/gl_includes.h"
#include <memory>
#include <vector>
#include <string>
#include <functional>

namespace AnimationAPP {

/**
 * @brief Types of OpenGL resources that can be managed
 */
enum class ResourceType {
    Texture,
    Framebuffer,
    Shader,
    Buffer,
    VertexArray,
    Unknown
};

/**
 * @brief Get string name for a resource type (for logging)
 */
inline const char* resourceTypeName(ResourceType type) {
    switch (type) {
        case ResourceType::Texture:     return "Texture";
        case ResourceType::Framebuffer: return "Framebuffer";
        case ResourceType::Shader:      return "Shader";
        case ResourceType::Buffer:      return "Buffer";
        case ResourceType::VertexArray: return "VertexArray";
        default:                        return "Unknown";
    }
}

/**
 * @brief Interface for OpenGL resources that can be recreated after context loss
 * 
 * All GPU resources (textures, framebuffers, shaders, etc.) should inherit from this
 * interface to enable centralized management and automatic recreation on Android.
 */
class IGLResource {
public:
    virtual ~IGLResource() = default;

    /**
     * @brief Recreate the GPU resource after context loss
     * @return true if recreation was successful
     */
    [[nodiscard]] virtual bool recreate() = 0;

    /**
     * @brief Destroy the GPU resource and free VRAM
     */
    virtual void destroy() = 0;

    /**
     * @brief Check if the resource currently holds a valid GPU handle
     * @return true if resource is valid and usable
     */
    [[nodiscard]] virtual bool isValid() const = 0;

    /**
     * @brief Get the type of this resource
     * @return ResourceType enum value
     */
    [[nodiscard]] virtual ResourceType getResourceType() const = 0;

    /**
     * @brief Get a human-readable name for debugging/logging
     * @return Name string (can be empty for unnamed resources)
     */
    [[nodiscard]] virtual std::string getResourceName() const { return ""; }
};

/**
 * @brief Cached OpenGL state to restore after context loss
 * 
 * Tracks commonly used GL state that needs to be restored after context recreation.
 */
struct GLStateCache {
    // Blend state
    bool blendEnabled = false;
    GLenum blendSrcRGB = GL_ONE;
    GLenum blendDstRGB = GL_ZERO;
    GLenum blendSrcAlpha = GL_ONE;
    GLenum blendDstAlpha = GL_ZERO;
    GLenum blendEquationRGB = GL_FUNC_ADD;
    GLenum blendEquationAlpha = GL_FUNC_ADD;

    // Depth state
    bool depthTestEnabled = false;
    GLenum depthFunc = GL_LESS;
    bool depthWriteEnabled = true;

    // Viewport
    int viewportX = 0;
    int viewportY = 0;
    int viewportWidth = 0;
    int viewportHeight = 0;

    // Clear color
    float clearR = 0.0f;
    float clearG = 0.0f;
    float clearB = 0.0f;
    float clearA = 1.0f;

    /**
     * @brief Apply this cached state to OpenGL
     */
    void apply() const;

    /**
     * @brief Capture current OpenGL state into this cache
     */
    void capture();
};

/**
 * @brief Centralized manager for OpenGL resources
 * 
 * Tracks all GPU resources and handles recreation after OpenGL context loss.
 * Uses weak_ptr to avoid preventing resource destruction while still allowing
 * centralized recreation.
 * 
 * Usage:
 *   auto texture = std::make_shared<Texture2D>();
 *   GLResourceManager::instance().registerResource(texture);
 *   // ... texture is used normally ...
 *   // On context loss:
 *   GLResourceManager::instance().onContextLost();
 *   // On context restore:
 *   GLResourceManager::instance().onContextRestored();
 */
class GLResourceManager {
public:
    /**
     * @brief Get the singleton instance
     */
    static GLResourceManager& instance();

    // Non-copyable, non-movable
    GLResourceManager(const GLResourceManager&) = delete;
    GLResourceManager& operator=(const GLResourceManager&) = delete;
    GLResourceManager(GLResourceManager&&) = delete;
    GLResourceManager& operator=(GLResourceManager&&) = delete;

    /**
     * @brief Register a resource for tracking
     * 
     * Registered resources will be recreated automatically on context restore.
     * Uses weak_ptr so the manager doesn't prevent resource destruction.
     * 
     * @param resource Shared pointer to the resource
     */
    void registerResource(std::weak_ptr<IGLResource> resource);

    /**
     * @brief Unregister a specific resource (optional - expired weak_ptrs are cleaned automatically)
     * @param resource The resource to unregister
     */
    void unregisterResource(const std::shared_ptr<IGLResource>& resource);

    /**
     * @brief Recreate all registered resources
     * 
     * Called after OpenGL context has been restored. Iterates through all
     * registered resources and calls recreate() on each.
     * 
     * @return true if all resources were recreated successfully
     */
    [[nodiscard]] bool recreateAll();

    /**
     * @brief Destroy all registered resources
     * 
     * Called before OpenGL context is destroyed or on shutdown.
     */
    void destroyAll();

    /**
     * @brief Handle context loss notification
     * 
     * Marks context as lost and prepares for recreation.
     * Does NOT destroy resources (GPU resources are already invalid).
     */
    void onContextLost();

    /**
     * @brief Handle context restoration
     * 
     * Recreates all resources and restores OpenGL state.
     * 
     * @return true if restoration was successful
     */
    [[nodiscard]] bool onContextRestored();

    /**
     * @brief Check if context is currently lost
     */
    [[nodiscard]] bool isContextLost() const { return m_contextLost; }

    /**
     * @brief Get the GL state cache for manual state tracking
     */
    GLStateCache& getStateCache() { return m_stateCache; }
    const GLStateCache& getStateCache() const { return m_stateCache; }

    /**
     * @brief Restore cached OpenGL state
     */
    void restoreGLState();

    /**
     * @brief Get count of currently registered (non-expired) resources
     */
    [[nodiscard]] size_t getResourceCount() const;

    /**
     * @brief Log all registered resources for debugging
     */
    void logResources() const;

    /**
     * @brief Set callback for additional restoration steps (e.g., ImGui)
     */
    void setRestoreCallback(std::function<void()> callback) { m_restoreCallback = std::move(callback); }

    /**
     * @brief Set callback to run after all resources are recreated but before general restore
     * Use this for restoring application state that depends on GPU resources (e.g., pixel data)
     */
    void setPostRecreateCallback(std::function<void()> callback) { m_postRecreateCallback = std::move(callback); }

private:
    GLResourceManager() = default;
    ~GLResourceManager() = default;

    /**
     * @brief Remove expired weak_ptrs from the list
     */
    void cleanupExpired();

    std::vector<std::weak_ptr<IGLResource>> m_resources;
    GLStateCache m_stateCache;
    bool m_contextLost = false;
    std::function<void()> m_restoreCallback;
    std::function<void()> m_postRecreateCallback;
};

} // namespace AnimationAPP