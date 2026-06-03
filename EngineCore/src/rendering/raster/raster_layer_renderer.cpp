#include "rendering/raster/raster_layer_renderer.h"

#include "core/numeric_utils.h"
#include "platform/log.h"
#include "rendering/composition/frame_cache.h"
#include "rendering/composition/layer_post_processor.h"
#include "rendering/overlays/overlay_planner.h"
#include "rendering/raster/raster_layer_source_resolver.h"
#include "rendering/render_target_utils.h"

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

std::uint64_t effect_revision_for_frame(
    const Layer& layer,
    FrameTime frame) {
    std::uint64_t hash = hash_combine(kHashSeed64, layer.effect_stack.revision);
    const std::vector<Effect> effects = evaluate_layer_effects(layer, frame);
    hash = hash_combine(hash, static_cast<std::uint64_t>(effects.size()));
    for (const Effect& effect : effects) {
        hash = hash_combine(hash, static_cast<std::uint64_t>(effect.type));
        hash = hash_combine(hash, effect.enabled ? 1u : 0u);
        hash = hash_combine(hash, float_bits(effect.param0));
        hash = hash_combine(hash, float_bits(effect.param1));
        hash = hash_combine(hash, float_bits(effect.param2));
        hash = hash_combine(hash, float_bits(effect.param3));
    }
    return hash;
}

FrameCacheKey make_layer_source_key(
    const RasterLayerSourceResult& source,
    FrameTime frame,
    const Framebuffer& source_framebuffer,
    std::uint32_t quality_tier) {
    FrameCacheKey key;
    key.tier = FrameCacheTier::LayerSource;
    key.composition_id = source.identity.composition_id;
    key.layer_id = source.identity.layer_id;
    key.drawing_id = static_cast<std::uint32_t>(source.identity.drawing_id);
    key.frame_index = frame.frame_index;
    key.output_width = static_cast<std::uint32_t>(source_framebuffer.getWidth());
    key.output_height = static_cast<std::uint32_t>(source_framebuffer.getHeight());
    key.quality_tier = quality_tier;
    key.source_desc_revision = hash_combine(
        raster_source_desc_revision(source),
        source.identity.drawing_id);
    key.target_desc_revision = framebuffer_desc_revision(source_framebuffer);
    if (source.layer) {
        key.content_revision = source.layer->content_revision;
        key.effect_revision = effect_revision_for_frame(*source.layer, frame);
        key.mask_revision = source.layer->mask_stack_revision;
    }
    return key;
}

FrameCacheKey make_post_effect_key(
    const RasterLayerSourceResult& source,
    FrameTime frame,
    const Framebuffer& source_framebuffer,
    std::uint32_t quality_tier) {
    FrameCacheKey key = make_layer_source_key(source, frame, source_framebuffer, quality_tier);
    key.tier = FrameCacheTier::PostEffectLayer;
    return key;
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
        bool source_from_cache = false;
        if (request.cache) {
            const FrameCacheKey layer_source_key = make_layer_source_key(
                source,
                request.frame,
                *resolved_source,
                request.quality_tier);
            if (Framebuffer* source_cached = request.cache->find(layer_source_key)) {
                source_for_layer = source_cached;
                source_from_cache = true;
            } else {
                Framebuffer* source_write_target = request.cache->acquireWriteTarget(
                    layer_source_key,
                    resolved_source->getWidth(),
                    resolved_source->getHeight());
                if (source_write_target &&
                    GlHelpers::copyFramebufferColor(*resolved_source, *source_write_target)) {
                    request.cache->markFilled(layer_source_key);
                    source_for_layer = source_write_target;
                }
            }
        }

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
        source,
        frame,
        source_framebuffer,
        quality_tier);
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

    LayerCompositeState state = source.composite_state;
    state.opacity = std::clamp(state.opacity * overlay.opacity, 0.0f, 1.0f);

    const Framebuffer* overlay_source = nullptr;
    if (!m_source_resolver->resolveDrawingFramebuffer(
            render_depth,
            runtime_lookup,
            source.identity.composition_id,
            source.identity.layer_id,
            overlay.drawing_id,
            true,
            &overlay_source)) {
        return false;
    }
    if (!overlay_source || !overlay_source->isValid()) {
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
    return true;
}

} // namespace AnimationAPP
