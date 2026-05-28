#include "rendering/viewport_camera_math.h"

#include <algorithm>
#include <cmath>

namespace AnimationAPP {

namespace {

bool is_positive_finite(double value) {
  return std::isfinite(value) && value > 0.0;
}

double round_to_nearest(double value) {
  return static_cast<double>(std::llround(value));
}

}  // namespace

bool ViewportRectD::is_empty() const {
  return width <= 0.0 || height <= 0.0;
}

bool ViewportRectD::contains(double x, double y) const {
  if (is_empty()) {
    return false;
  }
  return x >= left && x < (left + width) && y >= top && y < (top + height);
}

ViewportDisplayMetrics compute_viewport_display_metrics(
    const ViewportSizeD& viewport_size,
    const ViewportSizeD& composition_size,
    const ViewportTransformState& transform) {
  if (viewport_size.width <= 0.0 || viewport_size.height <= 0.0 ||
      composition_size.width <= 0.0 || composition_size.height <= 0.0) {
    return {};
  }

  const double fit_scale = std::min(
      viewport_size.width / composition_size.width,
      viewport_size.height / composition_size.height);
  const double display_scale = transform.zoom_mode == ViewportZoomMode::Fit
                                   ? fit_scale
                                   : transform.manual_scale;
  const double display_width = composition_size.width * display_scale;
  const double display_height = composition_size.height * display_scale;
  const double center_left = (viewport_size.width - display_width) * 0.5;
  const double center_top = (viewport_size.height - display_height) * 0.5;

  ViewportDisplayMetrics metrics;
  metrics.fit_scale = fit_scale;
  metrics.display_scale = display_scale;
  metrics.canvas_rect = {
      center_left + transform.pan.x,
      center_top + transform.pan.y,
      display_width,
      display_height,
  };
  return metrics;
}

NativePresentationSize compute_native_presentation_size(
    const ViewportSizeD& viewport_size,
    double device_pixel_ratio) {
  if (viewport_size.width <= 0.0 || viewport_size.height <= 0.0) {
    return {};
  }

  const double pixel_ratio = is_positive_finite(device_pixel_ratio)
                                 ? device_pixel_ratio
                                 : 1.0;
  const int width = std::max(
      1,
      static_cast<int>(round_to_nearest(viewport_size.width * pixel_ratio)));
  const int height = std::max(
      1,
      static_cast<int>(round_to_nearest(viewport_size.height * pixel_ratio)));

  return {width, height};
}

bool map_viewport_to_composition(
    const ViewportVec2& viewport_point,
    const ViewportSizeD& composition_size,
    const ViewportRectD& canvas_rect,
    bool require_inside,
    bool clamp_to_bounds,
    ViewportVec2* out_composition_point) {
  if (!out_composition_point || canvas_rect.width <= 0.0 ||
      canvas_rect.height <= 0.0 || composition_size.width <= 0.0 ||
      composition_size.height <= 0.0) {
    return false;
  }

  const bool inside = canvas_rect.contains(viewport_point.x, viewport_point.y);
  if (require_inside && !inside) {
    return false;
  }

  double x = (viewport_point.x - canvas_rect.left) / canvas_rect.width *
             composition_size.width;
  double y = (viewport_point.y - canvas_rect.top) / canvas_rect.height *
             composition_size.height;

  if (clamp_to_bounds) {
    x = std::clamp(x, 0.0, composition_size.width - 1.0);
    y = std::clamp(y, 0.0, composition_size.height - 1.0);
  }

  out_composition_point->x = x;
  out_composition_point->y = y;
  return true;
}

bool map_output_to_composition(
    const ViewportVec2& output_point,
    const ViewportSizeD& output_size_pixels,
    const ViewportSizeD& viewport_size,
    const ViewportSizeD& composition_size,
    const ViewportTransformState& transform,
    double device_pixel_ratio,
    bool require_inside,
    bool clamp_to_bounds,
    ViewportVec2* out_composition_point) {
  if (!out_composition_point || output_size_pixels.width <= 0.0 ||
      output_size_pixels.height <= 0.0 || viewport_size.width <= 0.0 ||
      viewport_size.height <= 0.0 || composition_size.width <= 0.0 ||
      composition_size.height <= 0.0 || !std::isfinite(output_point.x) ||
      !std::isfinite(output_point.y)) {
    return false;
  }

  const double pixel_ratio = is_positive_finite(device_pixel_ratio)
                                 ? device_pixel_ratio
                                 : 1.0;
  const double expected_output_width = viewport_size.width * pixel_ratio;
  const double expected_output_height = viewport_size.height * pixel_ratio;
  if (expected_output_width <= 0.0 || expected_output_height <= 0.0) {
    return false;
  }

  const double output_scale_x = output_size_pixels.width / expected_output_width;
  const double output_scale_y =
      output_size_pixels.height / expected_output_height;
  if (!is_positive_finite(output_scale_x) || !is_positive_finite(output_scale_y)) {
    return false;
  }

  const ViewportDisplayMetrics metrics = compute_viewport_display_metrics(
      viewport_size, composition_size, transform);
  if (metrics.canvas_rect.is_empty()) {
    return false;
  }

  const ViewportVec2 viewport_point = {
      output_point.x / (pixel_ratio * output_scale_x),
      output_point.y / (pixel_ratio * output_scale_y),
  };
  return map_viewport_to_composition(
      viewport_point,
      composition_size,
      metrics.canvas_rect,
      require_inside,
      clamp_to_bounds,
      out_composition_point);
}

bool pan_viewport_by(
    const ViewportVec2& delta,
    const ViewportSizeD& viewport_size,
    const ViewportSizeD& composition_size,
    ViewportTransformState* in_out_transform) {
  if (!in_out_transform) {
    return false;
  }
  if (delta.x == 0.0 && delta.y == 0.0) {
    return false;
  }

  const ViewportDisplayMetrics metrics = compute_viewport_display_metrics(
      viewport_size, composition_size, *in_out_transform);
  in_out_transform->zoom_mode = ViewportZoomMode::Manual;
  in_out_transform->manual_scale = metrics.display_scale;
  in_out_transform->pan.x += delta.x;
  in_out_transform->pan.y += delta.y;
  return true;
}

ZoomAtResult zoom_viewport_at(
    const ViewportVec2& anchor,
    const ViewportSizeD& viewport_size,
    const ViewportSizeD& composition_size,
    double zoom_factor,
    const ZoomConfig& config,
    ViewportTransformState* in_out_transform) {
  if (!in_out_transform) {
    return ZoomAtResult::NoChange;
  }

  const ViewportDisplayMetrics metrics = compute_viewport_display_metrics(
      viewport_size, composition_size, *in_out_transform);
  const double current_scale = metrics.display_scale;
  if (current_scale <= 0.0 || zoom_factor <= 0.0) {
    return ZoomAtResult::NoChange;
  }

  double next_scale = std::clamp(
      current_scale * zoom_factor,
      config.min_manual_scale,
      config.max_manual_scale);
  if (std::abs(next_scale - current_scale) < 0.0001) {
    return ZoomAtResult::NoChange;
  }

  const double fit_distance =
      std::abs(next_scale - metrics.fit_scale) / metrics.fit_scale;
  if (fit_distance <= config.fit_snap_fraction) {
    in_out_transform->zoom_mode = ViewportZoomMode::Fit;
    in_out_transform->manual_scale = 1.0;
    in_out_transform->pan = {};
    return ZoomAtResult::ChangedToFit;
  }

  if (std::abs(next_scale - 1.0) <= config.actual_size_snap_fraction) {
    next_scale = 1.0;
  }

  ViewportVec2 composition_anchor = {};
  if (!map_viewport_to_composition(
          anchor,
          composition_size,
          metrics.canvas_rect,
          false,
          false,
          &composition_anchor)) {
    return ZoomAtResult::NoChange;
  }

  const double next_center_left =
      (viewport_size.width - composition_size.width * next_scale) * 0.5;
  const double next_center_top =
      (viewport_size.height - composition_size.height * next_scale) * 0.5;
  const ViewportVec2 next_pan = {
      anchor.x - next_center_left - composition_anchor.x * next_scale,
      anchor.y - next_center_top - composition_anchor.y * next_scale,
  };

  in_out_transform->zoom_mode = ViewportZoomMode::Manual;
  in_out_transform->manual_scale = next_scale;
  in_out_transform->pan = next_pan;
  return ZoomAtResult::ChangedManual;
}

}  // namespace AnimationAPP
