#pragma once

#include "core/numeric_utils.h"
#include "platform/log.h"
#include "rendering/gl/framebuffer.h"
#include "rendering/gl/framebuffer_desc.h"

#include <cstdint>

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

    if (target.isValid() && target.getDesc().isCompatibleWith(desc)) {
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

inline std::uint64_t framebuffer_desc_revision(const Framebuffer& framebuffer) {
    const FramebufferDesc& desc = framebuffer.getDesc();
    std::uint64_t hash = kHashSeed64;
    hash = hash_combine(hash, static_cast<std::uint64_t>(desc.color.width));
    hash = hash_combine(hash, static_cast<std::uint64_t>(desc.color.height));
    hash = hash_combine(hash, static_cast<std::uint64_t>(desc.color.internal_format));
    hash = hash_combine(hash, static_cast<std::uint64_t>(desc.color.format));
    hash = hash_combine(hash, static_cast<std::uint64_t>(desc.color.type));
    hash = hash_combine(hash, static_cast<std::uint64_t>(desc.with_depth ? 1u : 0u));
    return hash;
}

inline bool copy_framebuffer_color(
    const Framebuffer& source,
    Framebuffer& destination) {
    if (!source.isValid() || !destination.isValid()) {
        return false;
    }
    if (source.getWidth() != destination.getWidth() ||
        source.getHeight() != destination.getHeight()) {
        return false;
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, source.getID());
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, destination.getID());
    glBlitFramebuffer(
        0,
        0,
        source.getWidth(),
        source.getHeight(),
        0,
        0,
        destination.getWidth(),
        destination.getHeight(),
        GL_COLOR_BUFFER_BIT,
        GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0u);
    return true;
}

} // namespace AnimationAPP
