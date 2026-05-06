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
    
    SDL_Log("GLResourceManager: Registered %s resource '%s' (total: %zu)",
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
        SDL_Log("GLResourceManager: Unregistered %s resource '%s'",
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
        SDL_Log("GLResourceManager: Cleaned up %zu expired resources", removed);
    }
}

bool GLResourceManager::recreateAll() {
    cleanupExpired();

    SDL_Log("GLResourceManager: Recreating %zu resources...", m_resources.size());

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
            SDL_Log("  [OK] %s '%s'", typeName, name.c_str());
        } else {
            failCount++;
            allSuccess = false;
            SDL_Log("  [FAIL] %s '%s'", typeName, name.c_str());
        }
    }

    SDL_Log("GLResourceManager: Recreation complete (%zu succeeded, %zu failed)",
            successCount, failCount);

    return allSuccess;
}

void GLResourceManager::destroyAll() {
    cleanupExpired();

    SDL_Log("GLResourceManager: Destroying %zu resources...", m_resources.size());

    // Destroy in reverse order (LIFO - last registered, first destroyed)
    for (auto it = m_resources.rbegin(); it != m_resources.rend(); ++it) {
        auto resource = it->lock();
        if (resource && resource->isValid()) {
            resource->destroy();
        }
    }

    m_resources.clear();
    SDL_Log("GLResourceManager: All resources destroyed");
}

void GLResourceManager::onContextLost() {
    if (m_contextLost) {
        SDL_Log("GLResourceManager: Context already marked as lost");
        return;
    }

    m_contextLost = true;
    SDL_Log("GLResourceManager: Context lost - %zu resources will need recreation",
            getResourceCount());
}

bool GLResourceManager::onContextRestored() {
    if (!m_contextLost) {
        SDL_Log("GLResourceManager: Context was not marked as lost, recreating anyway");
    }

    SDL_Log("GLResourceManager: Context restored - beginning recreation...");

    // Recreate all registered resources
    bool success = recreateAll();

    // Call post-recreate callback (e.g., Canvas pixel restoration)
    // This runs before GL state restore so app can set up its own state.
    if (m_postRecreateCallback) {
        SDL_Log("GLResourceManager: Calling post-recreate callback...");
        m_postRecreateCallback();
    }

    // Restore cached GL state
    restoreGLState();

    // Call additional restore callback if set (e.g., for ImGui resources)
    if (m_restoreCallback) {
        SDL_Log("GLResourceManager: Calling restoration callback...");
        m_restoreCallback();
    }

    m_contextLost = false;

    return success;
}

void GLResourceManager::restoreGLState() {
    SDL_Log("GLResourceManager: Restoring GL state...");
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
    SDL_Log("=== GLResourceManager: Registered Resources ===");
    SDL_Log("Total: %zu (including possibly expired)", m_resources.size());
    SDL_Log("Active: %zu", getResourceCount());
    SDL_Log("");

    size_t index = 0;
    for (const auto& weak : m_resources) {
        auto resource = weak.lock();
        if (resource) {
            SDL_Log("  [%zu] %s '%s' (valid: %s)",
                    index,
                    resourceTypeName(resource->getResourceType()),
                    resource->getResourceName().c_str(),
                    resource->isValid() ? "yes" : "no");
        } else {
            SDL_Log("  [%zu] <expired>", index);
        }
        index++;
    }

    SDL_Log("==============================================");
}

} // namespace AnimationAPP
