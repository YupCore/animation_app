#include "rendering/composition/composition_layer_source_resolver.h"

#include <gtest/gtest.h>

namespace {

AnimationAPP::Layer makeCompositionLayer(
    std::uint32_t layer_id,
    std::uint32_t source_composition_id) {
  AnimationAPP::Layer layer;
  layer.id = layer_id;
  layer.kind = AnimationAPP::LayerKind::Composition;
  layer.visible = true;
  layer.opacity = 0.5f;
  layer.content.composition.source_composition_id = source_composition_id;
  return layer;
}

TEST(CompositionLayerSourceResolverTest, ResolveLayerBuildsChildCompositionSourceState) {
  AnimationAPP::ProjectDocument document;

  AnimationAPP::Composition parent;
  parent.id = 1u;
  parent.width = 1920u;
  parent.height = 1080u;

  AnimationAPP::Composition source;
  source.id = 2u;
  source.width = 640u;
  source.height = 360u;

  AnimationAPP::Layer layer = makeCompositionLayer(10u, source.id);
  layer.transform.position = {100.0f, 50.0f};
  layer.transform.scale = {2.0f, 1.5f};
  parent.layers.push_back(layer);

  document.compositions.push_back(parent);
  document.compositions.push_back(source);

  AnimationAPP::CompositionLayerSourceResolver resolver;
  AnimationAPP::CompositionLayerSourceResult result;
  ASSERT_TRUE(resolver.resolveLayer(
      document,
      document.compositions[0],
      document.compositions[0].layers[0],
      AnimationAPP::FrameTime{0},
      &result));

  ASSERT_NE(result.layer, nullptr);
  ASSERT_NE(result.source_composition, nullptr);
  EXPECT_EQ(result.layer->id, 10u);
  EXPECT_EQ(result.source_composition->id, 2u);
  EXPECT_EQ(
      AnimationAPP::resolved_geometry_full_width(
          result.render_transform.source_geometry),
      640u);
  EXPECT_EQ(
      AnimationAPP::resolved_geometry_full_height(
          result.render_transform.source_geometry),
      360u);
  EXPECT_EQ(
      AnimationAPP::resolved_geometry_texture_width(
          result.render_transform.source_geometry),
      640u);
  EXPECT_EQ(
      AnimationAPP::resolved_geometry_texture_height(
          result.render_transform.source_geometry),
      360u);
}

TEST(CompositionLayerSourceResolverTest, ResolveLayerReturnsEmptyWhenFrameIsOutsideRange) {
  AnimationAPP::ProjectDocument document;

  AnimationAPP::Composition parent;
  parent.id = 3u;
  parent.width = 800u;
  parent.height = 600u;

  AnimationAPP::Composition source;
  source.id = 4u;
  source.width = 320u;
  source.height = 240u;

  AnimationAPP::Layer layer = makeCompositionLayer(30u, source.id);
  layer.frame_range.start_frame = 5;
  layer.frame_range.end_frame_exclusive = 10;
  parent.layers.push_back(layer);

  document.compositions.push_back(parent);
  document.compositions.push_back(source);

  AnimationAPP::CompositionLayerSourceResolver resolver;
  AnimationAPP::CompositionLayerSourceResult result;
  ASSERT_TRUE(resolver.resolveLayer(
      document,
      document.compositions[0],
      document.compositions[0].layers[0],
      AnimationAPP::FrameTime{0},
      &result));

  EXPECT_EQ(result.layer, nullptr);
  EXPECT_EQ(result.source_composition, nullptr);
}

}  // namespace
