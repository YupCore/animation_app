#include "project/project_document.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

namespace {

TEST(OnionSkinTest, FindRasterExposureReturnsContainingSpan) {
    AnimationAPP::ProjectDocument document =
        AnimationAPP::make_default_project_document();
    AnimationAPP::Composition* composition = AnimationAPP::find_composition_by_id(
        document,
        document.active_composition_id);
    ASSERT_NE(composition, nullptr);
    ASSERT_NE(AnimationAPP::create_raster_layer(
                  document,
                  composition->id,
                  AnimationAPP::ExposureCreationMode::HoldUntilNext),
              nullptr);
    AnimationAPP::Layer* layer =
        AnimationAPP::find_layer_by_id(*composition, composition->active_layer_id);
    ASSERT_NE(layer, nullptr);
    ASSERT_LT(layer->raster_layer_index, composition->raster_layers.size());

    AnimationAPP::RasterLayer& raster =
        composition->raster_layers[layer->raster_layer_index];
    ASSERT_FALSE(raster.exposures.empty());
    raster.exposures.clear();
    raster.exposures.push_back({0, 2, 0u});

    const AnimationAPP::ExposureSpan* frame0 =
        AnimationAPP::find_raster_exposure(raster, AnimationAPP::FrameTime{0});
    ASSERT_NE(frame0, nullptr);
    EXPECT_EQ(frame0->start, 0);

    EXPECT_NE(
        AnimationAPP::find_raster_exposure(raster, AnimationAPP::FrameTime{1}),
        nullptr);
    EXPECT_EQ(
        AnimationAPP::find_raster_exposure(raster, AnimationAPP::FrameTime{2}),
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
                  AnimationAPP::ExposureCreationMode::HoldUntilNext),
              nullptr);
    AnimationAPP::Layer* layer =
        AnimationAPP::find_layer_by_id(*composition, composition->active_layer_id);
    ASSERT_NE(layer, nullptr);
    ASSERT_LT(layer->raster_layer_index, composition->raster_layers.size());

    AnimationAPP::RasterLayer& canonical =
        composition->raster_layers[layer->raster_layer_index];
    canonical.exposures.clear();
    canonical.exposures.push_back({2, 1, 1u});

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
                  AnimationAPP::ExposureCreationMode::HoldUntilNext),
              nullptr);
    AnimationAPP::Layer* layer =
        AnimationAPP::find_layer_by_id(*composition, composition->active_layer_id);
    ASSERT_NE(layer, nullptr);

    AnimationAPP::RasterLayer& raster =
        composition->raster_layers[layer->raster_layer_index];
    raster.exposures.clear();
    raster.exposures.push_back({0, 3, 7u});
    raster.exposures.push_back({3, 2, 9u});

    AnimationAPP::DrawingId payload_id = AnimationAPP::kInvalidDrawingId;
    ASSERT_TRUE(AnimationAPP::resolve_raster_drawing_for_frame(
        raster,
        AnimationAPP::FrameTime{2},
        &payload_id));
    EXPECT_EQ(payload_id, 7u);

    ASSERT_TRUE(AnimationAPP::resolve_raster_drawing_for_frame(
        raster,
        AnimationAPP::FrameTime{3},
        &payload_id));
    EXPECT_EQ(payload_id, 9u);
}

TEST(OnionSkinTest, DistinctDrawingSamplingSkipsHeldCurrentDrawing) {
    AnimationAPP::RasterLayer raster;
    raster.layer_id = 1u;
    raster.width = 8u;
    raster.height = 8u;
    raster.exposures = {
        {0, 4, 10u},
        {4, 2, 20u},
        {6, 2, 30u},
    };

    AnimationAPP::OnionSkinSettings settings;
    settings.enabled = true;
    settings.previous_count = 1u;
    settings.next_count = 1u;
    settings.sampling = AnimationAPP::OnionSkinSampling::ByDistinctDrawing;

    std::vector<AnimationAPP::DrawingId> previous;
    std::vector<AnimationAPP::DrawingId> next;
    ASSERT_TRUE(AnimationAPP::collect_raster_drawings_for_onion_skin(
        raster,
        AnimationAPP::FrameTime{4},
        8,
        settings,
        &previous,
        &next));

    ASSERT_EQ(previous.size(), 1u);
    EXPECT_EQ(previous[0], 10u);
    ASSERT_EQ(next.size(), 1u);
    EXPECT_EQ(next[0], 30u);
}

TEST(OnionSkinTest, DistinctDrawingSamplingSkipsHeldRunsInPlanExample) {
    AnimationAPP::RasterLayer raster;
    raster.layer_id = 1u;
    raster.width = 8u;
    raster.height = 8u;
    raster.exposures = {
        {0, 4, 10u}, // A A A A
        {4, 2, 20u}, // B B
        {6, 2, 30u}, // C C
    };

    AnimationAPP::OnionSkinSettings settings;
    settings.enabled = true;
    settings.previous_count = 1u;
    settings.next_count = 2u;
    settings.sampling = AnimationAPP::OnionSkinSampling::ByDistinctDrawing;

    std::vector<AnimationAPP::DrawingId> previous;
    std::vector<AnimationAPP::DrawingId> next;
    ASSERT_TRUE(AnimationAPP::collect_raster_drawings_for_onion_skin(
        raster,
        AnimationAPP::FrameTime{3},
        8,
        settings,
        &previous,
        &next));

    EXPECT_TRUE(previous.empty());
    ASSERT_EQ(next.size(), 2u);
    EXPECT_EQ(next[0], 20u);
    EXPECT_EQ(next[1], 30u);
}

TEST(OnionSkinTest, DistinctDrawingSamplingDoesNotReturnSameDrawingOnBothSides) {
    AnimationAPP::RasterLayer raster;
    raster.layer_id = 1u;
    raster.width = 8u;
    raster.height = 8u;
    raster.exposures = {
        {0, 5, 10u},  // A
        {5, 11, 20u}, // B
        {16, 14, 30u}, // C
        {30, 5, 10u}, // A again, reused drawing
    };

    AnimationAPP::OnionSkinSettings settings;
    settings.enabled = true;
    settings.previous_count = 2u;
    settings.next_count = 2u;
    settings.sampling = AnimationAPP::OnionSkinSampling::ByDistinctDrawing;

    std::vector<AnimationAPP::DrawingId> previous;
    std::vector<AnimationAPP::DrawingId> next;
    ASSERT_TRUE(AnimationAPP::collect_raster_drawings_for_onion_skin(
        raster,
        AnimationAPP::FrameTime{8},
        35,
        settings,
        &previous,
        &next));

    ASSERT_EQ(previous.size(), 1u);
    EXPECT_EQ(previous[0], 10u);
    ASSERT_EQ(next.size(), 1u);
    EXPECT_EQ(next[0], 30u);
}

TEST(OnionSkinTest, TimelineFrameSamplingSkipsDuplicateAndCurrentDrawingIds) {
    AnimationAPP::RasterLayer raster;
    raster.layer_id = 1u;
    raster.width = 8u;
    raster.height = 8u;
    raster.exposures = {
        {0, 4, 10u},
        {4, 2, 20u},
        {6, 2, 30u},
    };

    AnimationAPP::OnionSkinSettings settings;
    settings.enabled = true;
    settings.previous_count = 2u;
    settings.next_count = 2u;
    settings.sampling = AnimationAPP::OnionSkinSampling::ByTimelineFrame;

    std::vector<AnimationAPP::DrawingId> previous;
    std::vector<AnimationAPP::DrawingId> next;
    ASSERT_TRUE(AnimationAPP::collect_raster_drawings_for_onion_skin(
        raster,
        AnimationAPP::FrameTime{4},
        8,
        settings,
        &previous,
        &next));

    ASSERT_EQ(previous.size(), 1u);
    EXPECT_EQ(previous[0], 10u);
    ASSERT_EQ(next.size(), 1u);
    EXPECT_EQ(next[0], 30u);
}

TEST(OnionSkinTest, DisabledSamplingReturnsNoPayloads) {
    AnimationAPP::RasterLayer raster;
    raster.layer_id = 1u;
    raster.width = 8u;
    raster.height = 8u;
    raster.exposures = {
        {0, 1, 10u},
        {1, 1, 20u},
    };

    AnimationAPP::OnionSkinSettings settings;
    settings.enabled = false;
    settings.previous_count = 1u;
    settings.next_count = 1u;

    std::vector<AnimationAPP::DrawingId> previous{99u};
    std::vector<AnimationAPP::DrawingId> next{99u};
    ASSERT_TRUE(AnimationAPP::collect_raster_drawings_for_onion_skin(
        raster,
        AnimationAPP::FrameTime{1},
        2,
        settings,
        &previous,
        &next));

    EXPECT_TRUE(previous.empty());
    EXPECT_TRUE(next.empty());
}

} // namespace
