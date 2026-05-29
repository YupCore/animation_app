#include "rendering/renderer.h"

#include "platform/log.h"

namespace AnimationAPP
{

void Renderer::setViewport(int x, int y, int width, int height)
{
    if (width <= 0 || height <= 0) {
        ENGINE_LOG(
            "Renderer::setViewport - Invalid dimensions: %dx%d",
            width,
            height);
        return;
    }

    const bool size_unchanged =
        width == m_viewportWidth &&
        height == m_viewportHeight;
    if (size_unchanged && m_presentation.outputValid()) {
        m_viewportOverlay.setViewport(width, height);
        m_presentation.setViewport(x, y, width, height);
        return;
    }

    m_viewportWidth = width;
    m_viewportHeight = height;
    m_viewportOverlay.setViewport(width, height);
    m_brushInput.markOverlayDirty();
    if (!m_presentation.setViewport(x, y, width, height)) {
        ENGINE_LOG_ERROR("Renderer::setViewport - failed to update presentation output");
    }
}

bool Renderer::setViewportCameraContext(
    const EngineViewportCameraContext& context)
{
    return m_cameraController.setContext(context);
}

bool Renderer::panViewportByOutput(double output_dx, double output_dy)
{
    const int output_width = presentationOutputWidth();
    const int output_height = presentationOutputHeight();
    return m_cameraController.panByOutput(
        output_dx,
        output_dy,
        output_width,
        output_height);
}

bool Renderer::zoomViewportAtOutput(
    double anchor_output_x,
    double anchor_output_y,
    double zoom_factor)
{
    const int output_width = presentationOutputWidth();
    const int output_height = presentationOutputHeight();
    return m_cameraController.zoomAtOutput(
        anchor_output_x,
        anchor_output_y,
        zoom_factor,
        output_width,
        output_height);
}

bool Renderer::resetViewportCamera()
{
    return m_cameraController.reset();
}

bool Renderer::setViewportActualSize()
{
    return m_cameraController.setActualSize();
}

bool Renderer::setViewportSamplingMode(ViewportSamplingMode mode)
{
    if (!m_presentation.setSamplingMode(mode)) {
        return false;
    }
    requestFrame();
    return true;
}

bool Renderer::setTransformOverlaySettings(
    const EngineTransformOverlaySettings& settings)
{
    const bool current_enabled = m_transformOverlaySettings.enabled != 0u;
    const bool current_rect_mode =
        m_transformOverlaySettings.mode ==
        static_cast<std::uint32_t>(ENGINE_TRANSFORM_OVERLAY_MODE_RECT);
    const bool next_enabled = settings.enabled != 0u;
    const bool next_rect_mode =
        settings.mode ==
        static_cast<std::uint32_t>(ENGINE_TRANSFORM_OVERLAY_MODE_RECT);

    if (m_rectTransformDragState.active &&
        (!next_enabled ||
         !next_rect_mode ||
         settings.active_composition_id !=
             m_transformOverlaySettings.active_composition_id ||
         settings.active_layer_id !=
             m_transformOverlaySettings.active_layer_id)) {
        if (!cancelRectTransformDrag()) {
            return false;
        }
    }
    if (m_gizmoTransformDragState.active &&
        (!next_enabled || next_rect_mode ||
         settings.mode != m_transformOverlaySettings.mode ||
         settings.active_composition_id !=
             m_transformOverlaySettings.active_composition_id ||
         settings.active_layer_id != m_transformOverlaySettings.active_layer_id)) {
        if (!cancelGizmoTransformDrag()) {
            return false;
        }
    }
    if (current_enabled && !current_rect_mode && !next_enabled) {
        m_gizmoTransformDragState = GizmoTransformDragState{};
    }
    if (next_enabled) {
        m_brushInput.clearBrushPreview(m_viewportOverlay);
    }
    m_transformOverlaySettings = settings;
    m_viewportOverlay.setTransformOverlaySettings(settings);
    m_brushInput.markOverlayDirty();
    requestFrame();
    return true;
}

bool Renderer::getViewportCameraSnapshot(
    EngineViewportCameraSnapshot* out_snapshot) const
{
    return m_cameraController.getSnapshot(out_snapshot);
}

int Renderer::presentationOutputWidth() const
{
    return m_presentation.outputValid()
        ? m_presentation.outputWidth()
        : m_viewportWidth;
}

int Renderer::presentationOutputHeight() const
{
    return m_presentation.outputValid()
        ? m_presentation.outputHeight()
        : m_viewportHeight;
}

PresentOutputRect Renderer::resolvePresentOutputRect() const
{
    return m_cameraController.resolvePresentOutputRect(
        presentationOutputWidth(),
        presentationOutputHeight());
}

bool Renderer::mapOutputPointerToComposition(
    const EnginePointerEvent& output_event,
    bool require_inside,
    bool clamp_to_bounds,
    EnginePointerEvent* out_composition_event) const
{
    const int output_width = presentationOutputWidth();
    const int output_height = presentationOutputHeight();
    return m_cameraController.mapOutputPointerToComposition(
        output_event,
        output_width,
        output_height,
        require_inside,
        clamp_to_bounds,
        out_composition_event);
}

} // namespace AnimationAPP
