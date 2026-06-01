#pragma once

#include "engine_api.h"
#include "project/project_document.h"
#include "rendering/overlays/gizmo_overlay.h"
#include "rendering/passes/alpha_bounds_gpu_reducer.h"
#include "rendering/raster/raster_tile.h"

#include <glm.hpp>

#include <cstdint>

namespace AnimationAPP {

class CompositionRenderer;
class Framebuffer;
class FrameCacheInvalidator;
class LayerCompositePass;
class RendererBrushInput;
class RendererBrushInputHost;
class ThumbnailRenderer;
class ViewportCameraController;
class ViewportOverlay;
class RasterLayerRuntimeTable;

class TransformOverlayHost {
public:
    virtual ~TransformOverlayHost() = default;

    virtual ProjectDocument& transformProjectDocument() = 0;
    virtual const ProjectDocument& transformProjectDocument() const = 0;
    virtual RasterLayerRuntimeTable& transformRasterLayerRuntimes() = 0;
    virtual CompositionRenderer& transformCompositionRenderer() = 0;
    virtual ThumbnailRenderer& transformThumbnailRenderer() = 0;
    virtual LayerCompositePass& transformLayerCompositePass() = 0;
    virtual ViewportCameraController& transformCameraController() = 0;
    virtual const ViewportCameraController& transformCameraController() const = 0;
    virtual ViewportOverlay& transformViewportOverlay() = 0;
    virtual RendererBrushInput& transformBrushInput() = 0;
    virtual RendererBrushInputHost& transformBrushInputHost() = 0;
    virtual bool transformOutputValid() const = 0;
    virtual int transformOutputWidth() const = 0;
    virtual int transformOutputHeight() const = 0;
    virtual Framebuffer& transformOutputFramebuffer() = 0;
    virtual FrameCacheInvalidator& transformFrameCacheInvalidator() = 0;
    virtual void transformRequestFrame() = 0;
};

class TransformOverlayController {
public:
    bool setSettings(
        TransformOverlayHost& host,
        const EngineTransformOverlaySettings& settings);
    bool routePointerEvent(
        TransformOverlayHost& host,
        const EnginePointerEvent& event);
    bool renderOverlayFrame(TransformOverlayHost& host);

    void releaseContextResources();
    void shutdown();

    bool enabled() const { return m_settings.enabled != 0u; }
    const EngineTransformOverlaySettings& settings() const { return m_settings; }

private:
    struct RectTransformDragState {
        bool active = false;
        std::uint32_t composition_id = 0u;
        std::uint32_t layer_id = 0u;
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
        std::int64_t source_frame_index = 0;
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
        TransformOverlayHost& host,
        const TransformOverlayRectInteraction& interaction);
    bool handleTransformGizmoInteraction(
        TransformOverlayHost& host,
        const TransformOverlayGizmoInteraction& interaction);
    bool beginRectTransformDrag(
        TransformOverlayHost& host,
        const TransformOverlayRectInteraction& interaction);
    bool updateRectTransformDrag(
        TransformOverlayHost& host,
        const TransformOverlayRectInteraction& interaction);
    bool endRectTransformDrag();
    bool cancelRectTransformDrag(TransformOverlayHost& host);
    bool beginGizmoTransformDrag(TransformOverlayHost& host);
    bool updateGizmoTransformDrag(
        TransformOverlayHost& host,
        const TransformOverlayGizmoInteraction& interaction);
    bool endGizmoTransformDrag();
    bool cancelGizmoTransformDrag(TransformOverlayHost& host);
    bool buildCompositionOutputMatrix(
        const TransformOverlayHost& host,
        const Composition& composition,
        glm::mat3* out_composition_to_output,
        glm::mat3* out_output_to_composition) const;
    bool mapOutputPointToComposition(
        const TransformOverlayHost& host,
        float output_x,
        float output_y,
        bool clamp_to_bounds,
        float* out_composition_x,
        float* out_composition_y) const;
    bool snapTransformPointToCompositionBounds(
        const TransformOverlayHost& host,
        const Composition& composition,
        bool snap_x,
        bool snap_y,
        float* composition_x,
        float* composition_y) const;
    bool snapRectMoveToCompositionBounds(
        const TransformOverlayHost& host,
        const Composition& composition,
        const LayerTransform& transform,
        std::uint32_t source_width,
        std::uint32_t source_height,
        const RasterIntRect& source_bounds,
        LayerTransform* in_out_transform) const;
    bool resolveActiveTransformLayer(
        TransformOverlayHost& host,
        Composition** out_composition,
        Layer** out_layer,
        std::uint32_t* out_source_width,
        std::uint32_t* out_source_height,
        RasterIntRect* out_source_bounds = nullptr);
    bool resolveTransformOverlaySourceBounds(
        TransformOverlayHost& host,
        const Composition& composition,
        const Layer& layer,
        std::uint32_t source_width,
        std::uint32_t source_height,
        RasterIntRect* out_source_bounds);
    bool applyLayerTransformWithCacheInvalidation(
        TransformOverlayHost& host,
        Composition& composition,
        Layer& layer,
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
