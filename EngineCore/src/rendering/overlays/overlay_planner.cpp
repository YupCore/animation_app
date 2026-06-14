#include "rendering/overlays/overlay_planner.h"

#include "project/project_document.h"
#include "common/log.h"
#include "rendering/render_debug.h"

#include <algorithm>
#include <iterator>

namespace AnimationAPP {

namespace {

LayerCompositeTintMode onion_tint_mode_for(OnionSkinColorMode mode) {
    switch (mode) {
        case OnionSkinColorMode::Color:
            return LayerCompositeTintMode::PreserveSourceColor;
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

    if (onion_skin_debug_enabled()) {
        ENGINE_LOG(
            "[onion.debug] plan start comp=%u layer=%u frame=%lld include=%d enabled=%d active_layer=%u layer_kind=%u",
            composition.id,
            layer.id,
            static_cast<long long>(frame.frame_index),
            include_onion_skin ? 1 : 0,
            composition.onion_skin.enabled ? 1 : 0,
            composition.active_layer_id,
            static_cast<unsigned>(layer.kind));
    }

    if (!include_onion_skin ||
        !composition.onion_skin.enabled ||
        layer.id != composition.active_layer_id) {
        if (onion_skin_debug_enabled()) {
            ENGINE_LOG(
                "[onion.debug] plan skip comp=%u layer=%u reason=%s",
                composition.id,
                layer.id,
                !include_onion_skin ? "include_disabled" :
                    (!composition.onion_skin.enabled ? "settings_disabled" : "not_active_layer"));
        }
        return true;
    }

    const RasterLayer* raster = raster_content(layer);
    if (!raster || raster->width == 0u || raster->height == 0u) {
        if (onion_skin_debug_enabled()) {
            ENGINE_LOG(
                "[onion.debug] plan skip comp=%u layer=%u reason=invalid_raster raster=%d size=%ux%u",
                composition.id,
                layer.id,
                raster ? 1 : 0,
                raster ? raster->width : 0u,
                raster ? raster->height : 0u);
        }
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
        if (onion_skin_debug_enabled()) {
            ENGINE_LOG(
                "[onion.debug] plan collect_failed comp=%u layer=%u frame=%lld",
                composition.id,
                layer.id,
                static_cast<long long>(frame.frame_index));
        }
        return false;
    }

    if (onion_skin_debug_enabled()) {
        ENGINE_LOG(
            "[onion.debug] plan collected comp=%u layer=%u frame=%lld previous_count=%llu next_count=%llu color_mode=%u opacity_start=%.3f opacity_step=%.3f",
            composition.id,
            layer.id,
            static_cast<long long>(frame.frame_index),
            static_cast<unsigned long long>(previous_drawings.size()),
            static_cast<unsigned long long>(next_drawings.size()),
            static_cast<unsigned>(composition.onion_skin.color_mode),
            composition.onion_skin.opacity_start,
            composition.onion_skin.opacity_step);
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
                if (onion_skin_debug_enabled()) {
                    ENGINE_LOG(
                        "[onion.debug] plan insert comp=%u layer=%u drawing=%llu placement=%u depth=%llu opacity=%.3f tint=(%.3f,%.3f,%.3f,%.3f) tint_mode=%u",
                        composition.id,
                        layer.id,
                        static_cast<unsigned long long>(*it),
                        static_cast<unsigned>(placement),
                        static_cast<unsigned long long>(depth),
                        onion_opacity_for_depth(composition.onion_skin, depth),
                        tint.r,
                        tint.g,
                        tint.b,
                        tint.a,
                        static_cast<unsigned>(tint_mode));
                }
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
    return true;
}

} // namespace AnimationAPP
