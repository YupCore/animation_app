#include "rendering/raster/raster_layer_renderer.h"

#include "platform/log.h"
#include "rendering/composition/layer_post_processor.h"
#include "rendering/overlays/overlay_planner.h"
#include "rendering/raster/raster_layer_source_resolver.h"

#include <algorithm>

namespace AnimationAPP {

RasterLayerRenderer::RasterLayerRenderer(
    RasterLayerSourceResolver* source_resolver,
    LayerPostProcessor* post_processor,
    OverlayPlanner* overlay_planner)
    : m_source_resolver(source_resolver),
      m_post_processor(post_processor),
      m_overlay_planner(overlay_planner) {}

bool RasterLayerRenderer::renderLayer(
    const Request& request,
    std::vector<LayerRenderOutput>* out_outputs) {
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
        LayerRenderOutput output;
        if (!buildLayerOutput(source, *resolved_source, &output)) {
            return false;
        }
        out_outputs->push_back(output);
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
        }
    }

    return true;
}

bool RasterLayerRenderer::buildLayerOutput(
    const RasterLayerSourceResult& source,
    const Framebuffer& source_framebuffer,
    LayerRenderOutput* out_output) const {
    if (!out_output || !m_post_processor) {
        return false;
    }

    const Framebuffer* processed_source = nullptr;
    if (!m_post_processor->process(
            LayerPostProcessRequest{
                source.layer,
                &source,
                &source_framebuffer,
            },
            &processed_source)) {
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
    return true;
}

} // namespace AnimationAPP
