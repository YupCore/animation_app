#pragma once

#include "project/composition.h"
#include "rendering/composition/layer_composite_pass.h"

#include <cstdint>
#include <vector>

namespace AnimationAPP {

enum class LayerOverlayInsertKind : std::uint8_t {
    RasterDrawing = 0u,
};

enum class LayerOverlayPlacement : std::uint8_t {
    BeforeLayer = 0u,
    AfterLayer = 1u,
};

struct LayerOverlayInsert {
    LayerOverlayInsertKind kind = LayerOverlayInsertKind::RasterDrawing;
    LayerOverlayPlacement placement = LayerOverlayPlacement::BeforeLayer;
    DrawingId drawing_id = kInvalidDrawingId;
    LayerCompositeTintMode tint_mode = LayerCompositeTintMode::LinearColor;
    glm::vec4 tint = glm::vec4(1.0f);
    float opacity = 1.0f;
};

struct RasterLayerOverlayPlan {
    std::vector<LayerOverlayInsert> inserts;
};

class OverlayPlanner {
public:
    bool buildRasterLayerPlan(
        const Composition& composition,
        const Layer& layer,
        FrameTime frame,
        bool include_onion_skin,
        RasterLayerOverlayPlan* out_plan) const;
};

} // namespace AnimationAPP
