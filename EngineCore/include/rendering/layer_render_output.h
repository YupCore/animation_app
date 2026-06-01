#pragma once

#include "rendering/gl/framebuffer.h"
#include "rendering/layer_composite_types.h"

namespace AnimationAPP {

struct LayerRenderOutput {
    const Framebuffer* source_framebuffer = nullptr;
    LayerCompositeState composite_state;
    LayerCompositeTintMode tint_mode = LayerCompositeTintMode::LinearColor;
    glm::vec4 tint = glm::vec4(1.0f);
};

} // namespace AnimationAPP
