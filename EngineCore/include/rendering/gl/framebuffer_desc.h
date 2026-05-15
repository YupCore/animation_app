#pragma once

#include "rendering/gl/texture_desc.h"

namespace AnimationAPP {

struct FramebufferDesc {
    bool with_depth = false;
    TextureDesc color;
};

} // namespace AnimationAPP
