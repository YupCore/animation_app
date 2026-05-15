#pragma once

#include "platform/log.h"
#include "rendering/gl/framebuffer.h"
#include "rendering/gl/framebuffer_desc.h"

namespace AnimationAPP {

inline bool ensure_framebuffer_target(
    Framebuffer& target,
    const char* debug_name,
    const FramebufferDesc& desc) {
    if (desc.color.width <= 0 || desc.color.height <= 0) {
        ENGINE_LOG(
            "ensure_framebuffer_target - invalid dimensions for %s: %dx%d",
            debug_name ? debug_name : "<unnamed>",
            desc.color.width,
            desc.color.height);
        return false;
    }

    if (target.isValid() &&
        target.getWidth() == desc.color.width &&
        target.getHeight() == desc.color.height) {
        return true;
    }

    target.destroy();
    if (!target.create(debug_name ? debug_name : "FramebufferTarget", desc)) {
        ENGINE_LOG(
            "ensure_framebuffer_target - failed to create %s (%dx%d)",
            debug_name ? debug_name : "<unnamed>",
            desc.color.width,
            desc.color.height);
        return false;
    }
    return true;
}

} // namespace AnimationAPP
