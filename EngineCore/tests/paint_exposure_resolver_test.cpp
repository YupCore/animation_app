#include "project/project_document.h"

#include <gtest/gtest.h>

namespace {

AnimationAPP::RasterLayer MakeRasterWithSpans() {
    AnimationAPP::RasterLayer raster;
    raster.layer_id = 1u;
    raster.width = 16u;
    raster.height = 16u;
    raster.exposures.push_back({2, 3, 10u});
    raster.exposures.push_back({6, 2, 20u});
    return raster;
}

} // namespace

TEST(PaintExposureResolverTest, ResolveInsideSpan) {
    AnimationAPP::RasterLayer raster = MakeRasterWithSpans();

    AnimationAPP::RasterDrawingResolveResult result;
    ASSERT_TRUE(AnimationAPP::resolve_drawing_for_frame(
        raster,
        AnimationAPP::FrameTime{4},
        &result));

    EXPECT_EQ(result.drawing_id, 10u);
    EXPECT_EQ(result.span_index, 0u);
    EXPECT_EQ(result.state, AnimationAPP::ExposureResolveState::InRange);
}

TEST(PaintExposureResolverTest, ResolveExplicitBlankSpan) {
    AnimationAPP::RasterLayer raster;
    raster.exposures.push_back({0, 2, 1u});
    raster.exposures.push_back({2, 1, AnimationAPP::kInvalidDrawingId});

    AnimationAPP::DrawingId payload_id = 99u;
    ASSERT_TRUE(AnimationAPP::resolve_raster_drawing_for_frame(
        raster,
        AnimationAPP::FrameTime{2},
        &payload_id));

    EXPECT_EQ(payload_id, AnimationAPP::kInvalidDrawingId);
}

TEST(PaintExposureResolverTest, NonePrePostRejectsOutsideRange) {
    AnimationAPP::RasterLayer raster = MakeRasterWithSpans();

    AnimationAPP::RasterDrawingResolveResult result;
    EXPECT_FALSE(AnimationAPP::resolve_drawing_for_frame(
        raster,
        AnimationAPP::FrameTime{1},
        &result));
    EXPECT_EQ(result.state, AnimationAPP::ExposureResolveState::BeforeRange);

    EXPECT_FALSE(AnimationAPP::resolve_drawing_for_frame(
        raster,
        AnimationAPP::FrameTime{8},
        &result));
    EXPECT_EQ(result.state, AnimationAPP::ExposureResolveState::AfterRange);
}

TEST(PaintExposureResolverTest, HoldPrePostClampsToNearestSpan) {
    AnimationAPP::RasterLayer raster = MakeRasterWithSpans();
    raster.pre_behavior = AnimationAPP::PrePostBehavior::Hold;
    raster.post_behavior = AnimationAPP::PrePostBehavior::Hold;

    AnimationAPP::RasterDrawingResolveResult result;
    ASSERT_TRUE(AnimationAPP::resolve_drawing_for_frame(
        raster,
        AnimationAPP::FrameTime{0},
        &result));
    EXPECT_EQ(result.drawing_id, 10u);
    EXPECT_EQ(result.state, AnimationAPP::ExposureResolveState::BeforeRange);

    ASSERT_TRUE(AnimationAPP::resolve_drawing_for_frame(
        raster,
        AnimationAPP::FrameTime{99},
        &result));
    EXPECT_EQ(result.drawing_id, 20u);
    EXPECT_EQ(result.state, AnimationAPP::ExposureResolveState::AfterRange);
}

TEST(PaintExposureResolverTest, LoopPrePostWrapsIntoRange) {
    AnimationAPP::RasterLayer raster;
    raster.exposures.push_back({0, 2, 10u});
    raster.exposures.push_back({2, 2, 20u});
    raster.pre_behavior = AnimationAPP::PrePostBehavior::Loop;
    raster.post_behavior = AnimationAPP::PrePostBehavior::Loop;

    AnimationAPP::RasterDrawingResolveResult result;
    ASSERT_TRUE(AnimationAPP::resolve_drawing_for_frame(
        raster,
        AnimationAPP::FrameTime{-1},
        &result));
    EXPECT_EQ(result.drawing_id, 20u);

    ASSERT_TRUE(AnimationAPP::resolve_drawing_for_frame(
        raster,
        AnimationAPP::FrameTime{4},
        &result));
    EXPECT_EQ(result.drawing_id, 10u);
}

TEST(PaintExposureResolverTest, PingPongPrePostReflectsIntoRange) {
    AnimationAPP::RasterLayer raster;
    raster.exposures.push_back({0, 2, 10u});
    raster.exposures.push_back({2, 2, 20u});
    raster.pre_behavior = AnimationAPP::PrePostBehavior::PingPong;
    raster.post_behavior = AnimationAPP::PrePostBehavior::PingPong;

    AnimationAPP::RasterDrawingResolveResult result;
    ASSERT_TRUE(AnimationAPP::resolve_drawing_for_frame(
        raster,
        AnimationAPP::FrameTime{-1},
        &result));
    EXPECT_EQ(result.drawing_id, 10u);

    ASSERT_TRUE(AnimationAPP::resolve_drawing_for_frame(
        raster,
        AnimationAPP::FrameTime{4},
        &result));
    EXPECT_EQ(result.drawing_id, 20u);
}

TEST(PaintExposureResolverTest, LinkedSpansResolveSameDrawingId) {
    AnimationAPP::RasterLayer raster;
    raster.exposures.push_back({0, 2, 7u});
    raster.exposures.push_back({4, 2, 7u});

    AnimationAPP::DrawingId payload_id = AnimationAPP::kInvalidDrawingId;
    ASSERT_TRUE(AnimationAPP::resolve_raster_drawing_for_frame(
        raster,
        AnimationAPP::FrameTime{0},
        &payload_id));
    EXPECT_EQ(payload_id, 7u);

    ASSERT_TRUE(AnimationAPP::resolve_raster_drawing_for_frame(
        raster,
        AnimationAPP::FrameTime{5},
        &payload_id));
    EXPECT_EQ(payload_id, 7u);
}

TEST(PaintExposureResolverTest, InvalidOverlappingSpansRejected) {
    AnimationAPP::ProjectDocument document =
        AnimationAPP::make_default_project_document();
    AnimationAPP::Composition* composition =
        AnimationAPP::find_default_composition(document);
    ASSERT_NE(composition, nullptr);
    AnimationAPP::Layer* layer = AnimationAPP::create_raster_layer(
        document,
        composition->id,
        AnimationAPP::ExposureCreationMode::HoldUntilNext);
    ASSERT_NE(layer, nullptr);

    AnimationAPP::RasterLayer& raster =
        composition->raster_layers[layer->raster_layer_index];
    raster.exposures.clear();
    raster.exposures.push_back({0, 4, 1u});
    raster.exposures.push_back({3, 2, 2u});

    EXPECT_FALSE(AnimationAPP::validate_raster_layer_schema(document));
}
