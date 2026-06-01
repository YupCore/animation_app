#pragma once

#include "engine_api.h"
#include "rendering/overlays/brush_tip_preview.h"
#include "rendering/gl/framebuffer.h"
#include "rendering/raster/paint_edit_session.h"

#include <chrono>

namespace AnimationAPP
{

class CompositionRenderer;
class ProjectDocument;
class PaintLayerRuntime;
class RasterLayerRuntimeTable;
class ViewportCameraController;
class ViewportOverlay;

struct RendererBrushInputDeps {
    ProjectDocument* project_document = nullptr;
    RasterLayerRuntimeTable* raster_layer_runtimes = nullptr;
    CompositionRenderer* composition_renderer = nullptr;
    const ViewportCameraController* camera_controller = nullptr;
    ViewportOverlay* viewport_overlay = nullptr;
    int viewport_width = 0;
    int viewport_height = 0;
    int output_width = 0;
    int output_height = 0;
    bool frame_timer_started = false;
    std::chrono::steady_clock::time_point last_frame_time{};
    void* user_data = nullptr;
    bool (*ensure_active_paint_layer_runtime_for_edit)(void* user_data) = nullptr;
    bool (*map_output_pointer_to_composition)(
        const void* user_data,
        const EnginePointerEvent& output_event,
        bool require_inside,
        bool clamp_to_bounds,
        EnginePointerEvent* out_composition_event) = nullptr;
    bool (*finalize_committed_brush_stroke)(
        void* user_data,
        PaintLayerRuntime& active_runtime) = nullptr;
    void (*reset_edit_preview_state)(void* user_data) = nullptr;

    ProjectDocument& projectDocument() const { return *project_document; }
    RasterLayerRuntimeTable& rasterLayerRuntimes() const { return *raster_layer_runtimes; }
    CompositionRenderer& compositionRenderer() const { return *composition_renderer; }
    const ViewportCameraController& cameraController() const { return *camera_controller; }
    ViewportOverlay& viewportOverlay() const { return *viewport_overlay; }

    bool ensureActivePaintLayerRuntimeForEdit() const
    {
        return ensure_active_paint_layer_runtime_for_edit &&
               ensure_active_paint_layer_runtime_for_edit(user_data);
    }

    bool mapOutputPointerToComposition(
        const EnginePointerEvent& output_event,
        bool require_inside,
        bool clamp_to_bounds,
        EnginePointerEvent* out_composition_event) const
    {
        return map_output_pointer_to_composition &&
               map_output_pointer_to_composition(
                   user_data,
                   output_event,
                   require_inside,
                   clamp_to_bounds,
                   out_composition_event);
    }

    bool finalizeCommittedBrushStroke(PaintLayerRuntime& active_runtime) const
    {
        return finalize_committed_brush_stroke &&
               finalize_committed_brush_stroke(user_data, active_runtime);
    }

    void resetEditPreviewState() const
    {
        if (reset_edit_preview_state) {
            reset_edit_preview_state(user_data);
        }
    }
};

class RendererBrushInput {
public:
    void shutdown();
    void releaseContextResources();
    void reset(ViewportOverlay& overlay);
    void clearBrushPreview(ViewportOverlay& overlay);

    bool routePointerToActiveRasterLayer(
        RendererBrushInputDeps& deps,
        const EnginePointerEvent& event);
    bool buildActiveBrushTipPreview(
        const RendererBrushInputDeps& deps,
        BrushTipPreview* out_preview);

    bool isDrawing() const { return m_paintEditSession.isDrawing(); }
    bool penDown() const { return m_paintEditSession.penDown(); }
    bool inputStrokeDirty() const { return m_inputStrokeDirty; }
    bool overlayDirty() const { return m_overlayDirty; }
    void markOverlayDirty() { m_overlayDirty = true; }
    void clearDirtyState();

    PaintEditSession& editSession() { return m_paintEditSession; }
    const PaintEditSession& editSession() const { return m_paintEditSession; }

private:
    bool prepareActiveLayerBrushUnderlay(
        RendererBrushInputDeps& deps,
        PaintLayerRuntime& active_runtime);

    Framebuffer m_activeLayerUnderlayFBO;
    PaintEditSession m_paintEditSession;
    EnginePointerEvent m_lastBrushPreviewEvent{};
    bool m_hasBrushPreviewEvent = false;
    bool m_inputStrokeDirty = false;
    bool m_overlayDirty = false;
};

} // namespace AnimationAPP
