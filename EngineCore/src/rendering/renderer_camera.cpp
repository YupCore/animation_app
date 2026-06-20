#include "rendering/renderer.h"

#include "common/log.h"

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
    if (!m_presentation.setViewport(x, y, width, height)) {
        ENGINE_LOG_ERROR("Renderer::setViewport - failed to update presentation output");
    }
    requestOverlayRender();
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
    requestOverlayRender();
    return true;
}

bool Renderer::setViewportProxyLevel(RasterProxyLevel level)
{
    if (m_viewportProxyLevel == level) {
        return true;
    }
    m_viewportProxyLevel = level;
    requestCompositionRender();
    return true;
}

bool Renderer::setTransformOverlaySettings(
    const EngineTransformOverlaySettings& settings)
{
    TransformOverlayContext overlay_context = makeTransformOverlayContext();
    return m_transformOverlayController.setSettings(
        overlay_context,
        settings);
}

bool Renderer::pickViewportTransformTarget(
    float x,
    float y,
    EngineViewportTransformPickResult* out_result)
{
    TransformOverlayContext overlay_context = makeTransformOverlayContext();
    return m_transformOverlayController.pickTransformTarget(
        overlay_context,
        x,
        y,
        out_result);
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

bool Renderer::mapOutputPointToComposition(
    float output_x,
    float output_y,
    bool require_inside,
    bool clamp_to_bounds,
    float* out_composition_x,
    float* out_composition_y) const
{
    const int output_width = presentationOutputWidth();
    const int output_height = presentationOutputHeight();
    return m_cameraController.mapOutputPointToComposition(
        output_x,
        output_y,
        output_width,
        output_height,
        require_inside,
        clamp_to_bounds,
        out_composition_x,
        out_composition_y);
}

} // namespace AnimationAPP
