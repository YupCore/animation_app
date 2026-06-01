#pragma once

#include "rendering/gl/framebuffer.h"
#include "rendering/layer_composite_types.h"

#include <cstdint>

namespace AnimationAPP {

enum class LayerRenderOutputKind : std::uint8_t {
    LayerContent = 0u,
    OverlayInsert = 1u,
};

enum class LayerRenderOutputPlacement : std::uint8_t {
    LayerContent = 0u,
    OverlayBeforeLayer = 1u,
    OverlayAfterLayer = 2u,
};

struct LayerRenderOutput {
    const Framebuffer* source_framebuffer = nullptr;
    LayerCompositeState composite_state;
    LayerCompositeTintMode tint_mode = LayerCompositeTintMode::LinearColor;
    glm::vec4 tint = glm::vec4(1.0f);
    LayerRenderOutputKind kind = LayerRenderOutputKind::LayerContent;
    LayerRenderOutputPlacement placement = LayerRenderOutputPlacement::LayerContent;
};

} // namespace AnimationAPP
