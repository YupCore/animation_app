#pragma once

#include "platform/log.h"
#include "rendering/gl/gl_helpers.h"

namespace AnimationAPP {

template <typename LoadFn>
bool initialize_shared_gl_pass(
    bool& device_acquired,
    const char* acquire_error,
    LoadFn&& load_resources) {
    if (!device_acquired && !GlHelpers::acquireSharedState()) {
        ENGINE_LOG_ERROR("%s", acquire_error);
        return false;
    }
    device_acquired = true;
    if (load_resources()) {
        return true;
    }
    GlHelpers::releaseSharedState();
    device_acquired = false;
    return false;
}

template <typename RecreateFn, typename LoadFn>
bool recreate_shared_gl_pass(
    bool& device_acquired,
    bool has_existing_resources,
    const char* acquire_error,
    const char* recreate_error,
    RecreateFn&& recreate_resources,
    LoadFn&& load_resources) {
    if (!device_acquired) {
        if (!GlHelpers::acquireSharedState()) {
            ENGINE_LOG_ERROR("%s", acquire_error);
            return false;
        }
        device_acquired = true;
    } else if (!GlHelpers::recreateSharedState()) {
        ENGINE_LOG_ERROR("%s", recreate_error);
        return false;
    }

    if (has_existing_resources) {
        return recreate_resources();
    }
    return load_resources();
}

} // namespace AnimationAPP
