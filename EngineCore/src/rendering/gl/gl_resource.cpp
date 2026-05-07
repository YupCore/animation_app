#include "rendering/gl/gl_resource.h"
#include <algorithm>

namespace AnimationAPP {

// ============================================================================
// GLStateCache Implementation
// ============================================================================

void GLStateCache::apply() const {
    // Blend state
    if (blendEnabled) {
        glEnable(GL_BLEND);
    } else {
        glDisable(GL_BLEND);
    }
    glBlendFuncSeparate(blendSrcRGB, blendDstRGB, blendSrcAlpha, blendDstAlpha);
    glBlendEquationSeparate(blendEquationRGB, blendEquationAlpha);

    // Depth state
    if (depthTestEnabled) {
        glEnable(GL_DEPTH_TEST);
    } else {
        glDisable(GL_DEPTH_TEST);
    }
    glDepthFunc(depthFunc);
    glDepthMask(depthWriteEnabled ? GL_TRUE : GL_FALSE);

    // Viewport
    if (viewportWidth > 0 && viewportHeight > 0) {
        glViewport(viewportX, viewportY, viewportWidth, viewportHeight);
    }

    // Clear color
    glClearColor(clearR, clearG, clearB, clearA);
}

void GLStateCache::capture() {
    // Blend state
    blendEnabled = glIsEnabled(GL_BLEND) == GL_TRUE;
    glGetIntegerv(GL_BLEND_SRC_RGB, reinterpret_cast<GLint*>(&blendSrcRGB));
    glGetIntegerv(GL_BLEND_DST_RGB, reinterpret_cast<GLint*>(&blendDstRGB));
    glGetIntegerv(GL_BLEND_SRC_ALPHA, reinterpret_cast<GLint*>(&blendSrcAlpha));
    glGetIntegerv(GL_BLEND_DST_ALPHA, reinterpret_cast<GLint*>(&blendDstAlpha));
    glGetIntegerv(GL_BLEND_EQUATION_RGB, reinterpret_cast<GLint*>(&blendEquationRGB));
    glGetIntegerv(GL_BLEND_EQUATION_ALPHA, reinterpret_cast<GLint*>(&blendEquationAlpha));

    // Depth state
    depthTestEnabled = glIsEnabled(GL_DEPTH_TEST) == GL_TRUE;
    glGetIntegerv(GL_DEPTH_FUNC, reinterpret_cast<GLint*>(&depthFunc));
    GLboolean depthMask;
    glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMask);
    depthWriteEnabled = depthMask == GL_TRUE;

    // Viewport
    GLint viewport[4];
    glGetIntegerv(GL_VIEWPORT, viewport);
    viewportX = viewport[0];
    viewportY = viewport[1];
    viewportWidth = viewport[2];
    viewportHeight = viewport[3];

    // Clear color
    GLfloat clearColor[4];
    glGetFloatv(GL_COLOR_CLEAR_VALUE, clearColor);
    clearR = clearColor[0];
    clearG = clearColor[1];
    clearB = clearColor[2];
    clearA = clearColor[3];
}

// ============================================================================
// GLResourceManager Implementation
// ============================================================================

GLResourceManager& GLResourceManager::instance() {
    static GLResourceManager s_instance;
    return s_instance;
}

void GLResourceManager::registerResource(std::weak_ptr<IGLResource> resource) {
    // Check if already registered
    auto locked = resource.lock();
    if (!locked) {
        return;
    }

    for (const auto& existing : m_resources) {
        auto existingLocked = existing.lock();
        if (existingLocked && existingLocked.get() == locked.get()) {
            return; // Already registered
        }
    }

    m_resources.push_back(std::move(resource));
    
    ENGINE_LOG("GLResourceManager: Registered %s resource '%s' (total: %zu)",
            resourceTypeName(locked->getResourceType()),
            locked->getResourceName().c_str(),
            m_resources.size());
}

void GLResourceManager::unregisterResource(const std::shared_ptr<IGLResource>& resource) {
    if (!resource) return;

    auto it = std::remove_if(m_resources.begin(), m_resources.end(),
        [&resource](const std::weak_ptr<IGLResource>& weak) {
            auto locked = weak.lock();
            return !locked || locked.get() == resource.get();
        });

    if (it != m_resources.end()) {
        m_resources.erase(it, m_resources.end());
        ENGINE_LOG("GLResourceManager: Unregistered %s resource '%s'",
                resourceTypeName(resource->getResourceType()),
                resource->getResourceName().c_str());
    }
}

void GLResourceManager::cleanupExpired() {
    size_t beforeCount = m_resources.size();
    
    m_resources.erase(
        std::remove_if(m_resources.begin(), m_resources.end(),
            [](const std::weak_ptr<IGLResource>& weak) {
                return weak.expired();
            }),
        m_resources.end());

    size_t removed = beforeCount - m_resources.size();
    if (removed > 0) {
        ENGINE_LOG("GLResourceManager: Cleaned up %zu expired resources", removed);
    }
}

bool GLResourceManager::recreateAll() {
    cleanupExpired();

    ENGINE_LOG("GLResourceManager: Recreating %zu resources...", m_resources.size());

    bool allSuccess = true;
    size_t successCount = 0;
    size_t failCount = 0;

    for (const auto& weak : m_resources) {
        auto resource = weak.lock();
        if (!resource) continue;

        const char* typeName = resourceTypeName(resource->getResourceType());
        std::string name = resource->getResourceName();

        if (resource->recreate()) {
            successCount++;
            ENGINE_LOG("  [OK] %s '%s'", typeName, name.c_str());
        } else {
            failCount++;
            allSuccess = false;
            ENGINE_LOG("  [FAIL] %s '%s'", typeName, name.c_str());
        }
    }

    ENGINE_LOG("GLResourceManager: Recreation complete (%zu succeeded, %zu failed)",
            successCount, failCount);

    return allSuccess;
}

void GLResourceManager::destroyAll() {
    cleanupExpired();

    ENGINE_LOG("GLResourceManager: Destroying %zu resources...", m_resources.size());

    // Destroy in reverse order (LIFO - last registered, first destroyed)
    for (auto it = m_resources.rbegin(); it != m_resources.rend(); ++it) {
        auto resource = it->lock();
        if (resource && resource->isValid()) {
            resource->destroy();
        }
    }

    m_resources.clear();
    ENGINE_LOG("GLResourceManager: All resources destroyed");
}

void GLResourceManager::onContextLost() {
    if (m_contextLost) {
        ENGINE_LOG("GLResourceManager: Context already marked as lost");
        return;
    }

    m_contextLost = true;
    ENGINE_LOG("GLResourceManager: Context lost - %zu resources will need recreation",
            getResourceCount());
}

bool GLResourceManager::onContextRestored() {
    if (!m_contextLost) {
        ENGINE_LOG("GLResourceManager: Context was not marked as lost, recreating anyway");
    }

    ENGINE_LOG("GLResourceManager: Context restored - beginning recreation...");

    // Recreate all registered resources
    bool success = recreateAll();

    // Call post-recreate callback (e.g., Canvas pixel restoration)
    // This runs before GL state restore so app can set up its own state.
    if (m_postRecreateCallback) {
        ENGINE_LOG("GLResourceManager: Calling post-recreate callback...");
        m_postRecreateCallback();
    }

    // Restore cached GL state
    restoreGLState();

    // Call additional restore callback if set (e.g., for ImGui resources)
    if (m_restoreCallback) {
        ENGINE_LOG("GLResourceManager: Calling restoration callback...");
        m_restoreCallback();
    }

    m_contextLost = false;

    return success;
}

void GLResourceManager::restoreGLState() {
    ENGINE_LOG("GLResourceManager: Restoring GL state...");
    m_stateCache.apply();
}

size_t GLResourceManager::getResourceCount() const {
    size_t count = 0;
    for (const auto& weak : m_resources) {
        if (!weak.expired()) {
            count++;
        }
    }
    return count;
}

void GLResourceManager::logResources() const {
    ENGINE_LOG("=== GLResourceManager: Registered Resources ===");
    ENGINE_LOG("Total: %zu (including possibly expired)", m_resources.size());
    ENGINE_LOG("Active: %zu", getResourceCount());
    ENGINE_LOG("");

    size_t index = 0;
    for (const auto& weak : m_resources) {
        auto resource = weak.lock();
        if (resource) {
            ENGINE_LOG("  [%zu] %s '%s' (valid: %s)",
                    index,
                    resourceTypeName(resource->getResourceType()),
                    resource->getResourceName().c_str(),
                    resource->isValid() ? "yes" : "no");
        } else {
            ENGINE_LOG("  [%zu] <expired>", index);
        }
        index++;
    }

    ENGINE_LOG("==============================================");
}

} // namespace AnimationAPP
