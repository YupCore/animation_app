#include "rendering/raster/raster_layer_renderer.h"

#include "common/numeric_utils.h"
#include "common/log.h"
#include "project/composition.h"
#include "rendering/composition/frame_cache.h"
#include "rendering/composition/frame_cache_key_builders.h"
#include "rendering/composition/layer_mask_source_resolver.h"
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

    const std::uint64_t onion_skin_revision =
        build_onion_skin_revision(request.composition->onion_skin);
    const bool plan_cache_hit =
        m_plan_cache_valid &&
        m_plan_cache_composition_id == request.composition->id &&
        m_plan_cache_layer_id == request.layer->id &&
        m_plan_cache_active_layer_id == request.composition->active_layer_id &&
        m_plan_cache_duration_frames == request.composition->duration_frames &&
        m_plan_cache_frame_index == request.frame.frame_index &&
        m_plan_cache_layer_content_revision == request.layer->content_revision &&
        m_plan_cache_onion_skin_revision == onion_skin_revision &&
        m_plan_cache_include_onion_skin == request.include_onion_skin;
    if (!plan_cache_hit) {
        if (!m_overlay_planner->buildRasterLayerPlan(
                *request.composition,
                *request.layer,
                request.frame,
                request.include_onion_skin,
                &m_cached_overlay_plan)) {
            ENGINE_LOG_ERROR(
                "RasterLayerRenderer::renderLayer - failed to build overlay plan for layer %u",
                source.identity.layer_id);
            return false;
        }
        m_plan_cache_composition_id = request.composition->id;
        m_plan_cache_layer_id = request.layer->id;
        m_plan_cache_active_layer_id = request.composition->active_layer_id;
        m_plan_cache_duration_frames = request.composition->duration_frames;
        m_plan_cache_frame_index = request.frame.frame_index;
        m_plan_cache_layer_content_revision = request.layer->content_revision;
        m_plan_cache_onion_skin_revision = onion_skin_revision;
        m_plan_cache_include_onion_skin = request.include_onion_skin;
        m_plan_cache_valid = true;
    }
    const RasterLayerOverlayPlan& overlay_plan = m_cached_overlay_plan;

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
            request.quality_tier,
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
        if (!resolve_layer_mask_source_inputs(
                *request.composition,
                *source.layer,
                *request.runtime_lookup,
                request.frame,
                request.render_depth,
                request.cache,
                request.quality_tier,
                *m_source_resolver,
                *m_post_processor,
                &mask_source_inputs)) {
            return false;
        }
        if (!m_post_processor->buildLayerContent(
                LayerPostProcessRequest{
                    source.layer,
                    request.frame,
                    &source,
                    source_for_layer,
                    nullptr,
                    request.cache,
                    &post_effect_key,
                    mask_source_inputs.empty() ? nullptr : &mask_source_inputs,
                    nullptr,
                    request.composition ? request.composition->width : 0u,
                    request.composition ? request.composition->height : 0u,
                    request.composition ? request.composition->fps_num : 0u,
                    request.composition ? request.composition->fps_den : 0u,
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
            0u,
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
