#pragma once

#include "common/blend_mode.h"
#include "gpu/framebuffer.h"
#include "rendering/layer_composite_types.h"
#include "rendering/visual_transform.h"

#include <cstdint>

namespace AnimationAPP {

enum class LayerStepKind : std::uint8_t {
    RenderLayer = 0u,
    ApplyEffects = 1u,
    ApplyMask = 2u,
    CompositeItem = 3u,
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
    LayerRenderTransform render_transform;
    BlendMode blend_mode = BlendMode::Normal;
    LayerCompositeTintMode tint_mode = LayerCompositeTintMode::LinearColor;
    glm::vec4 tint = glm::vec4(1.0f);
};

} // namespace AnimationAPP
