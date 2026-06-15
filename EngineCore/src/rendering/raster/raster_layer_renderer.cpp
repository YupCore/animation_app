#include "rendering/raster/raster_layer_renderer.h"

#include "common/numeric_utils.h"
#include "common/log.h"
#include "rendering/composition/frame_cache.h"
#include "rendering/composition/frame_cache_key_builders.h"
#include "rendering/composition/layer_post_processor.h"
#include "rendering/overlays/overlay_planner.h"
#include "rendering/render_debug.h"
#include "rendering/raster/raster_layer_source_resolver.h"
#include "rendering/visual_transform.h"

#include <algorithm>
#include <cstdint>

namespace AnimationAPP {

namespace {

std::uint64_t raster_source_desc_revision(const RasterLayerSourceResult& source) {
    if (!source.runtime_state || !source.runtime_state->tiled_runtime) {
        return source.layer ? source.layer->content_revision : 0u;
    }
    const TiledRasterRuntime& runtime = *source.runtime_state->tiled_runtime;
    std::uint64_t hash = kHashSeed64;
    hash = hash_combine(hash, runtime.instanceId());
    hash = hash_combine(hash, runtime.revision());
    hash = hash_combine(hash, static_cast<std::uint64_t>(runtime.tileCount()));
    hash = hash_combine(hash, runtime.tileCoordHash());
    return hash;
}

LayerCacheKeySource make_raster_key_source(
    const RasterLayerSourceResult& source,
    FrameTime frame,
    std::uint32_t quality_tier) {
    LayerCacheKeySource out;
    out.composition_id = source.identity.composition_id;
    out.layer_id = source.identity.layer_id;
    out.drawing_id = static_cast<std::uint32_t>(source.identity.drawing_id);
    out.frame = frame;
    out.quality_tier = quality_tier;
    out.layer = source.layer;
    out.source_desc_revision = hash_combine(
        raster_source_desc_revision(source),
        source.identity.drawing_id);
    return out;
}

bool resolve_layer_mask_source_input(
    const RasterLayerRenderer::Request& request,
    RasterLayerSourceResolver& source_resolver,
    LayerPostProcessor& post_processor,
    const Layer& target_layer,
    std::vector<LayerMaskSourceInput>* out_mask_inputs) {
    if (!out_mask_inputs) {
        return false;
    }
    out_mask_inputs->clear();
    const std::vector<LayerMaskSlot> evaluated_slots =
        evaluate_layer_mask_slots(target_layer, request.frame);
    out_mask_inputs->reserve(evaluated_slots.size());

    for (const LayerMaskSlot& slot : evaluated_slots) {
        if (slot.source_layer_id == 0u) {
            continue;
        }
        const Layer* source_layer =
            find_layer_by_id(*request.composition, slot.source_layer_id);
        if (!source_layer || !raster_content(*source_layer)) {
            return false;
        }
        RasterLayerSourceResult mask_source;
        if (!source_resolver.resolveLayer(
                *request.composition,
                *source_layer,
                *request.runtime_lookup,
                request.frame,
                &mask_source)) {
            return false;
        }

        const Framebuffer* resolved_mask_framebuffer = nullptr;
        if (!source_resolver.resolveCurrentFramebuffer(
                request.render_depth,
                mask_source,
                false,
                &resolved_mask_framebuffer)) {
            return false;
        }

        const Framebuffer* processed_mask_framebuffer = resolved_mask_framebuffer;
        if (resolved_mask_framebuffer && resolved_mask_framebuffer->isValid()) {
            const FrameCacheKey post_effect_key = make_post_effect_key(
                make_raster_key_source(
                    mask_source,
                    request.frame,
                    request.quality_tier),
                *resolved_mask_framebuffer);
            if (!post_processor.process(
                    LayerPostProcessRequest{
                        mask_source.layer,
                        request.frame,
                        &mask_source,
                        resolved_mask_framebuffer,
                        request.cache,
                        &post_effect_key,
                        nullptr,
                    },
                    &processed_mask_framebuffer,
                    nullptr)) {
                return false;
            }
        }

        out_mask_inputs->push_back(LayerMaskSourceInput{
            slot,
            processed_mask_framebuffer,
            mask_source.render_transform,
        });
    }
    return true;
}

} // namespace

RasterLayerRenderer::RasterLayerRenderer(
    RasterLayerSourceResolver* source_resolver,
    LayerPostProcessor* post_processor,
    OverlayPlanner* overlay_planner)
    : m_source_resolver(source_resolver),
      m_post_processor(post_processor),
      m_overlay_planner(overlay_planner) {}

bool RasterLayerRenderer::renderLayer(
    const Request& request,
    std::vector<LayerStepResult>* out_items) {
    if (!request.composition ||
        !request.layer ||
        !request.runtime_lookup ||
        !out_items ||
        !m_source_resolver ||
        !m_post_processor ||
        !m_overlay_planner) {
        return false;
    }

    out_items->clear();

    RasterLayerSourceResult source;
    if (!m_source_resolver->resolveLayer(
            *request.composition,
            *request.layer,
            *request.runtime_lookup,
            request.frame,
            &source)) {
        ENGINE_LOG_ERROR(
            "RasterLayerRenderer::renderLayer - failed to resolve layer %u frame=%lld",
            request.layer->id,
            static_cast<long long>(request.frame.frame_index));
        return false;
    }
    if (!source.layer) {
        return true;
    }

    RasterLayerOverlayPlan overlay_plan;
    if (!m_overlay_planner->buildRasterLayerPlan(
            *request.composition,
            *request.layer,
            request.frame,
            request.include_onion_skin,
            &overlay_plan)) {
        ENGINE_LOG_ERROR(
            "RasterLayerRenderer::renderLayer - failed to build overlay plan for layer %u",
            source.identity.layer_id);
        return false;
    }

    for (const LayerOverlayInsert& overlay : overlay_plan.inserts) {
        if (overlay.placement != LayerOverlayPlacement::BeforeLayer) {
            continue;
        }
        if (!buildOverlayOutput(
                *request.composition,
                source,
                overlay,
                *request.runtime_lookup,
                request.render_depth,
                out_items)) {
            return false;
        }
    }

    const Framebuffer* resolved_source = nullptr;
    if (!m_source_resolver->resolveCurrentFramebuffer(
            request.render_depth,
            source,
            false,
            &resolved_source)) {
        return false;
    }
    if (resolved_source && resolved_source->isValid()) {
        const Framebuffer* source_for_layer = resolved_source;
        const FrameCacheKey post_effect_key = make_post_effect_key(
            make_raster_key_source(source, request.frame, request.quality_tier),
            *source_for_layer);
        std::vector<LayerMaskSourceInput> mask_source_inputs;
        if (!resolve_layer_mask_source_input(
                request,
                *m_source_resolver,
                *m_post_processor,
                *source.layer,
                &mask_source_inputs)) {
            return false;
        }
        if (!m_post_processor->buildLayerContent(
                LayerPostProcessRequest{
                    source.layer,
                    request.frame,
                    &source,
                    source_for_layer,
                    request.cache,
                    &post_effect_key,
                    mask_source_inputs.empty() ? nullptr : &mask_source_inputs,
                },
                source.render_transform,
                out_items)) {
            return false;
        }
    }

    for (const LayerOverlayInsert& overlay : overlay_plan.inserts) {
        if (overlay.placement != LayerOverlayPlacement::AfterLayer) {
            continue;
        }
        if (!buildOverlayOutput(
                *request.composition,
                source,
                overlay,
                *request.runtime_lookup,
                request.render_depth,
                out_items)) {
            return false;
        }
    }

    return true;
}

bool RasterLayerRenderer::buildOverlayOutput(
    const Composition& composition,
    const RasterLayerSourceResult& source,
    const LayerOverlayInsert& overlay,
    const RasterLayerRuntimeLookup& runtime_lookup,
    std::size_t render_depth,
    std::vector<LayerStepResult>* out_items) const {
    if (!out_items || !m_source_resolver) {
        return false;
    }
    if (overlay.kind != LayerOverlayInsertKind::RasterDrawing) {
        ENGINE_LOG_WARN(
            "RasterLayerRenderer::buildOverlayOutput - unsupported overlay kind=%u for layer %u",
            static_cast<unsigned>(overlay.kind),
            source.identity.layer_id);
        return true;
    }

    if (!source.layer) {
        return false;
    }
    LayerRenderTransform state;
    if (!build_raster_layer_render_transform(
            composition,
            *source.layer,
            FrameTime{source.identity.frame_index},
            overlay.drawing_id,
            &state)) {
        ENGINE_LOG_ERROR(
            "RasterLayerRenderer::buildOverlayOutput - failed to build composite state for layer %u drawing=%llu",
            source.identity.layer_id,
            static_cast<unsigned long long>(overlay.drawing_id));
        return false;
    }
    state.opacity = std::clamp(state.opacity * overlay.opacity, 0.0f, 1.0f);
    if (onion_skin_debug_enabled()) {
        ENGINE_LOG(
            "[onion.debug] overlay build start comp=%u layer=%u current_drawing=%llu overlay_drawing=%llu placement=%u base_opacity=%.3f overlay_opacity=%.3f final_opacity=%.3f",
            source.identity.composition_id,
            source.identity.layer_id,
            static_cast<unsigned long long>(source.identity.drawing_id),
            static_cast<unsigned long long>(overlay.drawing_id),
            static_cast<unsigned>(overlay.placement),
            source.render_transform.opacity,
            overlay.opacity,
            state.opacity);
    }

    const Framebuffer* overlay_source = nullptr;
    if (!m_source_resolver->resolveDrawingFramebuffer(
            render_depth,
            runtime_lookup,
            source.identity.composition_id,
            source.identity.layer_id,
            overlay.drawing_id,
            true,
            &overlay_source)) {
        if (onion_skin_debug_enabled()) {
            ENGINE_LOG(
                "[onion.debug] overlay build resolve_failed comp=%u layer=%u drawing=%llu",
                source.identity.composition_id,
                source.identity.layer_id,
                static_cast<unsigned long long>(overlay.drawing_id));
        }
        return false;
    }
    if (!overlay_source || !overlay_source->isValid()) {
        if (onion_skin_debug_enabled()) {
            ENGINE_LOG(
                "[onion.debug] overlay build skip comp=%u layer=%u drawing=%llu reason=%s",
                source.identity.composition_id,
                source.identity.layer_id,
                static_cast<unsigned long long>(overlay.drawing_id),
                overlay_source ? "invalid_framebuffer" : "missing_framebuffer");
        }
        return true;
    }

    const LayerRenderOutputPlacement output_placement =
        overlay.placement == LayerOverlayPlacement::BeforeLayer
            ? LayerRenderOutputPlacement::OverlayBeforeLayer
            : LayerRenderOutputPlacement::OverlayAfterLayer;
    out_items->push_back(LayerStepResult{
        LayerStepKind::CompositeItem,
        output_placement,
        nullptr,
        overlay_source,
        false,
        render_transform_for_source_framebuffer(
            state,
            *overlay_source),
        BlendMode::Normal,
        overlay.tint_mode,
        overlay.tint,
    });
    if (onion_skin_debug_enabled()) {
        ENGINE_LOG(
            "[onion.debug] overlay build ok comp=%u layer=%u drawing=%llu framebuffer=%dx%d output_placement=%u tint_mode=%u tint=(%.3f,%.3f,%.3f,%.3f)",
            source.identity.composition_id,
            source.identity.layer_id,
            static_cast<unsigned long long>(overlay.drawing_id),
            overlay_source->getWidth(),
            overlay_source->getHeight(),
            static_cast<unsigned>(output_placement),
            static_cast<unsigned>(overlay.tint_mode),
            overlay.tint.r,
            overlay.tint.g,
            overlay.tint.b,
            overlay.tint.a);
    }
    return true;
}

} // namespace AnimationAPP
