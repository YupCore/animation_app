#pragma once

#include <cstdint>

namespace AnimationAPP {

enum class ViewportZoomMode {
  Fit,
  Manual,
};

struct ViewportVec2 {
  double x = 0.0;
  double y = 0.0;
};

struct ViewportSizeD {
  double width = 0.0;
  double height = 0.0;
};

struct ViewportRectD {
  double left = 0.0;
  double top = 0.0;
  double width = 0.0;
  double height = 0.0;

  bool is_empty() const;
  bool contains(double x, double y) const;
};

struct ViewportTransformState {
  ViewportZoomMode zoom_mode = ViewportZoomMode::Fit;
  double manual_scale = 1.0;
  ViewportVec2 pan = {};
};

struct ViewportDisplayMetrics {
  double fit_scale = 1.0;
  double display_scale = 1.0;
  ViewportRectD canvas_rect = {};
};

struct NativePresentationSize {
  int width = 1;
  int height = 1;
};

struct ZoomConfig {
  double min_manual_scale = 0.02;
  double max_manual_scale = 8.0;
  double fit_snap_fraction = 0.035;
  double actual_size_snap_fraction = 0.035;
};

enum class ZoomAtResult {
  NoChange,
  ChangedManual,
  ChangedToFit,
};

ViewportDisplayMetrics compute_viewport_display_metrics(
    const ViewportSizeD& viewport_size,
    const ViewportSizeD& composition_size,
    const ViewportTransformState& transform);

NativePresentationSize compute_native_presentation_size(
    const ViewportSizeD& viewport_size,
    double device_pixel_ratio);

bool map_viewport_to_composition(
    const ViewportVec2& viewport_point,
    const ViewportSizeD& composition_size,
    const ViewportRectD& canvas_rect,
    bool require_inside,
    bool clamp_to_bounds,
    ViewportVec2* out_composition_point);

bool map_output_to_composition(
    const ViewportVec2& output_point,
    const ViewportSizeD& output_size_pixels,
    const ViewportSizeD& viewport_size,
    const ViewportSizeD& composition_size,
    const ViewportTransformState& transform,
    double device_pixel_ratio,
    bool require_inside,
    bool clamp_to_bounds,
    ViewportVec2* out_composition_point);

bool pan_viewport_by(
    const ViewportVec2& delta,
    const ViewportSizeD& viewport_size,
    const ViewportSizeD& composition_size,
    ViewportTransformState* in_out_transform);

ZoomAtResult zoom_viewport_at(
    const ViewportVec2& anchor,
    const ViewportSizeD& viewport_size,
    const ViewportSizeD& composition_size,
    double zoom_factor,
    const ZoomConfig& config,
    ViewportTransformState* in_out_transform);

}  // namespace AnimationAPP
