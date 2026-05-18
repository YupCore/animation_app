#include "project/project_document.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>

namespace {

AnimationAPP::Layer make_raster_layer(
    std::uint32_t layer_id,
    std::uint32_t raster_layer_index) {
  AnimationAPP::Layer layer;
  layer.id = layer_id;
  layer.name = "Raster";
  layer.kind = AnimationAPP::LayerKind::Raster;
  layer.visible = true;
  layer.opacity = 1.0f;
  layer.raster_layer_index = raster_layer_index;
  return layer;
}

AnimationAPP::RasterLayer make_raster_payload(
    std::uint32_t layer_id,
    std::uint32_t width,
    std::uint32_t height,
    std::uint32_t payload_id) {
  AnimationAPP::RasterLayer raster;
  raster.layer_id = layer_id;
  raster.width = width;
  raster.height = height;
  raster.payload_token = layer_id;
  raster.exposures.push_back({0, payload_id});
  return raster;
}

}  // namespace

TEST(RendererRasterLayerTest, DefaultProjectHasNoEditableRasterLayer) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();

  AnimationAPP::Composition* composition = AnimationAPP::find_composition_by_id(
      document, document.active_composition_id);
  ASSERT_NE(composition, nullptr);
  EXPECT_EQ(composition->active_layer_id, 0u);

  EXPECT_EQ(AnimationAPP::find_editable_raster_layer(
                document,
                document.active_composition_id,
                composition->active_layer_id),
            nullptr);
}

TEST(RendererRasterLayerTest, CreatedRasterLayerResolvesActiveEditableRasterLayer) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition* composition = AnimationAPP::find_composition_by_id(
      document, document.active_composition_id);
  ASSERT_NE(composition, nullptr);
  ASSERT_NE(AnimationAPP::create_raster_layer(
                document,
                composition->id,
                AnimationAPP::RasterExposureMode::HoldUntilNext),
            nullptr);

  AnimationAPP::RasterLayer* raster = AnimationAPP::find_editable_raster_layer(
      document,
      document.active_composition_id,
      composition->active_layer_id);
  ASSERT_NE(raster, nullptr);

  EXPECT_EQ(raster->width, composition->width);
  EXPECT_EQ(raster->height, composition->height);
}

TEST(RendererRasterLayerTest, InvalidActiveLayerDoesNotFallbackToAnotherRasterLayer) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition* composition = AnimationAPP::find_composition_by_id(
      document, document.active_composition_id);
  ASSERT_NE(composition, nullptr);
  composition->active_layer_id = 9999u;

  EXPECT_EQ(AnimationAPP::find_editable_raster_layer(
                document,
                document.active_composition_id,
                composition->active_layer_id),
            nullptr);
}

TEST(RendererRasterLayerTest, HiddenRasterLayerIsNotEditable) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition* composition = AnimationAPP::find_composition_by_id(
      document, document.active_composition_id);
  ASSERT_NE(composition, nullptr);
  ASSERT_NE(AnimationAPP::create_raster_layer(
                document,
                composition->id,
                AnimationAPP::RasterExposureMode::HoldUntilNext),
            nullptr);
  AnimationAPP::Layer* active_layer =
      AnimationAPP::find_layer_by_id(*composition, composition->active_layer_id);
  ASSERT_NE(active_layer, nullptr);

  active_layer->visible = false;
  EXPECT_EQ(AnimationAPP::find_editable_raster_layer(
                document,
                document.active_composition_id,
                composition->active_layer_id),
            nullptr);
}

TEST(RendererRasterLayerTest, NonRasterActiveLayerIsNotEditable) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition* composition = AnimationAPP::find_composition_by_id(
      document, document.active_composition_id);
  ASSERT_NE(composition, nullptr);
  ASSERT_NE(AnimationAPP::create_raster_layer(
                document,
                composition->id,
                AnimationAPP::RasterExposureMode::HoldUntilNext),
            nullptr);
  AnimationAPP::Layer* active_layer =
      AnimationAPP::find_layer_by_id(*composition, composition->active_layer_id);
  ASSERT_NE(active_layer, nullptr);

  active_layer->kind = static_cast<AnimationAPP::LayerKind>(255u);
  active_layer->raster_layer_index = (std::numeric_limits<std::uint32_t>::max)();

  EXPECT_EQ(AnimationAPP::find_editable_raster_layer(
                document,
                document.active_composition_id,
                composition->active_layer_id),
            nullptr);
}

TEST(RendererRasterLayerTest, SwitchingActiveLayerReroutesEditableRasterTarget) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition* composition = AnimationAPP::find_composition_by_id(
      document, document.active_composition_id);
  ASSERT_NE(composition, nullptr);
  ASSERT_NE(AnimationAPP::create_raster_layer(
                document,
                composition->id,
                AnimationAPP::RasterExposureMode::HoldUntilNext),
            nullptr);

  const std::uint32_t second_layer_id = 2u;
  const std::uint32_t second_raster_layer_index =
      static_cast<std::uint32_t>(composition->raster_layers.size());
  composition->layers.push_back(
      make_raster_layer(second_layer_id, second_raster_layer_index));
  composition->raster_layers.push_back(
      make_raster_payload(second_layer_id, 640u, 360u, 0u));

  composition->active_layer_id = second_layer_id;
  AnimationAPP::RasterLayer* raster = AnimationAPP::find_editable_raster_layer(
      document,
      document.active_composition_id,
      composition->active_layer_id);
  ASSERT_NE(raster, nullptr);
  EXPECT_EQ(raster->layer_id, second_layer_id);
  EXPECT_EQ(raster->width, 640u);
  EXPECT_EQ(raster->height, 360u);
}

TEST(RendererRasterLayerTest, ActiveFrameExposureResolvesPayloadId) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition* composition = AnimationAPP::find_composition_by_id(
      document, document.active_composition_id);
  ASSERT_NE(composition, nullptr);
  ASSERT_NE(AnimationAPP::create_raster_layer(
                document,
                composition->id,
                AnimationAPP::RasterExposureMode::HoldUntilNext),
            nullptr);
  AnimationAPP::Layer* layer =
      AnimationAPP::find_layer_by_id(*composition, composition->active_layer_id);
  ASSERT_NE(layer, nullptr);
  ASSERT_LT(layer->raster_layer_index, composition->raster_layers.size());

  AnimationAPP::RasterLayer& canonical =
      composition->raster_layers[layer->raster_layer_index];
  canonical.exposure_mode = AnimationAPP::RasterExposureMode::ExactFrame;
  canonical.exposures.clear();
  canonical.exposures.push_back({0, 0u});
  canonical.exposures.push_back({3, 1u});
  composition->duration_frames = 8u;
  composition->active_frame.frame_index = 3;

  AnimationAPP::RasterLayer* raster = AnimationAPP::find_editable_raster_layer(
      document,
      document.active_composition_id,
      composition->active_layer_id);
  ASSERT_NE(raster, nullptr);
  EXPECT_EQ(raster, &canonical);
  EXPECT_EQ(raster->width, composition->width);
  EXPECT_EQ(raster->height, composition->height);

  std::uint32_t payload_id = AnimationAPP::kInvalidRasterPayloadId;
  ASSERT_TRUE(AnimationAPP::resolve_raster_payload_for_frame(
      canonical,
      composition->active_frame,
      canonical.exposure_mode,
      &payload_id));
  EXPECT_EQ(payload_id, 1u);
}

TEST(RendererRasterLayerTest, ExplicitBlankExposureIsNotEditable) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition* composition = AnimationAPP::find_composition_by_id(
      document, document.active_composition_id);
  ASSERT_NE(composition, nullptr);
  ASSERT_NE(AnimationAPP::create_raster_layer(
                document,
                composition->id,
                AnimationAPP::RasterExposureMode::HoldUntilNext),
            nullptr);
  AnimationAPP::Layer* layer =
      AnimationAPP::find_layer_by_id(*composition, composition->active_layer_id);
  ASSERT_NE(layer, nullptr);
  ASSERT_LT(layer->raster_layer_index, composition->raster_layers.size());

  AnimationAPP::RasterLayer& canonical =
      composition->raster_layers[layer->raster_layer_index];
  canonical.exposure_mode = AnimationAPP::RasterExposureMode::ExactFrame;
  canonical.exposures.clear();
  canonical.exposures.push_back({2, AnimationAPP::kInvalidRasterPayloadId});
  composition->duration_frames = 8u;
  composition->active_frame.frame_index = 2;

  EXPECT_EQ(AnimationAPP::find_editable_raster_layer(
                document,
                document.active_composition_id,
                composition->active_layer_id),
            nullptr);
}
