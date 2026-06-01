#include "rendering/overlays/viewport_overlay.h"

#include "platform/log.h"

#include <algorithm>

namespace AnimationAPP {

bool ViewportOverlay::initialize() {
    shutdown();

    if (!m_brushTipPreviewPass.initialize()) {
        ENGINE_LOG_ERROR("ViewportOverlay::initialize - brush tip preview pass init failed");
        m_initialized = false;
        return false;
    }
    if (!m_gizmoOverlay.initialize()) {
        ENGINE_LOG_ERROR("ViewportOverlay::initialize - gizmo overlay init failed");
        m_brushTipPreviewPass.shutdown();
        m_initialized = false;
        return false;
    }

    m_initialized = true;
    return true;
}

void ViewportOverlay::shutdown() {
    m_gizmoOverlay.shutdown();
    m_brushTipPreviewPass.shutdown();
    m_brushTipPreview = BrushTipPreview{};
    m_initialized = false;
}

void ViewportOverlay::setViewport(int width, int height) {
    m_viewportWidth = (std::max)(0, width);
    m_viewportHeight = (std::max)(0, height);
    m_gizmoOverlay.setViewport(m_viewportWidth, m_viewportHeight);
}

TransformOverlayRectInteraction ViewportOverlay::submitPointerEvent(
    const EnginePointerEvent& event,
    float output_x,
    float output_y) {
    return m_gizmoOverlay.submitPointerEvent(event, output_x, output_y);
}

void ViewportOverlay::setTransformOverlaySettings(
    const EngineTransformOverlaySettings& settings) {
    m_gizmoOverlay.setTransformOverlaySettings(settings);
}

void ViewportOverlay::setTransformRectGeometry(
    const TransformOverlayRectGeometry& geometry) {
    m_gizmoOverlay.setTransformRectGeometry(geometry);
}

void ViewportOverlay::setTransformGizmoGeometry(
    const TransformOverlayGizmoGeometry& geometry) {
    m_gizmoOverlay.setTransformGizmoGeometry(geometry);
}

TransformOverlayGizmoInteraction ViewportOverlay::consumeTransformGizmoInteraction() {
    return m_gizmoOverlay.consumeGizmoInteraction();
}

bool ViewportOverlay::wantsPointerCapture() const {
    return m_gizmoOverlay.wantsPointerCapture();
}

void ViewportOverlay::setBrushTipPreview(const BrushTipPreview& preview) {
    m_brushTipPreview = preview;
}

void ViewportOverlay::clearBrushTipPreview() {
    m_brushTipPreview = BrushTipPreview{};
}

void ViewportOverlay::render(Framebuffer& output_target, const Framebuffer* underlay_target) {
    if (!m_initialized) {
        return;
    }
    if (!output_target.isValid()) {
        return;
    }

    const int display_width = m_viewportWidth > 0 ? m_viewportWidth : output_target.getWidth();
    const int display_height = m_viewportHeight > 0 ? m_viewportHeight : output_target.getHeight();
    if (display_width <= 0 || display_height <= 0) {
        return;
    }

    if (!m_brushTipPreviewPass.render(output_target, m_brushTipPreview, underlay_target)) {
        ENGINE_LOG_ERROR("ViewportOverlay::render - brush tip preview failed");
    }

    m_gizmoOverlay.render(output_target);
}

} // namespace AnimationAPP
