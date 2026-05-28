#include "rendering/viewport_camera_math.h"

#include <gtest/gtest.h>

namespace {

using AnimationAPP::NativePresentationSize;
using AnimationAPP::ViewportDisplayMetrics;
using AnimationAPP::ViewportSizeD;
using AnimationAPP::ViewportTransformState;
using AnimationAPP::ViewportVec2;
using AnimationAPP::ViewportZoomMode;
using AnimationAPP::ZoomAtResult;

constexpr ViewportSizeD kComposition{1920.0, 1080.0};

ViewportDisplayMetrics metrics_for(
    const ViewportSizeD& viewport,
    ViewportZoomMode mode = ViewportZoomMode::Fit,
    double manual_scale = 1.0,
    ViewportVec2 pan = {}) {
  ViewportTransformState transform;
  transform.zoom_mode = mode;
  transform.manual_scale = manual_scale;
  transform.pan = pan;
  return AnimationAPP::compute_viewport_display_metrics(
      viewport, kComposition, transform);
}

}  // namespace

TEST(ViewportCameraMathTest, FitCentersCompositionInWideViewport) {
  const ViewportDisplayMetrics metrics = metrics_for({1600.0, 800.0});

  EXPECT_NEAR(metrics.canvas_rect.width / metrics.canvas_rect.height, 16.0 / 9.0, 0.0001);
  EXPECT_NEAR(metrics.canvas_rect.left + metrics.canvas_rect.width * 0.5, 800.0, 0.0001);
  EXPECT_NEAR(metrics.canvas_rect.top + metrics.canvas_rect.height * 0.5, 400.0, 0.0001);
}

TEST(ViewportCameraMathTest, FitCentersCompositionInTallViewport) {
  const ViewportDisplayMetrics metrics = metrics_for({900.0, 900.0});

  EXPECT_NEAR(metrics.canvas_rect.width / metrics.canvas_rect.height, 16.0 / 9.0, 0.0001);
  EXPECT_NEAR(metrics.canvas_rect.left + metrics.canvas_rect.width * 0.5, 450.0, 0.0001);
  EXPECT_NEAR(metrics.canvas_rect.top + metrics.canvas_rect.height * 0.5, 450.0, 0.0001);
}

TEST(ViewportCameraMathTest, ManualPanPreservesPointMapping) {
  const ViewportDisplayMetrics fit_metrics = metrics_for({1600.0, 900.0});
  const ViewportDisplayMetrics pan_metrics = metrics_for(
      {1600.0, 900.0},
      ViewportZoomMode::Manual,
      fit_metrics.display_scale,
      {120.0, 40.0});

  const ViewportVec2 sample{
      fit_metrics.canvas_rect.left + 300.0,
      fit_metrics.canvas_rect.top + 200.0,
  };
  ViewportVec2 fit_mapped{};
  ViewportVec2 pan_mapped{};
  ASSERT_TRUE(AnimationAPP::map_viewport_to_composition(
      sample,
      kComposition,
      fit_metrics.canvas_rect,
      true,
      false,
      &fit_mapped));
  ASSERT_TRUE(AnimationAPP::map_viewport_to_composition(
      {sample.x + 120.0, sample.y + 40.0},
      kComposition,
      pan_metrics.canvas_rect,
      true,
      false,
      &pan_mapped));

  EXPECT_NEAR(fit_mapped.x, pan_mapped.x, 0.0001);
  EXPECT_NEAR(fit_mapped.y, pan_mapped.y, 0.0001);
}

TEST(ViewportCameraMathTest, CursorAnchoredZoomPreservesDocumentPoint) {
  ViewportTransformState transform{};
  transform.zoom_mode = ViewportZoomMode::Fit;
  transform.manual_scale = 1.0;
  const ViewportSizeD viewport{1200.0, 800.0};
  const ViewportVec2 anchor{400.0, 300.0};
  const ViewportDisplayMetrics before =
      AnimationAPP::compute_viewport_display_metrics(viewport, kComposition, transform);
  ViewportVec2 before_anchor{};
  ASSERT_TRUE(AnimationAPP::map_viewport_to_composition(
      anchor,
      kComposition,
      before.canvas_rect,
      false,
      false,
      &before_anchor));

  EXPECT_EQ(
      AnimationAPP::zoom_viewport_at(
          anchor, viewport, kComposition, 1.8, AnimationAPP::ZoomConfig{}, &transform),
      ZoomAtResult::ChangedManual);

  const ViewportDisplayMetrics after =
      AnimationAPP::compute_viewport_display_metrics(viewport, kComposition, transform);
  ViewportVec2 after_anchor{};
  ASSERT_TRUE(AnimationAPP::map_viewport_to_composition(
      anchor,
      kComposition,
      after.canvas_rect,
      false,
      false,
      &after_anchor));

  EXPECT_NEAR(before_anchor.x, after_anchor.x, 0.0001);
  EXPECT_NEAR(before_anchor.y, after_anchor.y, 0.0001);
}

TEST(ViewportCameraMathTest, ZoomSnapsToFitNearFitScale) {
  ViewportTransformState transform{};
  transform.zoom_mode = ViewportZoomMode::Fit;
  transform.manual_scale = 1.0;

  const ViewportSizeD viewport{960.0, 540.0};
  EXPECT_EQ(
      AnimationAPP::zoom_viewport_at(
          {480.0, 270.0},
          viewport,
          kComposition,
          2.0,
          AnimationAPP::ZoomConfig{},
          &transform),
      ZoomAtResult::ChangedManual);
  EXPECT_EQ(
      AnimationAPP::pan_viewport_by({20.0, 10.0}, viewport, kComposition, &transform),
      true);

  EXPECT_EQ(
      AnimationAPP::zoom_viewport_at(
          {480.0, 270.0},
          viewport,
          kComposition,
          0.51,
          AnimationAPP::ZoomConfig{},
          &transform),
      ZoomAtResult::ChangedToFit);
  EXPECT_EQ(transform.zoom_mode, ViewportZoomMode::Fit);
  EXPECT_DOUBLE_EQ(transform.manual_scale, 1.0);
  EXPECT_DOUBLE_EQ(transform.pan.x, 0.0);
  EXPECT_DOUBLE_EQ(transform.pan.y, 0.0);
}

TEST(ViewportCameraMathTest, ZoomSnapsToActualSizeNearOne) {
  ViewportTransformState transform{};
  transform.zoom_mode = ViewportZoomMode::Fit;
  transform.manual_scale = 1.0;

  EXPECT_EQ(
      AnimationAPP::zoom_viewport_at(
          {480.0, 270.0},
          {960.0, 540.0},
          kComposition,
          2.02,
          AnimationAPP::ZoomConfig{},
          &transform),
      ZoomAtResult::ChangedManual);
  EXPECT_EQ(transform.zoom_mode, ViewportZoomMode::Manual);
  EXPECT_DOUBLE_EQ(transform.manual_scale, 1.0);
}

TEST(ViewportCameraMathTest, NativePresentationSizeUsesViewportPixels) {
  const NativePresentationSize size = AnimationAPP::compute_native_presentation_size(
      {1280.0, 720.0}, 1.0);

  EXPECT_EQ(size.width, 1280);
  EXPECT_EQ(size.height, 720);
}

TEST(ViewportCameraMathTest, NativePresentationSizeUsesDevicePixelRatio) {
  const NativePresentationSize size = AnimationAPP::compute_native_presentation_size(
      {640.0, 360.0}, 2.0);

  EXPECT_EQ(size.width, 1280);
  EXPECT_EQ(size.height, 720);
}

TEST(ViewportCameraMathTest, NativePresentationSizeReturnsSafeOneByOneOnInvalidInput) {
  const NativePresentationSize size = AnimationAPP::compute_native_presentation_size(
      {0.0, 540.0}, 1.0);

  EXPECT_EQ(size.width, 1);
  EXPECT_EQ(size.height, 1);
}

TEST(ViewportCameraMathTest, MapViewportToCompositionRejectsOutsideRequireInside) {
  const ViewportDisplayMetrics metrics = metrics_for({800.0, 600.0});
  ViewportVec2 mapped{};

  EXPECT_FALSE(AnimationAPP::map_viewport_to_composition(
      {2.0, 2.0}, kComposition, metrics.canvas_rect, true, false, &mapped));
}

TEST(ViewportCameraMathTest, MapOutputToCompositionMapsCenterWithDprScaling) {
  const ViewportSizeD viewport{960.0, 540.0};
  ViewportTransformState transform{};
  transform.zoom_mode = ViewportZoomMode::Fit;
  transform.manual_scale = 1.0;
  transform.pan = {};

  ViewportVec2 mapped{};
  ASSERT_TRUE(AnimationAPP::map_output_to_composition(
      {960.0, 540.0},
      {1920.0, 1080.0},
      viewport,
      kComposition,
      transform,
      2.0,
      true,
      false,
      &mapped));
  EXPECT_NEAR(mapped.x, 960.0, 0.0001);
  EXPECT_NEAR(mapped.y, 540.0, 0.0001);
}

TEST(ViewportCameraMathTest, MapOutputToCompositionRespectsInsideAndClampRules) {
  const ViewportSizeD viewport{100.0, 100.0};
  const ViewportSizeD composition{32.0, 16.0};
  ViewportTransformState transform{};
  transform.zoom_mode = ViewportZoomMode::Fit;
  transform.manual_scale = 1.0;
  transform.pan = {};

  ViewportVec2 mapped{};
  EXPECT_FALSE(AnimationAPP::map_output_to_composition(
      {50.0, 10.0},
      {100.0, 100.0},
      viewport,
      composition,
      transform,
      1.0,
      true,
      false,
      &mapped));

  ASSERT_TRUE(AnimationAPP::map_output_to_composition(
      {50.0, 10.0},
      {100.0, 100.0},
      viewport,
      composition,
      transform,
      1.0,
      false,
      true,
      &mapped));
  EXPECT_NEAR(mapped.x, 16.0, 0.0001);
  EXPECT_NEAR(mapped.y, 0.0, 0.0001);
}
