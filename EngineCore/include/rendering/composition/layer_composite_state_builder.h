#pragma once

#include "project/project_document.h"
#include "rendering/composition/layer_composite_pass.h"
#include "rendering/layer_transform_math.h"

#include <algorithm>

namespace AnimationAPP {

inline bool buildLayerCompositeState(
    const Layer& layer,
    const Composition& composition,
    FrameTime frame,
    DrawingId drawing_id,
    LayerCompositeState* out_state) {
    if (!out_state) {
        return false;
    }
    const RasterLayer* raster = raster_content(layer);
    if (!raster || raster->width == 0u || raster->height == 0u) {
        return false;
    }

    const EvaluatedLayerProperties properties =
        evaluate_layer_properties(layer, frame);
    out_state->layer_id = layer.id;
    out_state->opacity = std::clamp(properties.opacity, 0.0f, 1.0f);
    out_state->source_width = raster->width;
    out_state->source_height = raster->height;
    out_state->source_origin = glm::vec2(0.0f);
    out_state->source_texture_width = raster->width;
    out_state->source_texture_height = raster->height;

    const LayerTransform* cel_transform =
        find_raster_cel_transform(*raster, drawing_id);
    glm::mat3 source_to_composition(1.0f);
    if (!build_source_to_composition_matrix(
            layer,
            composition,
            frame,
            raster->width,
            raster->height,
            cel_transform,
            &source_to_composition)) {
        return false;
    }
    out_state->composition_to_layer = glm::inverse(source_to_composition);
    return true;
}

inline bool buildLayerCompositeState(
    const Layer& layer,
    const Composition& composition,
    FrameTime frame,
    LayerCompositeState* out_state) {
    return buildLayerCompositeState(
        layer,
        composition,
        frame,
        kInvalidDrawingId,
        out_state);
}

} // namespace AnimationAPP
