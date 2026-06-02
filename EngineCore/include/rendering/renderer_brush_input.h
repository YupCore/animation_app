#pragma once

#include "engine_api.h"
#include "rendering/overlays/brush_tip_preview.h"
#include "rendering/gl/framebuffer.h"
#include "rendering/raster/paint_edit_session.h"

#include <chrono>

namespace AnimationAPP
{

class CompositionRenderer;
class PaintLayerRuntime;
class ProjectDocument;
class Renderer;
class RasterLayerRuntimeTable;
class ViewportCameraController;
class ViewportOverlay;

struct RendererBrushInputDeps {
    Renderer* renderer = nullptr;
    RasterLayerRuntimeTable* raster_layer_runtimes = nullptr;
    CompositionRenderer* composition_renderer = nullptr;
    ViewportOverlay* viewport_overlay = nullptr;
    int viewport_width = 0;
    int viewport_height = 0;
    int output_width = 0;
    int output_height = 0;
    bool frame_timer_started = false;
    std::chrono::steady_clock::time_point last_frame_time{};

    RasterLayerRuntimeTable& rasterLayerRuntimes() const { return *raster_layer_runtimes; }
    CompositionRenderer& compositionRenderer() const { return *composition_renderer; }
    ViewportOverlay& viewportOverlay() const { return *viewport_overlay; }
};

class Renderer;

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
