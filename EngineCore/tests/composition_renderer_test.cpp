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

TEST(CompositionRendererTest, BuildLayerRenderTransformRejectsSingularTransform) {
  AnimationAPP::Composition composition = makeCompositionWithOneRasterLayer();
  AnimationAPP::Layer& layer = composition.layers[0];
  layer.transform.scale = {0.0f, 1.0f};

  AnimationAPP::LayerRenderTransform state;
  EXPECT_FALSE(buildRasterRenderTransform(layer, composition, &state));
}

}  // namespace
