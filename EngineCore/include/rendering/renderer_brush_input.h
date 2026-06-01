#pragma once

#include "engine_api.h"
#include "rendering/overlays/brush_tip_preview.h"
#include "rendering/gl/framebuffer.h"
#include "rendering/raster/paint_edit_session.h"

namespace AnimationAPP
{

class Renderer;
class PaintLayerRuntime;
class ViewportOverlay;

class RendererBrushInput {
public:
    void shutdown();
    void releaseContextResources();
    void reset(ViewportOverlay& overlay);
    void clearBrushPreview(ViewportOverlay& overlay);

    bool routePointerToActiveRasterLayer(Renderer& renderer, const EnginePointerEvent& event);
    bool buildActiveBrushTipPreview(Renderer& renderer, BrushTipPreview* out_preview);

    bool isDrawing() const { return m_paintEditSession.isDrawing(); }
    bool penDown() const { return m_paintEditSession.penDown(); }
    bool inputStrokeDirty() const { return m_inputStrokeDirty; }
    bool overlayDirty() const { return m_overlayDirty; }
    void markOverlayDirty() { m_overlayDirty = true; }
    void clearDirtyState();

    PaintEditSession& editSession() { return m_paintEditSession; }
    const PaintEditSession& editSession() const { return m_paintEditSession; }

private:
    bool prepareActiveLayerBrushUnderlay(Renderer& renderer, PaintLayerRuntime& active_runtime);

    Framebuffer m_activeLayerUnderlayFBO;
    PaintEditSession m_paintEditSession;
    EnginePointerEvent m_lastBrushPreviewEvent{};
    bool m_hasBrushPreviewEvent = false;
    bool m_inputStrokeDirty = false;
    bool m_overlayDirty = false;
};

} // namespace AnimationAPP
