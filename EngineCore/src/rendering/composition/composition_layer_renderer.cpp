#include "rendering/composition/composition_layer_renderer.h"

#include "platform/log.h"
#include "rendering/composition/composition_layer_source_resolver.h"
#include "rendering/composition/layer_post_processor.h"
#include "rendering/layer_render_output.h"

namespace AnimationAPP {

CompositionLayerRenderer::CompositionLayerRenderer(
    CompositionLayerSourceResolver* source_resolver,
    LayerPostProcessor* post_processor)
    : m_source_resolver(source_resolver),
      m_post_processor(post_processor) {}

bool CompositionLayerRenderer::renderLayer(
    const Request& request,
    LayerRenderOutput* out_output) {
    if (!request.document ||
        !request.parent_composition ||
        !request.layer ||
        !out_output ||
        !request.render_child ||
        !m_source_resolver ||
        !m_post_processor) {
        ENGINE_LOG_ERROR(
            "CompositionLayerRenderer::renderLayer - invalid request or renderer dependencies");
        return false;
    }

    *out_output = {};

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
    if (!request.render_child(
            *source.source_composition,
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

    const Framebuffer* processed_source = nullptr;
    if (!m_post_processor->process(
            LayerPostProcessRequest{
                source.layer,
                nullptr,
                child_output,
            },
            &processed_source)) {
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
    out_output->composite_state.source_texture_width =
        static_cast<std::uint32_t>(processed_source->getWidth());
    out_output->composite_state.source_texture_height =
        static_cast<std::uint32_t>(processed_source->getHeight());
    return true;
}

} // namespace AnimationAPP
