#include "project/project_document.h"

#include <gtest/gtest.h>

namespace {

TEST(OnionSkinTest, FindRasterExposureReturnsExactFrameOnly) {
    AnimationAPP::ProjectDocument document =
        AnimationAPP::make_default_project_document();
    AnimationAPP::Composition* composition = AnimationAPP::find_composition_by_id(
        document,
        document.active_composition_id);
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

    AnimationAPP::RasterLayer& raster =
        composition->raster_layers[layer->raster_layer_index];
    ASSERT_FALSE(raster.exposures.empty());
    raster.exposure_mode = AnimationAPP::RasterExposureMode::ExactFrame;

    const AnimationAPP::RasterLayer::RasterFrameExposure* frame0 =
        AnimationAPP::find_raster_exposure(raster, AnimationAPP::FrameTime{0});
    ASSERT_NE(frame0, nullptr);
    EXPECT_EQ(frame0->frame_index, 0);

    EXPECT_EQ(
        AnimationAPP::find_raster_exposure(raster, AnimationAPP::FrameTime{1}),
        nullptr);
}

TEST(OnionSkinTest, EditableRasterLayerFollowsActiveFrameExposure) {
    AnimationAPP::ProjectDocument document =
        AnimationAPP::make_default_project_document();
    AnimationAPP::Composition* composition = AnimationAPP::find_composition_by_id(
        document,
        document.active_composition_id);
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
    canonical.exposures.push_back({2, 1u});

    ASSERT_TRUE(composition->set_active_frame(AnimationAPP::FrameTime{2}));
    AnimationAPP::RasterLayer* resolved =
        AnimationAPP::find_editable_raster_layer(
            document,
            document.active_composition_id,
            composition->active_layer_id);
    ASSERT_NE(resolved, nullptr);
    EXPECT_EQ(resolved->layer_id, layer->id);

    ASSERT_TRUE(composition->set_active_frame(AnimationAPP::FrameTime{1}));
    EXPECT_EQ(
        AnimationAPP::find_editable_raster_layer(
            document,
            document.active_composition_id,
            composition->active_layer_id),
        nullptr);
}

TEST(OnionSkinTest, HoldUntilNextExposureUsesPreviousPayload) {
    AnimationAPP::ProjectDocument document =
        AnimationAPP::make_default_project_document();
    AnimationAPP::Composition* composition = AnimationAPP::find_composition_by_id(
        document,
        document.active_composition_id);
    ASSERT_NE(composition, nullptr);
    ASSERT_NE(AnimationAPP::create_raster_layer(
                  document,
                  composition->id,
                  AnimationAPP::RasterExposureMode::HoldUntilNext),
              nullptr);
    AnimationAPP::Layer* layer =
        AnimationAPP::find_layer_by_id(*composition, composition->active_layer_id);
    ASSERT_NE(layer, nullptr);

    AnimationAPP::RasterLayer& raster =
        composition->raster_layers[layer->raster_layer_index];
    raster.exposure_mode = AnimationAPP::RasterExposureMode::HoldUntilNext;
    raster.exposures.clear();
    raster.exposures.push_back({0, 7u});
    raster.exposures.push_back({3, 9u});

    std::uint32_t payload_id = AnimationAPP::kInvalidRasterPayloadId;
    ASSERT_TRUE(AnimationAPP::resolve_raster_payload_for_frame(
        raster,
        AnimationAPP::FrameTime{2},
        raster.exposure_mode,
        &payload_id));
    EXPECT_EQ(payload_id, 7u);

    ASSERT_TRUE(AnimationAPP::resolve_raster_payload_for_frame(
        raster,
        AnimationAPP::FrameTime{3},
        raster.exposure_mode,
        &payload_id));
    EXPECT_EQ(payload_id, 9u);
}

} // namespace
