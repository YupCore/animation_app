#pragma once

#include "engine_api.h"
#include "rendering/overlays/brush_tip_preview.h"
#include "rendering/overlays/brush_tip_preview_pass.h"
#include "rendering/overlays/gizmo_overlay.h"
#include "rendering/gl/framebuffer.h"

namespace AnimationAPP {

class ViewportOverlay {
public:
    bool initialize();
    void shutdown();

    void setViewport(int width, int height);
    TransformOverlayRectInteraction submitPointerEvent(
        const EnginePointerEvent& event,
        float output_x,
        float output_y);
    void setTransformOverlaySettings(
        const EngineTransformOverlaySettings& settings);
    void setTransformRectGeometry(
        const TransformOverlayRectGeometry& geometry);
    void setTransformGizmoGeometry(
        const TransformOverlayGizmoGeometry& geometry);
    TransformOverlayGizmoInteraction consumeTransformGizmoInteraction();
    bool wantsPointerCapture() const;
    void setBrushTipPreview(const BrushTipPreview& preview);
    void clearBrushTipPreview();
    void render(Framebuffer& output_target, const Framebuffer* underlay_target = nullptr);

private:
    int m_viewportWidth = 0;
    int m_viewportHeight = 0;
    bool m_initialized = false;
    BrushTipPreviewPass m_brushTipPreviewPass;
    BrushTipPreview m_brushTipPreview;
    GizmoOverlay m_gizmoOverlay;
};

} // namespace AnimationAPP
