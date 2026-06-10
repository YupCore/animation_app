#pragma once

#include <cstdint>

namespace AnimationAPP {

// Single kind enum used by both the producer-side layer step results
// (LayerStepResult) and the plan-side render nodes (RenderNode). Lives in
// its own header so render_plan.h and layer_render_output.h can both
// include it without forming a circular include.
enum class RenderNodeKind : std::uint8_t {
    RenderLayer = 0u,
    ApplyMask = 1u,
    ApplyEffects = 2u,
    ApplyAdjustments = 3u,
    CompositeItem = 4u,
};

} // namespace AnimationAPP
