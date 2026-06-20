#pragma once

#include "engine_api.h"
#include "gpu/framebuffer.h"
#include "project/project_document.h"
#include "rendering/renderer_brush_input.h"
#include "rendering/overlays/gizmo_overlay.h"
#include "rendering/raster/raster_tile.h"
#include "rendering/visual_transform.h"

#include <glm.hpp>

#include <cstdint>

namespace AnimationAPP {

class CompositionRenderer;
class Framebuffer;
class LayerCompositePass;
class Renderer;
class RendererBrushInput;
class ThumbnailRenderer;
class ViewportCameraController;
class ViewportOverlay;
class RasterLayerRuntimeTable;

struct TransformOverlayContext {
    Renderer* renderer = nullptr;
    ProjectDocument* project_document = nullptr;
    RasterLayerRuntimeTable* raster_layer_runtimes = nullptr;
    LayerCompositePass* layer_composite_pass = nullptr;
    CompositionRenderer* composition_renderer = nullptr;
    ThumbnailRenderer* thumbnail_renderer = nullptr;
    ViewportCameraController* camera_controller = nullptr;
    int output_width = 0;
    int output_height = 0;
    bool output_valid = false;

    ProjectDocument& projectDocument() const { return *project_document; }
    RasterLayerRuntimeTable& rasterLayerRuntimes() const { return *raster_layer_runtimes; }
    LayerCompositePass& layerCompositePass() const { return *layer_composite_pass; }
    CompositionRenderer& compositionRenderer() const { return *composition_renderer; }
    ThumbnailRenderer& thumbnailRenderer() const { return *thumbnail_renderer; }
    ViewportCameraController& cameraController() const { return *camera_controller; }
    int outputWidth() const { return output_width; }
    int outputHeight() const { return output_height; }
    bool outputValid() const { return output_valid; }
    void requestCompositionRender() const;
    void requestOverlayRender() const;
};

class TransformOverlayController {
public:
    bool setSettings(
        TransformOverlayContext& context,
        const EngineTransformOverlaySettings& settings);
    bool routePointerEvent(
        TransformOverlayContext& context,
        const EnginePointerEvent& event);
    bool pickTransformTarget(
        TransformOverlayContext& context,
        float x,
        float y,
        EngineViewportTransformPickResult* out_result);
    bool renderOverlayFrame(TransformOverlayContext& context);

    void releaseContextResources();
    void shutdown();

    bool enabled() const { return m_settings.enabled != 0u; }
    const EngineTransformOverlaySettings& settings() const { return m_settings; }

private:
    struct RectTransformDragState {
        bool active = false;
        std::uint32_t composition_id = 0u;
        std::uint32_t layer_id = 0u;
        DrawingId drawing_id = kInvalidDrawingId;
        bool source_instance_target = false;
        LayerRenderTransform render_transform = {};
        TransformOverlayRectTarget target = TransformOverlayRectTarget::None;
        LayerTransform start_transform = {};
        float start_output_x = 0.0f;
        float start_output_y = 0.0f;
        float start_composition_x = 0.0f;
        float start_composition_y = 0.0f;
        float fixed_local_x = 0.0f;
        float fixed_local_y = 0.0f;
        float dragged_local_x = 0.0f;
        float dragged_local_y = 0.0f;
        float fixed_composition_x = 0.0f;
        float fixed_composition_y = 0.0f;
    };

    struct GizmoTransformDragState {
        bool active = false;
        std::uint32_t composition_id = 0u;
        std::uint32_t layer_id = 0u;
        DrawingId drawing_id = kInvalidDrawingId;
        bool source_instance_target = false;
        LayerRenderTransform render_transform = {};
        LayerTransform start_transform = {};
    };

    bool handleTransformOverlayInteraction(
        TransformOverlayContext& context,
        const TransformOverlayRectInteraction& interaction);
    bool handleTransformGizmoInteraction(
        TransformOverlayContext& context,
        const TransformOverlayGizmoInteraction& interaction);
    bool beginRectTransformDrag(
        TransformOverlayContext& context,
        const TransformOverlayRectInteraction& interaction);
    bool updateRectTransformDrag(
        TransformOverlayContext& context,
        const TransformOverlayRectInteraction& interaction);
    bool endRectTransformDrag();
    bool cancelRectTransformDrag(TransformOverlayContext& context);
    bool beginGizmoTransformDrag(TransformOverlayContext& context);
    bool updateGizmoTransformDrag(
        TransformOverlayContext& context,
        const TransformOverlayGizmoInteraction& interaction);
    bool endGizmoTransformDrag();
    bool cancelGizmoTransformDrag(TransformOverlayContext& context);
    bool mapOutputPointToComposition(
        const TransformOverlayContext& context,
        float output_x,
        float output_y,
        bool clamp_to_bounds,
        float* out_composition_x,
        float* out_composition_y) const;
    bool snapTransformPointToCompositionBounds(
        const TransformOverlayContext& context,
        const Composition& composition,
        bool snap_x,
        bool snap_y,
        float* composition_x,
        float* composition_y) const;
    bool snapRectMoveToCompositionBounds(
        const TransformOverlayContext& context,
        const Composition& composition,
        const Layer& layer,
        const LayerTransform& transform,
        LayerTransform* in_out_transform) const;
    bool resolveActiveTransformLayer(
        TransformOverlayContext& context,
        Composition** out_composition,
        Layer** out_layer,
        DrawingId* out_drawing_id,
        LayerRenderTransform* out_render_transform);
    bool applyResolvedTransform(
        TransformOverlayContext& context,
        Composition& composition,
        Layer& layer,
        DrawingId drawing_id,
        bool source_instance_target,
        const LayerTransform& transform);
    static bool resolveRectHandleLocalPoint(
        TransformOverlayRectTarget target,
        const RasterIntRect& source_bounds,
        float* out_local_x,
        float* out_local_y);

    EngineTransformOverlaySettings m_settings =
        engine_transform_overlay_settings_defaults_v1();
    RectTransformDragState m_rectTransformDragState;
    GizmoTransformDragState m_gizmoTransformDragState;
    Framebuffer m_sourceGeometryScratch;
};

} // namespace AnimationAPP
