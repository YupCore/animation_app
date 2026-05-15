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
    AnimationAPP::Layer* layer =
        AnimationAPP::find_layer_by_id(*composition, document.active_layer_id);
    ASSERT_NE(layer, nullptr);
    ASSERT_LT(layer->payload_index, composition->raster_layers.size());

    AnimationAPP::RasterLayer& raster =
        composition->raster_layers[layer->payload_index];
    ASSERT_FALSE(raster.exposures.empty());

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
    AnimationAPP::Layer* layer =
        AnimationAPP::find_layer_by_id(*composition, document.active_layer_id);
    ASSERT_NE(layer, nullptr);
    ASSERT_LT(layer->payload_index, composition->raster_layers.size());

    AnimationAPP::RasterLayer additional;
    additional.layer_id = layer->id;
    additional.width = composition->width;
    additional.height = composition->height;
    const std::uint32_t additional_index =
        static_cast<std::uint32_t>(composition->raster_layers.size());
    composition->raster_layers.push_back(additional);

    AnimationAPP::RasterLayer& canonical =
        composition->raster_layers[layer->payload_index];
    canonical.exposures.push_back({2, additional_index});

    ASSERT_TRUE(composition->set_active_frame(AnimationAPP::FrameTime{2}));
    AnimationAPP::RasterLayer* resolved =
        AnimationAPP::find_editable_raster_layer(
            document,
            document.active_composition_id,
            document.active_layer_id);
    ASSERT_NE(resolved, nullptr);
    EXPECT_EQ(resolved->layer_id, layer->id);

    ASSERT_TRUE(composition->set_active_frame(AnimationAPP::FrameTime{1}));
    EXPECT_EQ(
        AnimationAPP::find_editable_raster_layer(
            document,
            document.active_composition_id,
            document.active_layer_id),
        nullptr);
}

} // namespace

