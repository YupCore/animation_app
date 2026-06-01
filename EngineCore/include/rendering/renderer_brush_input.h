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

class RendererBrushInputHost {
public:
    virtual ~RendererBrushInputHost() = default;

    virtual ProjectDocument& brushInputProjectDocument() = 0;
    virtual const ProjectDocument& brushInputProjectDocument() const = 0;
    virtual RasterLayerRuntimeTable& brushInputRasterLayerRuntimes() = 0;
    virtual const RasterLayerRuntimeTable& brushInputRasterLayerRuntimes() const = 0;
    virtual CompositionRenderer& brushInputCompositionRenderer() = 0;
    virtual const ViewportCameraController& brushInputCameraController() const = 0;
    virtual ViewportOverlay& brushInputViewportOverlay() = 0;

    virtual int brushInputViewportWidth() const = 0;
    virtual int brushInputViewportHeight() const = 0;
    virtual int brushInputOutputWidth() const = 0;
    virtual int brushInputOutputHeight() const = 0;
    virtual bool brushInputFrameTimerStarted() const = 0;
    virtual std::chrono::steady_clock::time_point brushInputLastFrameTime() const = 0;

    virtual bool brushInputEnsureActivePaintLayerRuntimeForEdit() = 0;
    virtual bool brushInputMapOutputPointerToComposition(
        const EnginePointerEvent& output_event,
        bool require_inside,
        bool clamp_to_bounds,
        EnginePointerEvent* out_composition_event) const = 0;
    virtual bool brushInputFinalizeCommittedBrushStroke(
        PaintLayerRuntime& active_runtime) = 0;
    virtual void brushInputResetEditPreviewState() = 0;
};

class RendererBrushInput {
public:
    void shutdown();
    void releaseContextResources();
    void reset(ViewportOverlay& overlay);
    void clearBrushPreview(ViewportOverlay& overlay);

    bool routePointerToActiveRasterLayer(
        RendererBrushInputHost& host,
        const EnginePointerEvent& event);
    bool buildActiveBrushTipPreview(
        RendererBrushInputHost& host,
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
        RendererBrushInputHost& host,
        PaintLayerRuntime& active_runtime);

    Framebuffer m_activeLayerUnderlayFBO;
    PaintEditSession m_paintEditSession;
    EnginePointerEvent m_lastBrushPreviewEvent{};
    bool m_hasBrushPreviewEvent = false;
    bool m_inputStrokeDirty = false;
    bool m_overlayDirty = false;
};

} // namespace AnimationAPP
