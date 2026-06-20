#include "rendering/composition/composition_layer_renderer.h"

#include "common/log.h"
#include "common/numeric_utils.h"
#include "project/composition.h"
#include "rendering/composition/frame_cache.h"
#include "rendering/composition/composition_renderer.h"
#include "rendering/composition/frame_cache_key_builders.h"
#include "rendering/composition/composition_layer_source_resolver.h"
#include "rendering/composition/layer_mask_source_resolver.h"
#include "rendering/composition/layer_post_processor.h"
#include "rendering/layer_render_output.h"

namespace AnimationAPP {

namespace {

LayerCacheKeySource make_composition_key_source(
    const CompositionLayerSourceResult& source,
    FrameTime frame,
    std::uint32_t quality_tier) {
    LayerCacheKeySource out;
    out.composition_id = source.parent_composition_id;
    out.layer_id = source.layer ? source.layer->id : 0u;
    out.child_composition_id =
        source.source_composition ? source.source_composition->id : 0u;
    out.frame = frame;
    out.quality_tier = quality_tier;
    out.layer = source.layer;
    out.child_composition_revision = source.source_composition
        ? source.source_composition->render_revision
        : 0u;
    out.source_desc_revision = source.source_composition
        ? hash_combine(
              source.source_composition->render_revision,
              hash_combine(
                  source.source_composition->id,
                  static_cast<std::uint64_t>(frame.to_frame_units())))
        : 0u;
    return out;
}

} // namespace

CompositionLayerRenderer::CompositionLayerRenderer(
    CompositionLayerSourceResolver* source_resolver,
    RasterLayerSourceResolver* raster_source_resolver,
    LayerPostProcessor* post_processor)
    : m_source_resolver(source_resolver),
      m_raster_source_resolver(raster_source_resolver),
      m_post_processor(post_processor) {}

bool CompositionLayerRenderer::renderLayer(
    const Request& request,
    std::vector<LayerStepResult>* out_items) {
    if (!request.document ||
        !request.parent_composition ||
        !request.layer ||
        !request.runtime_lookup ||
        !out_items ||
        !request.recursion_stack ||
        !request.composition_renderer ||
        !m_source_resolver ||
        !m_raster_source_resolver ||
        !m_post_processor) {
        ENGINE_LOG_ERROR(
            "CompositionLayerRenderer::renderLayer - invalid request or renderer dependencies");
        return false;
    }

    out_items->clear();

    CompositionLayerSourceResult source;
    if (!m_source_resolver->resolveLayer(
            *request.document,
            *request.parent_composition,
            *request.layer,
            request.frame,
            &source)) {
        ENGINE_LOG_ERROR(
            "CompositionLayerRenderer::renderLayer - failed to resolve source for layer %u",
            request.layer->id);
        return false;
    }
    if (!source.layer || !source.source_composition) {
        return true;
    }

    Framebuffer* composition_layer_output =
        m_source_resolver->acquireRenderTarget(
            request.recursion_depth,
            *source.source_composition,
            request.quality_tier);
    if (!composition_layer_output) {
        ENGINE_LOG_ERROR(
            "CompositionLayerRenderer::renderLayer - failed to acquire child target for layer %u",
            request.layer->id);
        return false;
    }

    const Framebuffer* child_output = nullptr;
    if (!request.composition_renderer->renderChildComposition(
            CompositionRenderer::NestedCompositionRenderRequest{
                request.document,
                source.source_composition,
                request.runtime_lookup,
                request.cache,
                request.quality_tier,
                source.source_frame,
                source.source_composition->layers.size(),
                false,
                true,
                request.recursion_stack,
            },
            *composition_layer_output,
            &child_output)) {
        ENGINE_LOG_ERROR(
            "CompositionLayerRenderer::renderLayer - child render failed for layer %u child_comp=%u",
            request.layer->id,
            source.source_composition->id);
        return false;
    }
    if (!child_output || !child_output->isValid()) {
        ENGINE_LOG_ERROR(
            "CompositionLayerRenderer::renderLayer - child output invalid for layer %u child_comp=%u",
            request.layer->id,
            source.source_composition->id);
        return false;
    }

    const Framebuffer* source_for_layer = child_output;
    const FrameCacheKey post_effect_key = make_post_effect_key(
        make_composition_key_source(source, request.frame, request.quality_tier),
        *source_for_layer);
    std::vector<LayerMaskSourceInput> mask_source_inputs;
    if (!resolve_layer_mask_source_inputs(
            *request.parent_composition,
            *source.layer,
            *request.runtime_lookup,
            request.frame,
            request.recursion_depth,
            request.cache,
            request.quality_tier,
            *m_raster_source_resolver,
            *m_post_processor,
            &mask_source_inputs)) {
        return false;
    }
    if (!m_post_processor->buildLayerContent(
            LayerPostProcessRequest{
                source.layer,
                request.frame,
                nullptr,
                source_for_layer,
                nullptr,
                request.cache,
                &post_effect_key,
                mask_source_inputs.empty() ? nullptr : &mask_source_inputs,
                nullptr,
                request.parent_composition ? request.parent_composition->width : 0u,
                request.parent_composition ? request.parent_composition->height : 0u,
                request.parent_composition ? request.parent_composition->fps_num : 0u,
                request.parent_composition ? request.parent_composition->fps_den : 0u,
            },
            source.render_transform,
            out_items)) {
        ENGINE_LOG_ERROR(
            "CompositionLayerRenderer::renderLayer - post-process failed for layer %u",
            request.layer->id);
        return false;
    }
    return true;
}

} // namespace AnimationAPP
