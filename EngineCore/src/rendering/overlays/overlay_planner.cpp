#include "rendering/overlays/overlay_planner.h"

#include "project/project_document.h"

#include <algorithm>
#include <iterator>

namespace AnimationAPP {

namespace {

LayerCompositeTintMode onion_tint_mode_for(OnionSkinColorMode mode) {
    switch (mode) {
        case OnionSkinColorMode::Color:
            return LayerCompositeTintMode::Color;
        case OnionSkinColorMode::HalfColor:
            return LayerCompositeTintMode::HalfColor;
        case OnionSkinColorMode::Monochrome:
            return LayerCompositeTintMode::Monochrome;
    }
    return LayerCompositeTintMode::Monochrome;
}

float onion_opacity_for_depth(const OnionSkinSettings& settings, std::size_t depth) {
    const float start = std::clamp(settings.opacity_start, 0.0f, 1.0f);
    if (!settings.opacity_levels_enabled) {
        return start;
    }
    const float step = std::clamp(settings.opacity_step, 0.0f, 1.0f);
    return std::clamp(start - (step * static_cast<float>(depth)), 0.0f, 1.0f);
}

} // namespace

bool OverlayPlanner::buildRasterLayerPlan(
    const Composition& composition,
    const Layer& layer,
    FrameTime frame,
    bool include_onion_skin,
    RasterLayerOverlayPlan* out_plan) const {
    if (!out_plan) {
        return false;
    }
    out_plan->inserts.clear();

    if (!include_onion_skin ||
        !composition.onion_skin.enabled ||
        layer.id != composition.active_layer_id) {
        return true;
    }

    const RasterLayer* raster = raster_content(layer);
    if (!raster || raster->width == 0u || raster->height == 0u) {
        return true;
    }

    std::vector<DrawingId> previous_drawings;
    std::vector<DrawingId> next_drawings;
    if (!collect_raster_drawings_for_onion_skin(
            *raster,
            frame,
            static_cast<std::int64_t>(composition.duration_frames),
            composition.onion_skin,
            &previous_drawings,
            &next_drawings)) {
        return false;
    }

    const glm::vec4 previous_tint(
        composition.onion_skin.previous_tint_rgba[0],
        composition.onion_skin.previous_tint_rgba[1],
        composition.onion_skin.previous_tint_rgba[2],
        composition.onion_skin.previous_tint_rgba[3]);
    const glm::vec4 next_tint(
        composition.onion_skin.next_tint_rgba[0],
        composition.onion_skin.next_tint_rgba[1],
        composition.onion_skin.next_tint_rgba[2],
        composition.onion_skin.next_tint_rgba[3]);
    const LayerCompositeTintMode tint_mode =
        onion_tint_mode_for(composition.onion_skin.color_mode);

    auto append_layer_inserts = [&](LayerOverlayPlacement placement,
                                    const std::vector<DrawingId>& drawings,
                                    const glm::vec4& tint) {
            for (auto it = drawings.rbegin(); it != drawings.rend(); ++it) {
                const std::size_t depth = static_cast<std::size_t>(
                    std::distance(drawings.begin(), it.base())) - 1u;
                out_plan->inserts.push_back(LayerOverlayInsert{
                    LayerOverlayInsertKind::RasterDrawing,
                    placement,
                    *it,
                    tint_mode,
                    tint,
                    onion_opacity_for_depth(composition.onion_skin, depth),
                });
            }
        };

    append_layer_inserts(
        LayerOverlayPlacement::BeforeLayer,
        previous_drawings,
        previous_tint);
    append_layer_inserts(
        LayerOverlayPlacement::BeforeLayer,
        next_drawings,
        next_tint);
    append_layer_inserts(
        LayerOverlayPlacement::AfterLayer,
        previous_drawings,
        previous_tint);
    append_layer_inserts(
        LayerOverlayPlacement::AfterLayer,
        next_drawings,
        next_tint);
    return true;
}

} // namespace AnimationAPP
