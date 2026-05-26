#include "brush_engine/stroke_pipeline.h"

#include "brush_engine/stamp_packing.h"
#include "core/constants.h"
#include "utils/utilities.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

namespace {

AnimationAPP::BrushSettings makeCoverageBrush() {
    AnimationAPP::BrushSettings settings;
    settings.type = AnimationAPP::BrushType::Standard;
    settings.accumulationMode = AnimationAPP::AccumulationMode::Normal;
    settings.color = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
    settings.size.baseValue = 20.0f;
    settings.size.source = AnimationAPP::InputSource::Constant;
    settings.opacity.baseValue = 1.0f;
    settings.opacity.source = AnimationAPP::InputSource::Constant;
    settings.flow.baseValue = 1.0f;
    settings.flow.source = AnimationAPP::InputSource::Constant;
    settings.spacing.baseValue = 0.2f;
    settings.spacing.source = AnimationAPP::InputSource::Constant;
    settings.ratio.baseValue = 1.0f;
    settings.ratio.source = AnimationAPP::InputSource::Constant;
    settings.rotationAmount.baseValue = 1.0f;
    settings.rotationAmount.source = AnimationAPP::InputSource::Constant;
    settings.mirror.horizontalEnabled = false;
    settings.mirror.verticalEnabled = false;
    settings.scatter.amount.baseValue = 0.0f;
    settings.scatter.amount.source = AnimationAPP::InputSource::Constant;
    settings.precision.autoSmoothing = false;
    settings.dabsPerSecond = 0.0f;
    return settings;
}

AnimationAPP::StrokePoint point(float x, double t) {
    return AnimationAPP::StrokePoint(glm::vec2(x, 0.0f), 1.0f, glm::vec2(0.0f), 0.0f, 0.0f, 0u, t);
}

} // namespace

TEST(BrushStrokeSamplerTest, CatmullSamplingEmitsCoverageStampsAndCarriesRemainder) {
    AnimationAPP::BrushSettings settings = makeCoverageBrush();

    AnimationAPP::BrushStrokeState state;
    AnimationAPP::reset_stroke_state(state, 512, 512);

    std::vector<std::uint32_t> packed;

    const AnimationAPP::StrokePoint p0 = point(0.0f, 0.0);
    const AnimationAPP::StrokePoint p1 = point(10.0f, 0.1);
    const AnimationAPP::StrokePoint p2 = point(40.0f, 0.2);
    const AnimationAPP::StrokePoint p3 = point(70.0f, 0.3);

    AnimationAPP::sample_stroke_segment_catmull_rom(settings, state, p0, p1, p2, p3, packed);

    ASSERT_FALSE(packed.empty());
    EXPECT_EQ(packed.size() % AnimationAPP::PACKED_COVERAGE_STAMP_SIZE, 0u);
    EXPECT_GE(state.distanceRemainder, 0.0f);
    EXPECT_LT(state.distanceRemainder, 64.0f);

    const std::size_t firstCount = packed.size();

    const AnimationAPP::StrokePoint p4 = point(100.0f, 0.4);
    AnimationAPP::sample_stroke_segment_catmull_rom(settings, state, p1, p2, p3, p4, packed);

    EXPECT_GT(packed.size(), firstCount);
    EXPECT_GE(state.distanceRemainder, 0.0f);
    EXPECT_LT(state.distanceRemainder, 64.0f);
    EXPECT_GT(state.strokeTotalDistance, 0.0f);
}

TEST(BrushStrokeSamplerTest, TimedDabEmitsOnCadenceWithoutDuplicateTimestampDab) {
    AnimationAPP::BrushSettings settings = makeCoverageBrush();
    settings.dabsPerSecond = 4.0f;

    AnimationAPP::BrushStrokeState state;
    AnimationAPP::reset_stroke_state(state, 512, 512);
    state.lastStrokePoint = AnimationAPP::StrokePoint(
        glm::vec2(25.0f, 25.0f),
        1.0f,
        glm::vec2(0.0f),
        0.0f,
        0.0f,
        0u,
        0.0);
    state.hasMovementSinceTimedDab = false;

    std::vector<std::uint32_t> packed;

    AnimationAPP::emit_timed_dab_if_due(settings, state, 0.0, packed);
    EXPECT_TRUE(packed.empty());

    AnimationAPP::emit_timed_dab_if_due(settings, state, 0.25, packed);
    ASSERT_EQ(packed.size(), AnimationAPP::PACKED_COVERAGE_STAMP_SIZE);

    AnimationAPP::emit_timed_dab_if_due(settings, state, 0.25, packed);
    EXPECT_EQ(packed.size(), AnimationAPP::PACKED_COVERAGE_STAMP_SIZE);

    AnimationAPP::emit_timed_dab_if_due(settings, state, 0.5, packed);
    EXPECT_EQ(packed.size(), AnimationAPP::PACKED_COVERAGE_STAMP_SIZE * 2u);
}

TEST(BrushStrokeSamplerTest, FirstSmudgeStampEmitsWithPickupSuppressed) {
    AnimationAPP::BrushSettings settings = makeCoverageBrush();
    settings.type = AnimationAPP::BrushType::Smudge;
    settings.smudge.pickup = AnimationAPP::ParameterSettings(
        0.8f,
        AnimationAPP::InputSource::Constant);
    settings.smudge.length = AnimationAPP::ParameterSettings(
        0.5f,
        AnimationAPP::InputSource::Constant);
    settings.smudge.radius = AnimationAPP::ParameterSettings(
        0.5f,
        AnimationAPP::InputSource::Constant);
    settings.smudge.colorBlend = AnimationAPP::ParameterSettings(
        0.0f,
        AnimationAPP::InputSource::Constant);

    AnimationAPP::BrushStrokeState state;
    AnimationAPP::reset_stroke_state(state, 512, 512);
    state.scratchStoresColor = true;

    std::vector<std::uint32_t> packed;

    AnimationAPP::StrokePoint firstPoint(
        glm::vec2(32.0f, 32.0f),
        1.0f,
        glm::vec2(0.0f),
        0.0f,
        0.0f,
        0u,
        0.0);
    AnimationAPP::emit_brush_stamp(
        settings,
        state,
        packed,
        glm::vec2(32.0f, 32.0f),
        1.0f,
        0.0f,
        0.0f,
        0.0f,
        0.0f,
        &firstPoint);

    ASSERT_EQ(packed.size(), AnimationAPP::PACKED_SMUDGE_STAMP_SIZE);
    EXPECT_TRUE(state.hasPreviousSmudgeDab);
    EXPECT_EQ(
        packed[AnimationAPP::packed_stamp::kSmudgePickupLengthWord],
        AnimationAPP::Utilities::packUnorms(0.0f, 0.5f));
    EXPECT_EQ(
        packed[AnimationAPP::packed_stamp::kPreviousDabOffsetWord],
        AnimationAPP::Utilities::packSnorm2x16(0.0f, 0.0f));

    AnimationAPP::StrokePoint secondPoint(
        glm::vec2(40.0f, 32.0f),
        1.0f,
        glm::vec2(0.0f),
        0.0f,
        0.0f,
        0u,
        0.1);
    AnimationAPP::emit_brush_stamp(
        settings,
        state,
        packed,
        glm::vec2(40.0f, 32.0f),
        1.0f,
        0.0f,
        0.0f,
        8.0f,
        0.0f,
        &secondPoint);

    ASSERT_EQ(packed.size(), AnimationAPP::PACKED_SMUDGE_STAMP_SIZE * 2u);
    const std::size_t secondStamp = AnimationAPP::PACKED_SMUDGE_STAMP_SIZE;
    EXPECT_EQ(
        packed[secondStamp + AnimationAPP::packed_stamp::kSmudgePickupLengthWord],
        AnimationAPP::Utilities::packUnorms(0.8f, 0.5f));
    EXPECT_EQ(
        packed[secondStamp + AnimationAPP::packed_stamp::kPreviousDabOffsetWord],
        AnimationAPP::Utilities::packSnorm2x16(-8.0f / 20.0f, 0.0f));
}

TEST(BrushStrokeSamplerTest, FadeMultipliersMatchStartAndEndZones) {
    AnimationAPP::FadeSettings fade(0.2f, 0.3f, 2.0f, true);
    const float brushSize = 10.0f;

    EXPECT_NEAR(
        AnimationAPP::compute_start_fade_multiplier(0.0f, fade, brushSize),
        0.2f,
        1e-5f);
    EXPECT_NEAR(
        AnimationAPP::compute_start_fade_multiplier(1000.0f, fade, brushSize),
        1.0f,
        1e-5f);

    const float totalDistance = 100.0f;
    EXPECT_NEAR(
        AnimationAPP::compute_end_fade_multiplier(10.0f, totalDistance, fade, brushSize),
        1.0f,
        1e-5f);
    EXPECT_LT(
        AnimationAPP::compute_end_fade_multiplier(95.0f, totalDistance, fade, brushSize),
        1.0f);
}

TEST(BrushStrokeSamplerTest, DrawingAngleSmoothingIsProgressiveAcrossSamples) {
    AnimationAPP::BrushSettings settings = makeCoverageBrush();
    settings.rotationMode = AnimationAPP::RotationMode::DrawingAngle;
    settings.rotationSmoothingSeconds = 0.5f;

    AnimationAPP::BrushStrokeState state;
    AnimationAPP::reset_stroke_state(state, 256, 256);

    std::vector<std::uint32_t> packed;

    AnimationAPP::StrokePoint firstPoint(glm::vec2(0.0f), 1.0f, glm::vec2(0.0f), 0.0f, 0.0f, 0u, 0.1);
    AnimationAPP::emit_brush_stamp(
        settings,
        state,
        packed,
        glm::vec2(0.0f),
        1.0f,
        0.0f,
        0.0f,
        0.0f,
        0.0f,
        &firstPoint);
    const float initialSmoothed = state.smoothedStrokeAngle;

    AnimationAPP::StrokePoint secondPoint(glm::vec2(10.0f, 10.0f), 1.0f, glm::vec2(0.0f), 0.0f, 0.0f, 0u, 0.5);
    AnimationAPP::emit_brush_stamp(
        settings,
        state,
        packed,
        glm::vec2(10.0f, 10.0f),
        1.0f,
        0.0f,
        0.0f,
        10.0f,
        static_cast<float>(AnimationAPP::HALF_PI),
        &secondPoint);

    EXPECT_GT(state.smoothedStrokeAngle, initialSmoothed);
    EXPECT_LT(state.smoothedStrokeAngle, static_cast<float>(AnimationAPP::HALF_PI));
}

TEST(BrushStrokeSamplerTest, CurvatureSpacingFactorShrinksForElongatedCurvedBrushes) {
    const float noCurvature = AnimationAPP::compute_curvature_spacing_factor(0.0f, 20.0f, 0.4f);
    const float highCurvature = AnimationAPP::compute_curvature_spacing_factor(0.8f, 20.0f, 0.4f);

    EXPECT_FLOAT_EQ(noCurvature, 1.0f);
    EXPECT_LT(highCurvature, 1.0f);
    EXPECT_GE(highCurvature, 0.25f);
}
