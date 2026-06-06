#include "rendering/viewport_camera_controller.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace AnimationAPP {
namespace {

std::uint32_t to_engine_viewport_zoom_mode(ViewportZoomMode mode) {
    switch (mode) {
        case ViewportZoomMode::Manual:
            return static_cast<std::uint32_t>(ENGINE_VIEWPORT_ZOOM_MODE_MANUAL);
        case ViewportZoomMode::Fit:
        default:
            return static_cast<std::uint32_t>(ENGINE_VIEWPORT_ZOOM_MODE_FIT);
    }
}

}  // namespace

bool ViewportCameraController::setContext(
    const EngineViewportCameraContext& context)
{
    if (context.viewport_width == 0u ||
        context.viewport_height == 0u ||
        context.composition_width == 0u ||
        context.composition_height == 0u ||
        !std::isfinite(context.device_pixel_ratio) ||
        context.device_pixel_ratio <= 0.0f) {
        return false;
    }

    const ViewportSizeD next_viewport_size{
        static_cast<double>(context.viewport_width),
        static_cast<double>(context.viewport_height)};
    const ViewportSizeD next_composition_size{
        static_cast<double>(context.composition_width),
        static_cast<double>(context.composition_height)};
    const double next_device_pixel_ratio =
        static_cast<double>(context.device_pixel_ratio);
    const bool changed =
        !m_hasState ||
        m_viewportSize.width != next_viewport_size.width ||
        m_viewportSize.height != next_viewport_size.height ||
        m_compositionSize.width != next_composition_size.width ||
        m_compositionSize.height != next_composition_size.height ||
        m_devicePixelRatio != next_device_pixel_ratio;

    m_viewportSize = next_viewport_size;
    m_compositionSize = next_composition_size;
    m_devicePixelRatio = next_device_pixel_ratio;
    if (!m_hasState) {
        m_transform = ViewportTransformState{};
        m_hasState = true;
    }
    if (changed) {
        m_dirty = true;
    }
    return true;
}

bool ViewportCameraController::panByOutput(
    double output_dx,
    double output_dy,
    int output_width,
    int output_height)
{
    if (!m_hasState ||
        !std::isfinite(output_dx) ||
        !std::isfinite(output_dy)) {
        return false;
    }
    if (output_dx == 0.0 && output_dy == 0.0) {
        return true;
    }

    double output_scale_x = 0.0;
    double output_scale_y = 0.0;
    if (!resolveOutputScale(
            output_width,
            output_height,
            &output_scale_x,
            &output_scale_y)) {
        return false;
    }

    const ViewportVec2 viewport_delta{
        output_dx / (m_devicePixelRatio * output_scale_x),
        output_dy / (m_devicePixelRatio * output_scale_y)};
    const bool changed = pan_viewport_by(
        viewport_delta,
        m_viewportSize,
        m_compositionSize,
        &m_transform);
    if (changed) {
        m_dirty = true;
    }
    return true;
}

bool ViewportCameraController::zoomAtOutput(
    double anchor_output_x,
    double anchor_output_y,
    double zoom_factor,
    int output_width,
    int output_height)
{
    if (!m_hasState ||
        !std::isfinite(anchor_output_x) ||
        !std::isfinite(anchor_output_y) ||
        !std::isfinite(zoom_factor)) {
        return false;
    }

    double output_scale_x = 0.0;
    double output_scale_y = 0.0;
    if (!resolveOutputScale(
            output_width,
            output_height,
            &output_scale_x,
            &output_scale_y)) {
        return false;
    }

    const ViewportVec2 viewport_anchor{
        anchor_output_x / (m_devicePixelRatio * output_scale_x),
        anchor_output_y / (m_devicePixelRatio * output_scale_y)};
    const ZoomConfig config{};
    const ZoomAtResult result = zoom_viewport_at(
        viewport_anchor,
        m_viewportSize,
        m_compositionSize,
        zoom_factor,
        config,
        &m_transform);
    if (result != ZoomAtResult::NoChange) {
        m_dirty = true;
    }
    return true;
}

bool ViewportCameraController::reset()
{
    if (!m_hasState) {
        return false;
    }
    const bool unchanged =
        m_transform.zoom_mode == ViewportZoomMode::Fit &&
        m_transform.manual_scale == 1.0 &&
        m_transform.pan.x == 0.0 &&
        m_transform.pan.y == 0.0;
    if (unchanged) {
        return true;
    }
    m_transform = ViewportTransformState{};
    m_dirty = true;
    return true;
}

bool ViewportCameraController::setActualSize()
{
    if (!m_hasState) {
        return false;
    }
    const bool unchanged =
        m_transform.zoom_mode == ViewportZoomMode::Manual &&
        m_transform.manual_scale == 1.0 &&
        m_transform.pan.x == 0.0 &&
        m_transform.pan.y == 0.0;
    if (unchanged) {
        return true;
    }
    m_transform.zoom_mode = ViewportZoomMode::Manual;
    m_transform.manual_scale = 1.0;
    m_transform.pan = ViewportVec2{};
    m_dirty = true;
    return true;
}

bool ViewportCameraController::getSnapshot(
    EngineViewportCameraSnapshot* out_snapshot) const
{
    if (!out_snapshot) {
        return false;
    }

    *out_snapshot = engine_viewport_camera_snapshot_defaults_v1();
    if (!m_hasState) {
        return true;
    }

    out_snapshot->valid = 1u;
    out_snapshot->viewport_width =
        static_cast<std::uint32_t>(m_viewportSize.width);
    out_snapshot->viewport_height =
        static_cast<std::uint32_t>(m_viewportSize.height);
    out_snapshot->composition_width =
        static_cast<std::uint32_t>(m_compositionSize.width);
    out_snapshot->composition_height =
        static_cast<std::uint32_t>(m_compositionSize.height);
    out_snapshot->zoom_mode = to_engine_viewport_zoom_mode(m_transform.zoom_mode);
    out_snapshot->manual_scale = static_cast<float>(m_transform.manual_scale);
    out_snapshot->pan_x = static_cast<float>(m_transform.pan.x);
    out_snapshot->pan_y = static_cast<float>(m_transform.pan.y);
    out_snapshot->device_pixel_ratio = static_cast<float>(m_devicePixelRatio);

    const ViewportDisplayMetrics metrics = compute_viewport_display_metrics(
        m_viewportSize,
        m_compositionSize,
        m_transform);
    out_snapshot->fit_scale = static_cast<float>(metrics.fit_scale);
    out_snapshot->display_scale = static_cast<float>(metrics.display_scale);
    out_snapshot->canvas_left = static_cast<float>(metrics.canvas_rect.left);
    out_snapshot->canvas_top = static_cast<float>(metrics.canvas_rect.top);
    out_snapshot->canvas_width = static_cast<float>(metrics.canvas_rect.width);
    out_snapshot->canvas_height = static_cast<float>(metrics.canvas_rect.height);

    const NativePresentationSize presentation =
        compute_native_presentation_size(m_viewportSize, m_devicePixelRatio);
    out_snapshot->presentation_width =
        static_cast<std::uint32_t>(presentation.width);
    out_snapshot->presentation_height =
        static_cast<std::uint32_t>(presentation.height);
    return true;
}

bool ViewportCameraController::resolveOutputScale(
    int output_width,
    int output_height,
    double* out_scale_x,
    double* out_scale_y) const
{
    if (!out_scale_x ||
        !out_scale_y ||
        !m_hasState ||
        !std::isfinite(m_devicePixelRatio) ||
        m_devicePixelRatio <= 0.0 ||
        m_viewportSize.width <= 0.0 ||
        m_viewportSize.height <= 0.0 ||
        output_width <= 0 ||
        output_height <= 0) {
        return false;
    }

    const double expected_output_width = m_viewportSize.width * m_devicePixelRatio;
    const double expected_output_height = m_viewportSize.height * m_devicePixelRatio;
    if (expected_output_width <= 0.0 || expected_output_height <= 0.0) {
        return false;
    }

    const double output_scale_x =
        static_cast<double>(output_width) / expected_output_width;
    const double output_scale_y =
        static_cast<double>(output_height) / expected_output_height;
    if (!std::isfinite(output_scale_x) ||
        !std::isfinite(output_scale_y) ||
        output_scale_x <= 0.0 ||
        output_scale_y <= 0.0) {
        return false;
    }

    *out_scale_x = output_scale_x;
    *out_scale_y = output_scale_y;
    return true;
}

PresentOutputRect ViewportCameraController::resolvePresentOutputRect(
    int output_width,
    int output_height) const
{
    PresentOutputRect rect{
        0,
        0,
        output_width,
        output_height,
    };
    if (!m_hasState ||
        output_width <= 0 ||
        output_height <= 0 ||
        !std::isfinite(m_devicePixelRatio) ||
        m_devicePixelRatio <= 0.0 ||
        m_viewportSize.width <= 0.0 ||
        m_viewportSize.height <= 0.0 ||
        m_compositionSize.width <= 0.0 ||
        m_compositionSize.height <= 0.0) {
        return rect;
    }

    const ViewportDisplayMetrics metrics = compute_viewport_display_metrics(
        m_viewportSize,
        m_compositionSize,
        m_transform);
    if (metrics.canvas_rect.is_empty()) {
        return rect;
    }

    double output_scale_x = 0.0;
    double output_scale_y = 0.0;
    if (!resolveOutputScale(
            output_width,
            output_height,
            &output_scale_x,
            &output_scale_y)) {
        return rect;
    }

    const auto snap_output_x = [&](double logical_x) -> int {
        const double output_x =
            logical_x * m_devicePixelRatio * output_scale_x;
        return static_cast<int>(std::llround(output_x));
    };
    const auto snap_output_y = [&](double logical_y) -> int {
        const double output_y =
            logical_y * m_devicePixelRatio * output_scale_y;
        return static_cast<int>(std::llround(output_y));
    };

    const int left_px = snap_output_x(metrics.canvas_rect.left);
    const int right_px =
        snap_output_x(metrics.canvas_rect.left + metrics.canvas_rect.width);
    const int top_px = snap_output_y(metrics.canvas_rect.top);
    const int bottom_px =
        snap_output_y(metrics.canvas_rect.top + metrics.canvas_rect.height);

    const int width_px = right_px - left_px;
    const int height_px = bottom_px - top_px;
    if (width_px <= 0 || height_px <= 0) {
        return rect;
    }

    rect.left = left_px;
    rect.bottom = output_height - bottom_px;
    rect.width = width_px;
    rect.height = height_px;
    return rect;
}

bool ViewportCameraController::mapOutputPointerToComposition(
    const EnginePointerEvent& output_event,
    int output_width,
    int output_height,
    bool require_inside,
    bool clamp_to_bounds,
    EnginePointerEvent* out_composition_event) const
{
    if (!out_composition_event) {
        return false;
    }
    if (!m_hasState ||
        !std::isfinite(m_devicePixelRatio) ||
        m_devicePixelRatio <= 0.0 ||
        !std::isfinite(output_event.x) ||
        !std::isfinite(output_event.y) ||
        output_width <= 0 ||
        output_height <= 0) {
        return false;
    }

    ViewportVec2 composition_point = {};
    if (!map_output_to_composition(
            ViewportVec2{
                static_cast<double>(output_event.x),
                static_cast<double>(output_event.y)},
            ViewportSizeD{
                static_cast<double>(output_width),
                static_cast<double>(output_height)},
            m_viewportSize,
            m_compositionSize,
            m_transform,
            m_devicePixelRatio,
            require_inside,
            clamp_to_bounds,
            &composition_point)) {
        return false;
    }

    *out_composition_event = output_event;
    out_composition_event->coordinate_space =
        static_cast<std::uint16_t>(ENGINE_POINTER_SPACE_CANVAS_DOCUMENT_PIXELS);
    out_composition_event->x = static_cast<float>(composition_point.x);
    out_composition_event->y = static_cast<float>(composition_point.y);
    return true;
}

bool ViewportCameraController::mapCompositionToOutput(
    double composition_x,
    double composition_y,
    std::uint32_t composition_width,
    std::uint32_t composition_height,
    int output_width,
    int output_height,
    float* out_output_x,
    float* out_output_y) const
{
    if (!out_output_x ||
        !out_output_y ||
        composition_width == 0u ||
        composition_height == 0u) {
        return false;
    }

    ViewportDisplayMetrics metrics;
    double output_px_per_composition_x = 0.0;
    double output_px_per_composition_y = 0.0;
    if (!computeCompositionOutputMetrics(
            composition_width,
            composition_height,
            output_width,
            output_height,
            &metrics,
            &output_px_per_composition_x,
            &output_px_per_composition_y)) {
        return false;
    }

    const double viewport_x =
        metrics.canvas_rect.left +
        composition_x / static_cast<double>(composition_width) *
            metrics.canvas_rect.width;
    const double viewport_y =
        metrics.canvas_rect.top +
        composition_y / static_cast<double>(composition_height) *
            metrics.canvas_rect.height;
    double output_scale_x = 0.0;
    double output_scale_y = 0.0;
    if (!resolveOutputScale(
            output_width,
            output_height,
            &output_scale_x,
            &output_scale_y)) {
        return false;
    }
    *out_output_x = static_cast<float>(
        viewport_x * m_devicePixelRatio * output_scale_x);
    *out_output_y = static_cast<float>(
        viewport_y * m_devicePixelRatio * output_scale_y);
    return std::isfinite(*out_output_x) && std::isfinite(*out_output_y);
}

bool ViewportCameraController::computeCompositionOutputMetrics(
    std::uint32_t composition_width,
    std::uint32_t composition_height,
    int output_width,
    int output_height,
    ViewportDisplayMetrics* out_metrics,
    double* out_output_px_per_composition_x,
    double* out_output_px_per_composition_y) const
{
    if (!out_metrics ||
        !out_output_px_per_composition_x ||
        !out_output_px_per_composition_y ||
        !m_hasState ||
        !std::isfinite(m_devicePixelRatio) ||
        m_devicePixelRatio <= 0.0 ||
        composition_width == 0u ||
        composition_height == 0u) {
        return false;
    }
    const ViewportDisplayMetrics metrics = compute_viewport_display_metrics(
        m_viewportSize,
        m_compositionSize,
        m_transform);
    if (metrics.canvas_rect.is_empty()) {
        return false;
    }

    double output_scale_x = 0.0;
    double output_scale_y = 0.0;
    if (!resolveOutputScale(
            output_width,
            output_height,
            &output_scale_x,
            &output_scale_y)) {
        return false;
    }

    const double composition_scale_x =
        metrics.canvas_rect.width / static_cast<double>(composition_width);
    const double composition_scale_y =
        metrics.canvas_rect.height / static_cast<double>(composition_height);
    if (!std::isfinite(composition_scale_x) ||
        !std::isfinite(composition_scale_y) ||
        composition_scale_x <= 0.0 ||
        composition_scale_y <= 0.0) {
        return false;
    }

    *out_metrics = metrics;
    *out_output_px_per_composition_x =
        composition_scale_x * m_devicePixelRatio * output_scale_x;
    *out_output_px_per_composition_y =
        composition_scale_y * m_devicePixelRatio * output_scale_y;
    return true;
}

bool ViewportCameraController::buildCompositionOutputTransform(
    std::uint32_t composition_width,
    std::uint32_t composition_height,
    int output_width,
    int output_height,
    glm::mat3* out_composition_to_output,
    glm::mat3* out_output_to_composition) const
{
    if (!out_composition_to_output ||
        !out_output_to_composition ||
        composition_width == 0u ||
        composition_height == 0u ||
        output_width <= 0 ||
        output_height <= 0) {
        return false;
    }

    float origin_x = 0.0f;
    float origin_y = 0.0f;
    float x1_x = 0.0f;
    float x1_y = 0.0f;
    float y1_x = 0.0f;
    float y1_y = 0.0f;
    if (!mapCompositionToOutput(
            0.0,
            0.0,
            composition_width,
            composition_height,
            output_width,
            output_height,
            &origin_x,
            &origin_y) ||
        !mapCompositionToOutput(
            1.0,
            0.0,
            composition_width,
            composition_height,
            output_width,
            output_height,
            &x1_x,
            &x1_y) ||
        !mapCompositionToOutput(
            0.0,
            1.0,
            composition_width,
            composition_height,
            output_width,
            output_height,
            &y1_x,
            &y1_y)) {
        return false;
    }

    glm::mat3 composition_to_output(1.0f);
    composition_to_output[0][0] = x1_x - origin_x;
    composition_to_output[0][1] = x1_y - origin_y;
    composition_to_output[1][0] = y1_x - origin_x;
    composition_to_output[1][1] = y1_y - origin_y;
    composition_to_output[2][0] = origin_x;
    composition_to_output[2][1] = origin_y;
    if (std::abs(glm::determinant(composition_to_output)) <=
        std::numeric_limits<float>::epsilon()) {
        return false;
    }

    *out_composition_to_output = composition_to_output;
    *out_output_to_composition = glm::inverse(composition_to_output);
    return true;
}

}  // namespace AnimationAPP
