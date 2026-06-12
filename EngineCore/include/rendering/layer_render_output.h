#pragma once

#include "gpu/framebuffer.h"
#include "rendering/layer_composite_types.h"
#include "rendering/visual_transform.h"

#include <cstdint>

namespace AnimationAPP {

enum class LayerStepKind : std::uint8_t {
    RenderLayer = 0u,
    ApplyMask = 1u,
    ApplyEffects = 2u,
    ApplyAdjustments = 3u,
    CompositeItem = 4u,
};

enum class LayerRenderOutputPlacement : std::uint8_t {
    LayerContent = 0u,
    OverlayBeforeLayer = 1u,
    OverlayAfterLayer = 2u,
};

// Step emitted while a layer render is executed. Used for debug logging and
// for the compositor's immediate per-step decisions.
struct LayerStepResult {
    LayerStepKind kind = LayerStepKind::RenderLayer;
    LayerRenderOutputPlacement output_placement =
        LayerRenderOutputPlacement::LayerContent;
    const Framebuffer* input_framebuffer = nullptr;
    const Framebuffer* output_framebuffer = nullptr;
    bool from_cache = false;
};

struct LayerRenderOutput {
    const Framebuffer* source_framebuffer = nullptr;
    LayerRenderTransform render_transform;
    LayerCompositeTintMode tint_mode = LayerCompositeTintMode::LinearColor;
    glm::vec4 tint = glm::vec4(1.0f);
    LayerRenderOutputPlacement placement = LayerRenderOutputPlacement::LayerContent;
};

} // namespace AnimationAPP
