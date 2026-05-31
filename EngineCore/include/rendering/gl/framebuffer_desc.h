#pragma once

#include "rendering/gl/texture_desc.h"
#include <vector>

namespace AnimationAPP {

struct FramebufferDesc {
    bool with_depth = false;
    GLenum depth_stencil_internal_format = GL_DEPTH24_STENCIL8;
    TextureDesc color;
    std::vector<TextureDesc> additional_color_attachments;

    [[nodiscard]] bool isValid() const
    {
        if (!color.isValid()) {
            return false;
        }
        for (const TextureDesc& attachment : additional_color_attachments) {
            if (!attachment.isValid() ||
                attachment.width != color.width ||
                attachment.height != color.height) {
                return false;
            }
        }
        return true;
    }

    [[nodiscard]] bool isCompatibleWith(const FramebufferDesc& other) const
    {
        if (additional_color_attachments.size() !=
            other.additional_color_attachments.size()) {
            return false;
        }
        for (size_t i = 0; i < additional_color_attachments.size(); ++i) {
            if (!additional_color_attachments[i].isStorageCompatibleWith(
                    other.additional_color_attachments[i])) {
                return false;
            }
        }
        return with_depth == other.with_depth &&
            depth_stencil_internal_format == other.depth_stencil_internal_format &&
            color.isStorageCompatibleWith(other.color);
    }
};

} // namespace AnimationAPP
