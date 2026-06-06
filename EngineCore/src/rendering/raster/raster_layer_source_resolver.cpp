#include "rendering/raster/raster_layer_source_resolver.h"

#include "rendering/raster/paint_layer_runtime.h"
#include "rendering/visual_transform.h"

#include <utility>

namespace AnimationAPP {

namespace {

bool build_raster_render_transform(
    const Composition& composition,
    const Layer& layer,
    FrameTime frame,
    DrawingId drawing_id,
    LayerRenderTransform* out_transform) {
    if (!out_transform) {
        return false;
    }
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

bool has_tiled_runtime_source(const RasterLayerRuntimeState& runtime) {
    return runtime.tiled_runtime &&
           runtime.tiled_runtime->isInitialized() &&
           runtime.tiled_runtime->tileCount() > 0u;
}

enum class WorkspaceFramebufferStatus : std::uint8_t {
    kUnavailable = 0u,
    kReady = 1u,
    kInvalid = 2u,
};

WorkspaceFramebufferStatus resolve_workspace_framebuffer_source(
    const RasterLayerRuntimeState& runtime,
    bool allow_idle_workspace_fallback,
    const Framebuffer** out_source_framebuffer) {
    if (out_source_framebuffer) {
        *out_source_framebuffer = nullptr;
    }
    if (!runtime.paint_workspace ||
        runtime.paint_workspace->usesBoundedWorkspace()) {
        return WorkspaceFramebufferStatus::kUnavailable;
    }

    const bool prefer_workspace =
        runtime.paint_workspace->isDrawing() ||
        (allow_idle_workspace_fallback && !has_tiled_runtime_source(runtime));
    if (!prefer_workspace) {
        return WorkspaceFramebufferStatus::kUnavailable;
    }

    const Framebuffer* source_framebuffer = runtime.paint_workspace->getDisplayFramebuffer();
    if (!source_framebuffer || !source_framebuffer->isValid()) {
        return WorkspaceFramebufferStatus::kInvalid;
    }
    if (out_source_framebuffer) {
        *out_source_framebuffer = source_framebuffer;
    }
    return WorkspaceFramebufferStatus::kReady;
}

} // namespace

RasterLayerSourceResolver::RasterLayerSourceResolver(
    LayerCompositePass* layer_composite_pass)
    : m_tiled_layer_assembler(layer_composite_pass) {}

bool RasterLayerSourceResolver::resolveLayer(
    const Composition& composition,
    const Layer& layer,
    const RasterLayerRuntimeLookup& runtime_lookup,
    FrameTime frame,
    RasterLayerSourceResult* out_source) const {
    if (!out_source) {
        return false;
    }

    const RasterLayer* canonical = raster_content(layer);
    if (!canonical) {
        return false;
    }
    if (!layer.frame_range.contains(frame)) {
        *out_source = RasterLayerSourceResult{};
        return true;
    }
    if (canonical->width == 0u || canonical->height == 0u) {
        return false;
    }

    RasterLayerSourceResult result;
    result.layer = &layer;
    result.identity.composition_id = composition.id;
    result.identity.layer_id = layer.id;
    result.identity.frame_index = frame.frame_index;

    DrawingId current_drawing_id = kInvalidDrawingId;
    if (!resolve_raster_drawing_for_frame(*canonical, frame, &current_drawing_id) ||
        current_drawing_id == kInvalidDrawingId) {
        LayerRenderTransform state;
        if (!build_raster_render_transform(
                composition,
                layer,
                frame,
                kInvalidDrawingId,
                &state)) {
            return false;
        }
        result.composite_state = state;
        *out_source = std::move(result);
        return true;
    }

    LayerRenderTransform state;
    if (!build_raster_render_transform(
            composition,
            layer,
            frame,
            current_drawing_id,
            &state)) {
        return false;
    }
    result.composite_state = state;

    const RasterLayerRuntimeState* runtime =
        runtime_lookup.find(composition.id, layer.id, current_drawing_id);
    if (!runtime) {
        return false;
    }
    const bool has_tiled_source = has_tiled_runtime_source(*runtime);
    const bool has_paint_source =
        runtime->paint_workspace && runtime->paint_workspace->isValid();
    if (!has_tiled_source && !has_paint_source) {
        *out_source = std::move(result);
        return true;
    }
    if (runtime->width != resolved_geometry_full_width(state.source_geometry) ||
        runtime->height != resolved_geometry_full_height(state.source_geometry)) {
        return false;
    }

    result.runtime_state = runtime;
    result.identity.drawing_id = current_drawing_id;
    *out_source = std::move(result);
    return true;
}

bool RasterLayerSourceResolver::resolveCurrentFramebuffer(
    std::size_t render_depth,
    const RasterLayerSourceResult& source,
    bool allow_invalid_workspace_source,
    const Framebuffer** out_source_framebuffer) {
    if (!source.runtime_state) {
        if (out_source_framebuffer) {
            *out_source_framebuffer = nullptr;
        }
        return true;
    }
    return resolveRuntimeFramebuffer(
        render_depth,
        *source.runtime_state,
        source.identity.layer_id,
        source.identity.drawing_id,
        allow_invalid_workspace_source,
        out_source_framebuffer);
}

bool RasterLayerSourceResolver::resolveDrawingFramebuffer(
    std::size_t render_depth,
    const RasterLayerRuntimeLookup& runtime_lookup,
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    DrawingId drawing_id,
    bool allow_invalid_workspace_source,
    const Framebuffer** out_source_framebuffer) {
    const RasterLayerRuntimeState* runtime =
        runtime_lookup.find(composition_id, layer_id, drawing_id);
    if (!runtime) {
        if (out_source_framebuffer) {
            *out_source_framebuffer = nullptr;
        }
        return true;
    }
    return resolveRuntimeFramebuffer(
        render_depth,
        *runtime,
        layer_id,
        drawing_id,
        allow_invalid_workspace_source,
        out_source_framebuffer);
}

bool RasterLayerSourceResolver::resolveRuntimeFramebuffer(
    std::size_t render_depth,
    const RasterLayerRuntimeState& runtime,
    std::uint32_t layer_id,
    DrawingId drawing_id,
    bool allow_invalid_workspace_source,
    const Framebuffer** out_source_framebuffer) {
    if (!out_source_framebuffer) {
        return false;
    }
    *out_source_framebuffer = nullptr;

    const Framebuffer* workspace_source = nullptr;
    const WorkspaceFramebufferStatus live_workspace_status =
        resolve_workspace_framebuffer_source(runtime, false, &workspace_source);
    if (live_workspace_status == WorkspaceFramebufferStatus::kReady) {
        *out_source_framebuffer = workspace_source;
        return true;
    }
    if (live_workspace_status == WorkspaceFramebufferStatus::kInvalid) {
        return allow_invalid_workspace_source;
    }

    if (has_tiled_runtime_source(runtime)) {
        if (!m_tiled_layer_assembler.assembleSource(
                render_depth,
                runtime,
                layer_id,
                drawing_id,
                out_source_framebuffer)) {
            return false;
        }
        return true;
    }

    const WorkspaceFramebufferStatus fallback_workspace_status =
        resolve_workspace_framebuffer_source(runtime, true, &workspace_source);
    if (fallback_workspace_status == WorkspaceFramebufferStatus::kReady) {
        *out_source_framebuffer = workspace_source;
        return true;
    }
    return fallback_workspace_status != WorkspaceFramebufferStatus::kInvalid ||
           allow_invalid_workspace_source;
}

void RasterLayerSourceResolver::shutdown() {
    m_tiled_layer_assembler.shutdown();
}

LayerRenderTransform RasterLayerSourceResolver::compositeStateForFramebuffer(
    LayerRenderTransform state,
    const Framebuffer& source_framebuffer) {
    state.source_geometry.sample_local_rect = RasterIntRect{
        0,
        0,
        source_framebuffer.getWidth(),
        source_framebuffer.getHeight(),
    };
    state.source_geometry.texture_width =
        static_cast<std::uint32_t>(source_framebuffer.getWidth());
    state.source_geometry.texture_height =
        static_cast<std::uint32_t>(source_framebuffer.getHeight());
    state.source_geometry.clip_local_rect = RasterIntRect{0, 0, 0, 0};
    return state;
}

} // namespace AnimationAPP
