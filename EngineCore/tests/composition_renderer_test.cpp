#include "rendering/visual_transform.h"

#include <gtest/gtest.h>

namespace {

AnimationAPP::Composition makeCompositionWithOneRasterLayer() {
  AnimationAPP::Composition composition;
  composition.id = 1u;
  composition.width = 1920u;
  composition.height = 1080u;

  AnimationAPP::Layer layer;
  layer.id = 11u;
  layer.name = "Raster 11";
  layer.kind = AnimationAPP::LayerKind::Raster;
  layer.visible = true;
  layer.opacity = 1.0f;
  layer.content.raster.width = composition.width;
  layer.content.raster.height = composition.height;

  composition.layers.push_back(layer);
  return composition;
}

bool buildRasterRenderTransform(
    const AnimationAPP::Layer& layer,
    const AnimationAPP::Composition& composition,
    AnimationAPP::LayerRenderTransform* out_transform) {
  const AnimationAPP::RasterLayer* raster = AnimationAPP::raster_content(layer);
  if (!raster) {
    return false;
  }
  return AnimationAPP::build_layer_render_transform(
      composition,
      layer,
      AnimationAPP::FrameTime{0},
      AnimationAPP::TransformTargetKind::Layer,
      0u,
      AnimationAPP::ResolvedSourceGeometry{
          AnimationAPP::RasterIntRect{
              0,
              0,
              static_cast<int>(raster->width),
              static_cast<int>(raster->height),
          },
          AnimationAPP::RasterIntRect{
              0,
              0,
              static_cast<int>(raster->width),
              static_cast<int>(raster->height),
          },
          AnimationAPP::RasterIntRect{
              0,
              0,
              static_cast<int>(raster->width),
              static_cast<int>(raster->height),
          },
          AnimationAPP::RasterIntRect{0, 0, 0, 0},
          raster->width,
          raster->height,
          layer.content_revision,
          true,
      },
      out_transform);
}

TEST(CompositionRendererTest, BuildLayerRenderTransformClampsOpacity) {
  AnimationAPP::Composition composition = makeCompositionWithOneRasterLayer();
  AnimationAPP::Layer& layer = composition.layers[0];
  layer.opacity = 2.5f;

  AnimationAPP::LayerRenderTransform state;
  ASSERT_TRUE(buildRasterRenderTransform(layer, composition, &state));
  EXPECT_FLOAT_EQ(state.opacity, 1.0f);

  layer.opacity = -0.3f;
  ASSERT_TRUE(buildRasterRenderTransform(layer, composition, &state));
  EXPECT_FLOAT_EQ(state.opacity, 0.0f);
}

TEST(CompositionRendererTest, BuildLayerRenderTransformRejectsInvalidPayload) {
  AnimationAPP::Composition composition = makeCompositionWithOneRasterLayer();
  AnimationAPP::Layer& layer = composition.layers[0];

  layer.kind = AnimationAPP::LayerKind::Composition;
  AnimationAPP::LayerRenderTransform state;
  EXPECT_FALSE(buildRasterRenderTransform(layer, composition, &state));

  layer.kind = AnimationAPP::LayerKind::Raster;
  layer.content.raster.width = 0u;
  EXPECT_FALSE(buildRasterRenderTransform(layer, composition, &state));
}

TEST(CompositionRendererTest, BuildLayerRenderTransformAppliesTransformInverse) {
  AnimationAPP::Composition composition = makeCompositionWithOneRasterLayer();
  AnimationAPP::Layer& layer = composition.layers[0];
  layer.transform.position = {64.0f, 32.0f};
  layer.transform.scale = {2.0f, 0.5f};
  layer.transform.rotation_radians = 0.0f;
  layer.transform.anchor = {0.0f, 0.0f};

  AnimationAPP::LayerRenderTransform state;
  ASSERT_TRUE(buildRasterRenderTransform(layer, composition, &state));

  EXPECT_NEAR(state.composition_to_local[2][0], -32.0f, 1e-4f);
  EXPECT_NEAR(state.composition_to_local[2][1], -64.0f, 1e-4f);
}

TEST(CompositionRendererTest, BuildLayerRenderTransformCentersSmallerRasterPayload) {
  AnimationAPP::Composition composition = makeCompositionWithOneRasterLayer();
  composition.width = 64u;
  composition.height = 32u;
  AnimationAPP::RasterLayer& raster = composition.layers[0].content.raster;
  raster.width = 32u;
  raster.height = 16u;

  AnimationAPP::LayerRenderTransform state;
  ASSERT_TRUE(buildRasterRenderTransform(composition.layers[0], composition, &state));

  EXPECT_NEAR(state.composition_to_local[2][0], -16.0f, 1e-4f);
  EXPECT_NEAR(state.composition_to_local[2][1], -8.0f, 1e-4f);
}

TEST(CompositionRendererTest, BuildVisualRectUsesRasterPayloadSize) {
  AnimationAPP::Composition composition = makeCompositionWithOneRasterLayer();
  composition.width = 64u;
  composition.height = 32u;
  AnimationAPP::RasterLayer& raster = composition.layers[0].content.raster;
  raster.width = 32u;
  raster.height = 16u;

  AnimationAPP::LayerRenderTransform state;
  ASSERT_TRUE(buildRasterRenderTransform(composition.layers[0], composition, &state));

  AnimationAPP::VisualRect rect;
  ASSERT_TRUE(AnimationAPP::build_visual_rect(
      state.local_to_composition,
      state.source_geometry.full_local_rect,
      &rect));

  EXPECT_NEAR(rect.top_left.x, 16.0f, 1e-4f);
  EXPECT_NEAR(rect.top_left.y, 8.0f, 1e-4f);
  EXPECT_NEAR(rect.top_right.x, 48.0f, 1e-4f);
  EXPECT_NEAR(rect.top_right.y, 8.0f, 1e-4f);
  EXPECT_NEAR(rect.bottom_right.x, 48.0f, 1e-4f);
  EXPECT_NEAR(rect.bottom_right.y, 24.0f, 1e-4f);
  EXPECT_NEAR(rect.bottom_left.x, 16.0f, 1e-4f);
  EXPECT_NEAR(rect.bottom_left.y, 24.0f, 1e-4f);
  EXPECT_NEAR(rect.center.x, 32.0f, 1e-4f);
  EXPECT_NEAR(rect.center.y, 16.0f, 1e-4f);
}

TEST(CompositionRendererTest, ResolvedGeometryVisibleRectFallsBackToFullRect) {
  const AnimationAPP::ResolvedSourceGeometry source_geometry{
      AnimationAPP::RasterIntRect{0, 0, 32, 16},
      AnimationAPP::RasterIntRect{0, 0, 0, 0},
      AnimationAPP::RasterIntRect{0, 0, 0, 0},
      AnimationAPP::RasterIntRect{0, 0, 0, 0},
      32u,
      16u,
      99u,
      false,
  };

  const AnimationAPP::RasterIntRect resolved =
      AnimationAPP::resolved_geometry_visible_rect(source_geometry);
  EXPECT_EQ(resolved.x, 0);
  EXPECT_EQ(resolved.y, 0);
  EXPECT_EQ(resolved.width, 32);
  EXPECT_EQ(resolved.height, 16);
}

TEST(CompositionRendererTest, BuildVisualRectCanUseVisibleSourceBoundsSnapshot) {
  AnimationAPP::Composition composition = makeCompositionWithOneRasterLayer();
  composition.width = 64u;
  composition.height = 32u;
  AnimationAPP::RasterLayer& raster = composition.layers[0].content.raster;
  raster.width = 32u;
  raster.height = 16u;

  AnimationAPP::LayerRenderTransform state;
  ASSERT_TRUE(buildRasterRenderTransform(composition.layers[0], composition, &state));
  state.source_geometry.visible_local_rect = AnimationAPP::RasterIntRect{8, 4, 8, 4};

  AnimationAPP::VisualRect rect;
  ASSERT_TRUE(AnimationAPP::build_visual_rect(
      state.local_to_composition,
      AnimationAPP::resolved_geometry_visible_rect(state.source_geometry),
      &rect));

  EXPECT_NEAR(rect.top_left.x, 24.0f, 1e-4f);
  EXPECT_NEAR(rect.top_left.y, 12.0f, 1e-4f);
  EXPECT_NEAR(rect.top_right.x, 32.0f, 1e-4f);
  EXPECT_NEAR(rect.top_right.y, 12.0f, 1e-4f);
  EXPECT_NEAR(rect.bottom_right.x, 32.0f, 1e-4f);
  EXPECT_NEAR(rect.bottom_right.y, 16.0f, 1e-4f);
  EXPECT_NEAR(rect.bottom_left.x, 24.0f, 1e-4f);
  EXPECT_NEAR(rect.bottom_left.y, 16.0f, 1e-4f);
  EXPECT_NEAR(rect.center.x, 28.0f, 1e-4f);
  EXPECT_NEAR(rect.center.y, 14.0f, 1e-4f);
}

TEST(CompositionRendererTest, SourceInstanceZeroUsesDefaultSourceTransform) {
  AnimationAPP::Composition composition = makeCompositionWithOneRasterLayer();
  AnimationAPP::Layer& layer = composition.layers[0];
  layer.transform.position = {42.0f, 24.0f};

  AnimationAPP::LayerRenderTransform state;
  ASSERT_TRUE(AnimationAPP::build_layer_render_transform(
      composition,
      layer,
      AnimationAPP::FrameTime{0},
      AnimationAPP::TransformTargetKind::SourceInstance,
      0u,
      AnimationAPP::make_full_source_geometry(
          layer.content.raster.width,
          layer.content.raster.height,
          layer.content_revision),
      &state));

  EXPECT_EQ(state.target_kind, AnimationAPP::TransformTargetKind::SourceInstance);
  EXPECT_EQ(state.source_instance_id, 0u);
  EXPECT_FLOAT_EQ(state.authored_transform.position[0], 0.0f);
  EXPECT_FLOAT_EQ(state.authored_transform.position[1], 0.0f);
  EXPECT_FLOAT_EQ(state.authored_transform.scale[0], 1.0f);
  EXPECT_FLOAT_EQ(state.authored_transform.scale[1], 1.0f);
}

TEST(CompositionRendererTest,
     SourceInstanceDefaultAnchorPivotsAroundGeometryCenter) {
  // The Flutter side never sets a cel anchor, so the storage stores
  // (0, 0). build_layer_render_transform must rewrite that to the
  // geometry pivot (center of the cel) so scale/rotation snap around
  // the cel's middle, not its top-left.
  AnimationAPP::Composition composition = makeCompositionWithOneRasterLayer();
  AnimationAPP::Layer& layer = composition.layers[0];
  AnimationAPP::LayerTransform authored;
  authored.position = {10.0f, 20.0f};
  authored.scale = {2.0f, 0.5f};
  authored.rotation_radians = 3.141592653589793f / 4.0f;
  authored.anchor = {0.0f, 0.0f};
  layer.source_instance_transforms[77u] = authored;

  AnimationAPP::LayerRenderTransform state;
  ASSERT_TRUE(AnimationAPP::build_layer_render_transform(
      composition,
      layer,
      AnimationAPP::FrameTime{0},
      AnimationAPP::TransformTargetKind::SourceInstance,
      77u,
      AnimationAPP::make_full_source_geometry(
          layer.content.raster.width,
          layer.content.raster.height,
          layer.content_revision),
      &state));

  // Pivot fallback must rewrite the storage anchor to the cel center.
  EXPECT_FLOAT_EQ(state.authored_transform.anchor[0], 960.0f);
  EXPECT_FLOAT_EQ(state.authored_transform.anchor[1], 540.0f);

  // With pivot at the cel center, the cel center is invariant under
  // scale/rotation; it ends up at the parent center plus position.
  const glm::vec3 cel_center(960.0f, 540.0f, 1.0f);
  const glm::vec3 center_result =
      state.local_to_composition * cel_center;
  EXPECT_NEAR(center_result.x, 970.0f, 1e-3f);
  EXPECT_NEAR(center_result.y, 560.0f, 1e-3f);

  // The cel top-left is rotated and scaled around the cel center.
  // T(0,0) -> T(-960,-540) -> S(2, 0.5) -> R(pi/4) -> T(960,540) -> T(10,20)
  // = (10 + 960*cos - 540*sin - 1920 + 270, 20 + 960*sin + 540*cos - 270*sin - 1080)
  // Using cos=sin=sqrt(2)/2: roughly (-196.6, -988.3).
  const glm::vec3 cel_top_left(0.0f, 0.0f, 1.0f);
  const glm::vec3 tl_result = state.local_to_composition * cel_top_left;
  EXPECT_NEAR(tl_result.x, -196.6f, 1.0f);
  EXPECT_NEAR(tl_result.y, -988.3f, 1.0f);
}

TEST(CompositionRendererTest, SourceInstanceNonZeroAnchorPassesThrough) {
  // A non-zero anchor (set via the overlay drag) must survive the
  // render-time pivot fallback untouched. Scale/rotation pivot
  // around the user-set point, not the geometry center.
  AnimationAPP::Composition composition = makeCompositionWithOneRasterLayer();
  AnimationAPP::Layer& layer = composition.layers[0];
  AnimationAPP::LayerTransform authored;
  authored.position = {0.0f, 0.0f};
  authored.scale = {2.0f, 1.0f};
  authored.rotation_radians = 0.0f;
  authored.anchor = {30.0f, 20.0f};
  layer.source_instance_transforms[77u] = authored;

  AnimationAPP::LayerRenderTransform state;
  ASSERT_TRUE(AnimationAPP::build_layer_render_transform(
      composition,
      layer,
      AnimationAPP::FrameTime{0},
      AnimationAPP::TransformTargetKind::SourceInstance,
      77u,
      AnimationAPP::make_full_source_geometry(
          layer.content.raster.width,
          layer.content.raster.height,
          layer.content_revision),
      &state));

  EXPECT_FLOAT_EQ(state.authored_transform.anchor[0], 30.0f);
  EXPECT_FLOAT_EQ(state.authored_transform.anchor[1], 20.0f);

  // Anchor is invariant under scale/rotation, so it maps to itself.
  const glm::vec3 anchor_point(30.0f, 20.0f, 1.0f);
  const glm::vec3 anchor_result =
      state.local_to_composition * anchor_point;
  EXPECT_NEAR(anchor_result.x, 30.0f, 1e-3f);
  EXPECT_NEAR(anchor_result.y, 20.0f, 1e-3f);

  // A point 100 units to the right of the anchor scales 2x along x
  // and stays at y=20. (130, 20) -> T(-30,-20) -> S(2,1) -> T(30,20)
  // = (30 + 2*(130-30), 20) = (230, 20).
  const glm::vec3 far_point(130.0f, 20.0f, 1.0f);
  const glm::vec3 far_result = state.local_to_composition * far_point;
  EXPECT_NEAR(far_result.x, 230.0f, 1e-3f);
  EXPECT_NEAR(far_result.y, 20.0f, 1e-3f);
}

TEST(CompositionRendererTest, BuildLayerRenderTransformRejectsSingularTransform) {
  AnimationAPP::Composition composition = makeCompositionWithOneRasterLayer();
  AnimationAPP::Layer& layer = composition.layers[0];
  layer.transform.scale = {0.0f, 1.0f};

  AnimationAPP::LayerRenderTransform state;
  EXPECT_FALSE(buildRasterRenderTransform(layer, composition, &state));
}

}  // namespace
