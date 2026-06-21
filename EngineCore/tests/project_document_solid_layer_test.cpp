#include "project/project_document.h"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <limits>

namespace {

AnimationAPP::ProjectDocument make_single_composition() {
  AnimationAPP::CompositionCreateParams params;
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_project_document(params);
  document.default_composition_id = document.compositions.front().id;
  document.active_composition_id = document.compositions.front().id;
  return document;
}

}  // namespace

TEST(ProjectDocumentSolidLayerTest, CreateSolidLayerAppendsLayerWithRgba) {
  AnimationAPP::ProjectDocument document = make_single_composition();
  const std::uint32_t composition_id = document.active_composition_id;
  const std::array<float, 4> rgba{0.25f, 0.5f, 0.75f, 1.0f};
  AnimationAPP::Layer *layer = AnimationAPP::create_solid_layer(
      document, composition_id, rgba, /*label_slot=*/3u,
      /*name=*/"My Solid");
  ASSERT_NE(layer, nullptr);
  EXPECT_EQ(layer->kind, AnimationAPP::LayerKind::Solid);
  EXPECT_EQ(layer->name, "My Solid");
  EXPECT_FLOAT_EQ(layer->solid_rgba[0], 0.25f);
  EXPECT_FLOAT_EQ(layer->solid_rgba[1], 0.5f);
  EXPECT_FLOAT_EQ(layer->solid_rgba[2], 0.75f);
  EXPECT_FLOAT_EQ(layer->solid_rgba[3], 1.0f);
  EXPECT_EQ(layer->label_slot, 3u);
  EXPECT_TRUE(AnimationAPP::is_solid_layer(*layer));
  EXPECT_TRUE(AnimationAPP::is_renderable_layer(
      *layer, AnimationAPP::FrameTime{0, 0u}));
}

TEST(ProjectDocumentSolidLayerTest, CreateSolidLayerDefaultsNameWhenEmpty) {
  AnimationAPP::ProjectDocument document = make_single_composition();
  const std::uint32_t composition_id = document.active_composition_id;
  AnimationAPP::Layer *layer = AnimationAPP::create_solid_layer(
      document, composition_id, std::array<float, 4>{1.0f, 1.0f, 1.0f, 1.0f},
      0u);
  ASSERT_NE(layer, nullptr);
  EXPECT_FALSE(layer->name.empty());
  EXPECT_NE(layer->name.find("Solid"), std::string::npos);
}

TEST(ProjectDocumentSolidLayerTest, CreateSolidLayerRejectsInvalidArgs) {
  AnimationAPP::ProjectDocument document = make_single_composition();
  const std::uint32_t composition_id = document.active_composition_id;
  EXPECT_EQ(AnimationAPP::create_solid_layer(
                document, /*composition_id=*/99999u,
                std::array<float, 4>{1.0f, 1.0f, 1.0f, 1.0f}, 0u),
            nullptr);
  EXPECT_EQ(AnimationAPP::create_solid_layer(
                document, composition_id,
                std::array<float, 4>{1.0f, 1.0f, 1.0f, 1.0f},
                /*label_slot=*/200u),
            nullptr);
  const std::array<float, 4> nan_rgba{
      std::numeric_limits<float>::quiet_NaN(), 0.0f, 0.0f, 1.0f};
  EXPECT_EQ(AnimationAPP::create_solid_layer(document, composition_id,
                                              nan_rgba, 0u),
            nullptr);
}

TEST(ProjectDocumentSolidLayerTest, SetSolidColorUpdatesExistingLayer) {
  AnimationAPP::ProjectDocument document = make_single_composition();
  const std::uint32_t composition_id = document.active_composition_id;
  AnimationAPP::Layer *layer = AnimationAPP::create_solid_layer(
      document, composition_id, std::array<float, 4>{0.0f, 0.0f, 0.0f, 1.0f},
      0u);
  ASSERT_NE(layer, nullptr);
  const std::uint64_t before_content = layer->content_revision;
  EXPECT_TRUE(AnimationAPP::set_layer_solid_color(
      document, composition_id, layer->id,
      std::array<float, 4>{0.1f, 0.2f, 0.3f, 0.4f}));
  EXPECT_FLOAT_EQ(layer->solid_rgba[0], 0.1f);
  EXPECT_FLOAT_EQ(layer->solid_rgba[1], 0.2f);
  EXPECT_FLOAT_EQ(layer->solid_rgba[2], 0.3f);
  EXPECT_FLOAT_EQ(layer->solid_rgba[3], 0.4f);
  EXPECT_GT(layer->content_revision, before_content);
}

TEST(ProjectDocumentSolidLayerTest, SetSolidColorRejectsNonSolidAndNaN) {
  AnimationAPP::ProjectDocument document = make_single_composition();
  const std::uint32_t composition_id = document.active_composition_id;
  // No layer created yet.
  EXPECT_FALSE(AnimationAPP::set_layer_solid_color(
      document, composition_id, /*layer_id=*/42u,
      std::array<float, 4>{1.0f, 1.0f, 1.0f, 1.0f}));
  AnimationAPP::Layer *layer = AnimationAPP::create_solid_layer(
      document, composition_id, std::array<float, 4>{0.0f, 0.0f, 0.0f, 1.0f},
      0u);
  ASSERT_NE(layer, nullptr);
  const std::array<float, 4> nan_rgba{
      std::numeric_limits<float>::quiet_NaN(), 0.0f, 0.0f, 1.0f};
  EXPECT_FALSE(AnimationAPP::set_layer_solid_color(
      document, composition_id, layer->id, nan_rgba));
  // Replace with adjustment layer: set must still refuse.
  layer->kind = AnimationAPP::LayerKind::Adjustment;
  EXPECT_FALSE(AnimationAPP::set_layer_solid_color(
      document, composition_id, layer->id,
      std::array<float, 4>{1.0f, 1.0f, 1.0f, 1.0f}));
}
