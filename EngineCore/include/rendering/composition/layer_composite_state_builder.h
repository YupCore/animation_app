#pragma once

#include "project/project_document.h"
#include "rendering/composition/layer_composite_pass.h"
#include "rendering/layer_transform_math.h"

#include <algorithm>

namespace AnimationAPP {

inline bool buildLayerCompositeStateForPayload(
    const Layer& layer,
    const Composition& composition,
    LayerCompositeState* out_state) {
    if (!out_state) {
        return false;
    }
    const RasterLayer* raster = raster_content(layer);
    if (!raster || raster->width == 0u || raster->height == 0u) {
        return false;
    }

    out_state->layer_id = layer.id;
    out_state->opacity = std::clamp(layer.opacity, 0.0f, 1.0f);
    out_state->source_width = raster->width;
    out_state->source_height = raster->height;
    out_state->source_origin = glm::vec2(0.0f);
    out_state->source_texture_width = raster->width;
    out_state->source_texture_height = raster->height;

    glm::mat3 layer_to_composition(1.0f);
    if (!build_layer_to_composition_matrix(
            layer,
            composition,
            &layer_to_composition)) {
        return false;
    }
    out_state->composition_to_layer = glm::inverse(layer_to_composition);
    return true;
}

inline bool buildLayerCompositeState(
    const Layer& layer,
    const Composition& composition,
    LayerCompositeState* out_state) {
    return buildLayerCompositeStateForPayload(
        layer,
        composition,
        out_state);
}

} // namespace AnimationAPP
