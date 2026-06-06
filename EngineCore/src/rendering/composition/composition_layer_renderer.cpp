#include "rendering/composition/composition_layer_renderer.h"

#include "core/numeric_utils.h"
#include "platform/log.h"
#include "rendering/composition/frame_cache.h"
#include "rendering/composition/frame_cache_key_builders.h"
#include "rendering/composition/composition_layer_source_resolver.h"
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
    LayerPostProcessor* post_processor)
    : m_source_resolver(source_resolver),
      m_post_processor(post_processor) {}

bool CompositionLayerRenderer::renderLayer(
    const Request& request,
    LayerRenderOutput* out_output,
    std::vector<LayerStepResult>* out_steps) {
    if (!request.document ||
        !request.parent_composition ||
        !request.layer ||
        !request.runtime_lookup ||
        !out_output ||
        !request.recursion_stack ||
        !request.child_executor ||
        !m_source_resolver ||
        !m_post_processor) {
        ENGINE_LOG_ERROR(
            "CompositionLayerRenderer::renderLayer - invalid request or renderer dependencies");
        return false;
    }

    *out_output = {};
    if (out_steps) {
        out_steps->clear();
    }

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
            *source.source_composition);
    if (!composition_layer_output) {
        ENGINE_LOG_ERROR(
            "CompositionLayerRenderer::renderLayer - failed to acquire child target for layer %u",
            request.layer->id);
        return false;
    }

    const Framebuffer* child_output = nullptr;
    if (!request.child_executor->renderChildComposition(
            CompositionChildRenderRequest{
                request.document,
                source.source_composition,
                request.runtime_lookup,
                request.cache,
                request.quality_tier,
                request.frame,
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

    const Framebuffer* processed_source = nullptr;
    const FrameCacheKey post_effect_key = make_post_effect_key(
        make_composition_key_source(source, request.frame, request.quality_tier),
        *source_for_layer);
    if (!m_post_processor->process(
            LayerPostProcessRequest{
                source.layer,
                request.frame,
                nullptr,
                source_for_layer,
                request.cache,
                &post_effect_key,
            },
            &processed_source,
            out_steps)) {
        ENGINE_LOG_ERROR(
            "CompositionLayerRenderer::renderLayer - post-process failed for layer %u",
            request.layer->id);
        return false;
    }
    if (!processed_source || !processed_source->isValid()) {
        ENGINE_LOG_ERROR(
            "CompositionLayerRenderer::renderLayer - post-process output invalid for layer %u",
            request.layer->id);
        return false;
    }

    out_output->source_framebuffer = processed_source;
    out_output->composite_state = source.composite_state;
    out_output->composite_state.source_geometry.texture_width =
        static_cast<std::uint32_t>(processed_source->getWidth());
    out_output->composite_state.source_geometry.texture_height =
        static_cast<std::uint32_t>(processed_source->getHeight());
    out_output->composite_state.source_geometry.sample_local_rect =
        out_output->composite_state.source_geometry.full_local_rect;
    out_output->composite_state.source_geometry.clip_local_rect =
        RasterIntRect{0, 0, 0, 0};
    out_output->kind = LayerRenderOutputKind::LayerContent;
    out_output->placement = LayerRenderOutputPlacement::LayerContent;
    if (out_steps) {
        out_steps->push_back(LayerStepResult{
            LayerStepKind::CompositeItem,
            LayerRenderOutputPlacement::LayerContent,
            processed_source,
            nullptr,
            false,
        });
    }
    return true;
}

} // namespace AnimationAPP
