#pragma once

#include "rendering/gl/framebuffer.h"
#include "rendering/gl/texture.h"

#include <cstdint>

namespace AnimationAPP {

struct FramebufferMetadata {
    std::uint32_t source_fbo_id = 0u;
    std::uint32_t source_texture_id = 0u;
    std::uint32_t source_width = 0u;
    std::uint32_t source_height = 0u;
    std::uint32_t target_fbo_id = 0u;
    std::uint32_t target_width = 0u;
    std::uint32_t target_height = 0u;
};

inline void writeSourceMetadata(
    const Framebuffer* framebuffer,
    FramebufferMetadata* metadata) {
    if (!metadata || !framebuffer || !framebuffer->isValid()) {
        return;
    }
    metadata->source_fbo_id = framebuffer->getID();
    metadata->source_width = static_cast<std::uint32_t>(framebuffer->getWidth());
    metadata->source_height = static_cast<std::uint32_t>(framebuffer->getHeight());
    const Texture* source_texture = framebuffer->getColorTexture();
    metadata->source_texture_id = source_texture ? source_texture->getID() : 0u;
}

inline void writeTargetMetadata(
    const Framebuffer* framebuffer,
    FramebufferMetadata* metadata) {
    if (!metadata || !framebuffer || !framebuffer->isValid()) {
        return;
    }
    metadata->target_fbo_id = framebuffer->getID();
    metadata->target_width = static_cast<std::uint32_t>(framebuffer->getWidth());
    metadata->target_height = static_cast<std::uint32_t>(framebuffer->getHeight());
}

} // namespace AnimationAPP
