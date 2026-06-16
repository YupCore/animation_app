#include "project/project_document.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>

namespace {

AnimationAPP::Layer make_raster_layer(
    std::uint32_t layer_id,
    std::uint32_t width,
    std::uint32_t height,
    AnimationAPP::DrawingId payload_id) {
  AnimationAPP::Layer layer;
  layer.id = layer_id;
  layer.name = "Raster";
  layer.kind = AnimationAPP::LayerKind::Raster;
  layer.visible = true;
  layer.opacity = 1.0f;
  layer.content.raster.width = width;
  layer.content.raster.height = height;
  layer.content.raster.drawing_token = layer_id;
  layer.content.raster.exposures.push_back({0, 1, payload_id});
  return layer;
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

TEST(RendererRasterLayerTest, CreatedRasterLayerStartsWithoutEditableExposure) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition* composition = AnimationAPP::find_composition_by_id(
      document, document.active_composition_id);
  ASSERT_NE(composition, nullptr);
  ASSERT_NE(AnimationAPP::create_raster_layer(
                document,
                composition->id,
                AnimationAPP::ExposureCreationMode::HoldUntilNext),
            nullptr);

  AnimationAPP::Layer* active_layer =
      AnimationAPP::find_layer_by_id(*composition, composition->active_layer_id);
  ASSERT_NE(active_layer, nullptr);

  AnimationAPP::RasterLayer* raster = AnimationAPP::raster_content(*active_layer);
  ASSERT_NE(raster, nullptr);
  EXPECT_EQ(raster->width, composition->width);
  EXPECT_EQ(raster->height, composition->height);
  EXPECT_TRUE(raster->exposures.empty());
  EXPECT_EQ(AnimationAPP::find_editable_raster_layer(
                document,
                document.active_composition_id,
                composition->active_layer_id),
            nullptr);
}

TEST(RendererRasterLayerTest, BlankFrameCreatesEditableRasterExposure) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition* composition = AnimationAPP::find_composition_by_id(
      document, document.active_composition_id);
  ASSERT_NE(composition, nullptr);
  ASSERT_NE(AnimationAPP::create_raster_layer(
                document,
                composition->id,
                AnimationAPP::ExposureCreationMode::HoldUntilNext),
            nullptr);

  AnimationAPP::DrawingId drawing_id = AnimationAPP::kInvalidDrawingId;
  ASSERT_TRUE(AnimationAPP::create_blank_frame(
      document,
      document.active_composition_id,
      composition->active_layer_id,
      composition->active_frame,
      &drawing_id));
  EXPECT_NE(drawing_id, AnimationAPP::kInvalidDrawingId);

  AnimationAPP::RasterLayer* raster = AnimationAPP::find_editable_raster_layer(
      document,
      document.active_composition_id,
      composition->active_layer_id);
  ASSERT_NE(raster, nullptr);

  EXPECT_EQ(raster->width, composition->width);
  EXPECT_EQ(raster->height, composition->height);
  ASSERT_EQ(raster->exposures.size(), 1u);
  EXPECT_EQ(raster->exposures.front().drawing_id, drawing_id);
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
                AnimationAPP::ExposureCreationMode::HoldUntilNext),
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

TEST(RendererRasterLayerTest, OutOfRangeRasterLayerIsNotEditable) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition* composition = AnimationAPP::find_composition_by_id(
      document, document.active_composition_id);
  ASSERT_NE(composition, nullptr);
  ASSERT_NE(AnimationAPP::create_raster_layer(
                document,
                composition->id,
                AnimationAPP::ExposureCreationMode::HoldUntilNext),
            nullptr);
  AnimationAPP::Layer* active_layer =
      AnimationAPP::find_layer_by_id(*composition, composition->active_layer_id);
  ASSERT_NE(active_layer, nullptr);

  active_layer->frame_range.start_frame = 24;
  active_layer->frame_range.end_frame_exclusive = 48;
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
                AnimationAPP::ExposureCreationMode::HoldUntilNext),
            nullptr);
  AnimationAPP::Layer* active_layer =
      AnimationAPP::find_layer_by_id(*composition, composition->active_layer_id);
  ASSERT_NE(active_layer, nullptr);

  active_layer->kind = static_cast<AnimationAPP::LayerKind>(255u);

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
                AnimationAPP::ExposureCreationMode::HoldUntilNext),
            nullptr);

  const std::uint32_t second_layer_id = 2u;
  composition->layers.push_back(
      make_raster_layer(second_layer_id, 640u, 360u, 0u));

  composition->active_layer_id = second_layer_id;
  AnimationAPP::RasterLayer* raster = AnimationAPP::find_editable_raster_layer(
      document,
      document.active_composition_id,
      composition->active_layer_id);
  ASSERT_NE(raster, nullptr);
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
                AnimationAPP::ExposureCreationMode::HoldUntilNext),
            nullptr);
  AnimationAPP::Layer* layer =
      AnimationAPP::find_layer_by_id(*composition, composition->active_layer_id);
  ASSERT_NE(layer, nullptr);

  AnimationAPP::RasterLayer* canonical = AnimationAPP::raster_content(*layer);
  ASSERT_NE(canonical, nullptr);
  canonical->exposures.clear();
  canonical->exposures.push_back({0, 1, 0u});
  canonical->exposures.push_back({3, 1, 1u});
  composition->duration_frames = 8u;
  composition->active_frame.frame_index = 3;

  AnimationAPP::RasterLayer* raster = AnimationAPP::find_editable_raster_layer(
      document,
      document.active_composition_id,
      composition->active_layer_id);
  ASSERT_NE(raster, nullptr);
  EXPECT_EQ(raster, canonical);
  EXPECT_EQ(raster->width, composition->width);
  EXPECT_EQ(raster->height, composition->height);

  AnimationAPP::DrawingId payload_id = AnimationAPP::kInvalidDrawingId;
  ASSERT_TRUE(AnimationAPP::resolve_raster_drawing_for_frame(
      *canonical,
      composition->active_frame,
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
                AnimationAPP::ExposureCreationMode::HoldUntilNext),
            nullptr);
  AnimationAPP::Layer* layer =
      AnimationAPP::find_layer_by_id(*composition, composition->active_layer_id);
  ASSERT_NE(layer, nullptr);

  AnimationAPP::RasterLayer* canonical = AnimationAPP::raster_content(*layer);
  ASSERT_NE(canonical, nullptr);
  canonical->exposures.clear();
  canonical->exposures.push_back({2, 1, AnimationAPP::kInvalidDrawingId});
  composition->duration_frames = 8u;
  composition->active_frame.frame_index = 2;

  EXPECT_EQ(AnimationAPP::find_editable_raster_layer(
                document,
                document.active_composition_id,
                composition->active_layer_id),
            nullptr);
}
