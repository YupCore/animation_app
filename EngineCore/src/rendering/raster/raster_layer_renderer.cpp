#include "rendering/raster/raster_layer_renderer.h"

#include "core/numeric_utils.h"
#include "platform/log.h"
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

bool build_raster_overlay_transform(
    const Composition& composition,
    const Layer& layer,
    FrameTime frame,
    DrawingId drawing_id,
    LayerRenderTransform* out_transform) {
    const RasterLayer* raster = raster_content(layer);
    if (!raster || raster->width == 0u || raster->height == 0u) {
        return false;
    }
    return build_layer_render_transform(
        composition,
        layer,
        frame,
        drawing_id == kInvalidDrawingId
            ? TransformTargetKind::Layer
            : TransformTargetKind::SourceInstance,
        visual_transform_source_instance_id_from_drawing(drawing_id),
        ResolvedSourceGeometry{
            RasterIntRect{
                0,
                0,
                static_cast<int>(raster->width),
                static_cast<int>(raster->height),
            },
            RasterIntRect{
                0,
                0,
                static_cast<int>(raster->width),
                static_cast<int>(raster->height),
            },
            RasterIntRect{
                0,
                0,
                static_cast<int>(raster->width),
                static_cast<int>(raster->height),
            },
            RasterIntRect{0, 0, 0, 0},
            raster->width,
            raster->height,
            layer.content_revision,
            true,
        },
        out_transform);
}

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
    std::vector<LayerRenderOutput>* out_outputs,
    std::vector<LayerStepResult>* out_steps) {
    if (!request.composition ||
        !request.layer ||
        !request.runtime_lookup ||
        !out_outputs ||
        !m_source_resolver ||
        !m_post_processor ||
        !m_overlay_planner) {
        return false;
    }

    out_outputs->clear();
    if (out_steps) {
        out_steps->clear();
    }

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
        LayerRenderOutput output;
        if (!buildOverlayOutput(
                *request.composition,
                source,
                overlay,
                *request.runtime_lookup,
                request.render_depth,
                &output)) {
            return false;
        }
        if (output.source_framebuffer && output.source_framebuffer->isValid()) {
            out_outputs->push_back(output);
            if (out_steps) {
                out_steps->push_back(LayerStepResult{
                    LayerStepKind::CompositeItem,
                    output.placement,
                    output.source_framebuffer,
                    nullptr,
                    false,
                });
            }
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
        const bool source_from_cache = false;

        if (out_steps) {
            out_steps->push_back(LayerStepResult{
                LayerStepKind::RenderLayer,
                LayerRenderOutputPlacement::LayerContent,
                nullptr,
                source_for_layer,
                source_from_cache,
            });
        }

        LayerRenderOutput output;
        if (!buildLayerOutput(
                source,
                *source_for_layer,
                request.frame,
                request.cache,
                request.quality_tier,
                &output,
                out_steps)) {
            return false;
        }
        out_outputs->push_back(output);
        if (out_steps) {
            out_steps->push_back(LayerStepResult{
                LayerStepKind::CompositeItem,
                LayerRenderOutputPlacement::LayerContent,
                output.source_framebuffer,
                nullptr,
                false,
            });
        }
    }

    for (const LayerOverlayInsert& overlay : overlay_plan.inserts) {
        if (overlay.placement != LayerOverlayPlacement::AfterLayer) {
            continue;
        }
        LayerRenderOutput output;
        if (!buildOverlayOutput(
                *request.composition,
                source,
                overlay,
                *request.runtime_lookup,
                request.render_depth,
                &output)) {
            return false;
        }
        if (output.source_framebuffer && output.source_framebuffer->isValid()) {
            out_outputs->push_back(output);
            if (out_steps) {
                out_steps->push_back(LayerStepResult{
                    LayerStepKind::CompositeItem,
                    output.placement,
                    output.source_framebuffer,
                    nullptr,
                    false,
                });
            }
        }
    }

    return true;
}

bool RasterLayerRenderer::buildLayerOutput(
    const RasterLayerSourceResult& source,
    const Framebuffer& source_framebuffer,
    FrameTime frame,
    FrameCache* cache,
    std::uint32_t quality_tier,
    LayerRenderOutput* out_output,
    std::vector<LayerStepResult>* out_steps) const {
    if (!out_output || !m_post_processor) {
        return false;
    }

    const FrameCacheKey post_effect_key = make_post_effect_key(
        make_raster_key_source(source, frame, quality_tier),
        source_framebuffer);
    const Framebuffer* processed_source = nullptr;
    if (!m_post_processor->process(
            LayerPostProcessRequest{
                source.layer,
                frame,
                &source,
                &source_framebuffer,
                cache,
                &post_effect_key,
            },
            &processed_source,
            out_steps)) {
        ENGINE_LOG_ERROR(
            "RasterLayerRenderer::buildLayerOutput - post-process failed for layer %u",
            source.identity.layer_id);
        return false;
    }
    if (!processed_source || !processed_source->isValid()) {
        ENGINE_LOG_ERROR(
            "RasterLayerRenderer::buildLayerOutput - missing source for layer %u",
            source.identity.layer_id);
        return false;
    }

    out_output->source_framebuffer = processed_source;
    out_output->composite_state =
        RasterLayerSourceResolver::compositeStateForFramebuffer(
            source.composite_state,
            *processed_source);
    out_output->kind = LayerRenderOutputKind::LayerContent;
    out_output->placement = LayerRenderOutputPlacement::LayerContent;
    return true;
}

bool RasterLayerRenderer::buildOverlayOutput(
    const Composition& composition,
    const RasterLayerSourceResult& source,
    const LayerOverlayInsert& overlay,
    const RasterLayerRuntimeLookup& runtime_lookup,
    std::size_t render_depth,
    LayerRenderOutput* out_output) const {
    if (!out_output || !m_source_resolver) {
        return false;
    }
    *out_output = {};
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
    if (!build_raster_overlay_transform(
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
            source.composite_state.opacity,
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

    out_output->source_framebuffer = overlay_source;
    out_output->composite_state =
        RasterLayerSourceResolver::compositeStateForFramebuffer(
            state,
            *overlay_source);
    out_output->tint_mode = overlay.tint_mode;
    out_output->tint = overlay.tint;
    out_output->kind = LayerRenderOutputKind::OverlayInsert;
    out_output->placement =
        overlay.placement == LayerOverlayPlacement::BeforeLayer
        ? LayerRenderOutputPlacement::OverlayBeforeLayer
        : LayerRenderOutputPlacement::OverlayAfterLayer;
    if (onion_skin_debug_enabled()) {
        ENGINE_LOG(
            "[onion.debug] overlay build ok comp=%u layer=%u drawing=%llu framebuffer=%dx%d output_placement=%u tint_mode=%u tint=(%.3f,%.3f,%.3f,%.3f)",
            source.identity.composition_id,
            source.identity.layer_id,
            static_cast<unsigned long long>(overlay.drawing_id),
            overlay_source->getWidth(),
            overlay_source->getHeight(),
            static_cast<unsigned>(out_output->placement),
            static_cast<unsigned>(out_output->tint_mode),
            out_output->tint.r,
            out_output->tint.g,
            out_output->tint.b,
            out_output->tint.a);
    }
    return true;
}

} // namespace AnimationAPP
