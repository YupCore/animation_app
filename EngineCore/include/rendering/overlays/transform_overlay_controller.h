#pragma once

#include "engine_api.h"
#include "project/project_document.h"
#include "rendering/renderer_brush_input.h"
#include "rendering/overlays/gizmo_overlay.h"
#include "rendering/passes/alpha_bounds_gpu_reducer.h"
#include "rendering/raster/raster_tile.h"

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
    CompositionRenderer* composition_renderer = nullptr;
    ViewportCameraController* camera_controller = nullptr;
    int output_width = 0;
    int output_height = 0;
    bool output_valid = false;

    ProjectDocument& projectDocument() const { return *project_document; }
    CompositionRenderer& compositionRenderer() const { return *composition_renderer; }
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
        bool cel_target = false;
        std::uint32_t source_width = 0u;
        std::uint32_t source_height = 0u;
        RasterIntRect source_bounds = {0, 0, 0, 0};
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
        bool cel_target = false;
        std::uint32_t source_width = 0u;
        std::uint32_t source_height = 0u;
        LayerTransform start_transform = {};
    };

    struct TransformContentBoundsCacheKey {
        std::uintptr_t layer_identity = 0u;
        std::uint32_t composition_id = 0u;
        std::uint32_t layer_id = 0u;
        std::uint32_t source_width = 0u;
        std::uint32_t source_height = 0u;
        std::uint32_t source_kind = 0u;
        std::uint64_t source_id = 0u;
        std::int64_t source_frame_units = 0;
        std::uint64_t source_revision = 0u;
        std::uint64_t layer_content_revision = 0u;
        std::uint64_t layer_effect_revision = 0u;
        std::uint64_t layer_mask_revision = 0u;
    };

    struct TransformContentBoundsCacheEntry {
        bool valid = false;
        TransformContentBoundsCacheKey key = {};
        RasterIntRect bounds = {0, 0, 0, 0};
        bool has_content_pixels = false;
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
    bool buildCompositionOutputMatrix(
        const TransformOverlayContext& context,
        const Composition& composition,
        glm::mat3* out_composition_to_output,
        glm::mat3* out_output_to_composition) const;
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
        const LayerTransform& transform,
        std::uint32_t source_width,
        std::uint32_t source_height,
        const RasterIntRect& source_bounds,
        LayerTransform* in_out_transform) const;
    bool resolveActiveTransformLayer(
        TransformOverlayContext& context,
        Composition** out_composition,
        Layer** out_layer,
        DrawingId* out_drawing_id,
        LayerTransform* out_transform,
        std::uint32_t* out_source_width,
        std::uint32_t* out_source_height,
        RasterIntRect* out_source_bounds = nullptr);
    bool resolveTransformOverlaySourceBounds(
        TransformOverlayContext& context,
        const Composition& composition,
        const Layer& layer,
        std::uint32_t source_width,
        std::uint32_t source_height,
        RasterIntRect* out_source_bounds);
    bool applyResolvedTransform(
        TransformOverlayContext& context,
        Composition& composition,
        Layer& layer,
        DrawingId drawing_id,
        bool cel_target,
        const LayerTransform& transform);
    static bool resolveRectHandleLocalPoint(
        TransformOverlayRectTarget target,
        const RasterIntRect& source_bounds,
        float* out_local_x,
        float* out_local_y);
    static bool buildLayerToCompositionMatrixForSource(
        const Layer& layer,
        const Composition& composition,
        std::uint32_t source_width,
        std::uint32_t source_height,
        const LayerTransform* source_transform,
        glm::mat3* out_matrix);
    static bool decomposeLayerToCompositionMatrix(
        const glm::mat3& layer_to_composition,
        const LayerTransform& reference_transform,
        const Composition& composition,
        std::uint32_t source_width,
        std::uint32_t source_height,
        LayerTransform* out_transform);

    EngineTransformOverlaySettings m_settings =
        engine_transform_overlay_settings_defaults_v1();
    RectTransformDragState m_rectTransformDragState;
    GizmoTransformDragState m_gizmoTransformDragState;
    AlphaBoundsGpuReducer m_transformBoundsReducer;
    TransformContentBoundsCacheEntry m_transformContentBoundsCache;
};

} // namespace AnimationAPP
