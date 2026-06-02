#include "rendering/composition/layer_composite_state_builder.h"
#include "rendering/composition/composition_renderer.h"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>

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

TEST(CompositionRendererTest, BuildLayerCompositeStateClampsOpacity) {
  AnimationAPP::Composition composition = makeCompositionWithOneRasterLayer();
  AnimationAPP::Layer& layer = composition.layers[0];
  layer.opacity = 2.5f;

  AnimationAPP::LayerCompositeState state;
  ASSERT_TRUE(AnimationAPP::buildLayerCompositeState(
      layer, composition, AnimationAPP::FrameTime{0}, &state));
  EXPECT_FLOAT_EQ(state.opacity, 1.0f);

  layer.opacity = -0.3f;
  ASSERT_TRUE(AnimationAPP::buildLayerCompositeState(
      layer, composition, AnimationAPP::FrameTime{0}, &state));
  EXPECT_FLOAT_EQ(state.opacity, 0.0f);
}

TEST(CompositionRendererTest, BuildLayerCompositeStateRejectsInvalidPayload) {
  AnimationAPP::Composition composition = makeCompositionWithOneRasterLayer();
  AnimationAPP::Layer& layer = composition.layers[0];

  layer.kind = AnimationAPP::LayerKind::Composition;
  AnimationAPP::LayerCompositeState state;
  EXPECT_FALSE(AnimationAPP::buildLayerCompositeState(
      layer, composition, AnimationAPP::FrameTime{0}, &state));

  layer.kind = AnimationAPP::LayerKind::Raster;
  layer.content.raster.width = 0u;
  EXPECT_FALSE(AnimationAPP::buildLayerCompositeState(
      layer, composition, AnimationAPP::FrameTime{0}, &state));
}

TEST(CompositionRendererTest, BuildLayerCompositeStateAppliesTransformInverse) {
  AnimationAPP::Composition composition = makeCompositionWithOneRasterLayer();
  AnimationAPP::Layer& layer = composition.layers[0];
  layer.transform.position = {64.0f, 32.0f};
  layer.transform.scale = {2.0f, 0.5f};
  layer.transform.rotation_radians = 0.0f;
  layer.transform.anchor = {0.0f, 0.0f};

  AnimationAPP::LayerCompositeState state;
  ASSERT_TRUE(AnimationAPP::buildLayerCompositeState(
      layer, composition, AnimationAPP::FrameTime{0}, &state));

  // Inverse translation appears in the homogeneous row.
  EXPECT_NEAR(state.composition_to_layer[2][0], -32.0f, 1e-4f);
  EXPECT_NEAR(state.composition_to_layer[2][1], -64.0f, 1e-4f);
}

TEST(CompositionRendererTest, BuildLayerCompositeStateCentersSmallerRasterPayload) {
  AnimationAPP::Composition composition = makeCompositionWithOneRasterLayer();
  composition.width = 64u;
  composition.height = 32u;
  AnimationAPP::RasterLayer& raster = composition.layers[0].content.raster;
  raster.width = 32u;
  raster.height = 16u;

  AnimationAPP::LayerCompositeState state;
  ASSERT_TRUE(AnimationAPP::buildLayerCompositeState(
      composition.layers[0],
      composition,
      AnimationAPP::FrameTime{0},
      &state));

  EXPECT_NEAR(state.composition_to_layer[2][0], -16.0f, 1e-4f);
  EXPECT_NEAR(state.composition_to_layer[2][1], -8.0f, 1e-4f);
}

TEST(CompositionRendererTest, BuildLayerRectUsesRasterPayloadSize) {
  AnimationAPP::Composition composition = makeCompositionWithOneRasterLayer();
  composition.width = 64u;
  composition.height = 32u;
  AnimationAPP::RasterLayer& raster = composition.layers[0].content.raster;
  raster.width = 32u;
  raster.height = 16u;

  AnimationAPP::LayerRect rect;
  ASSERT_TRUE(AnimationAPP::build_layer_rect(
      composition.layers[0],
      composition,
      AnimationAPP::FrameTime{0},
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

TEST(CompositionRendererTest, BuildLayerCompositeStateRejectsSingularTransform) {
  AnimationAPP::Composition composition = makeCompositionWithOneRasterLayer();
  AnimationAPP::Layer& layer = composition.layers[0];
  layer.transform.scale = {0.0f, 1.0f};

  AnimationAPP::LayerCompositeState state;
  EXPECT_FALSE(AnimationAPP::buildLayerCompositeState(
      layer, composition, AnimationAPP::FrameTime{0}, &state));
}

}  // namespace
