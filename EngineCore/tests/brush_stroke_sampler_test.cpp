#include "brush_engine/stroke_pipeline.h"

#include "brush_engine/brush_preset_store.h"
#include "brush_engine/stamp_packing.h"
#include "common/constants.h"
#include "common/utilities.h"

#include <gtest/gtest.h>

#include <cstdlib>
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

glm::vec2 unpackUnormPair(std::uint32_t word) {
    return glm::vec2(
        static_cast<float>((word >> 16u) & 0xFFFFu) / 65535.0f,
        static_cast<float>(word & 0xFFFFu) / 65535.0f);
}

std::uint32_t nextStrokeRandom(std::uint32_t& rngState) {
    std::uint32_t x = rngState;
    if (x == 0u) {
        x = 0x6D2B79F5u;
    }
    x ^= x << 13u;
    x ^= x >> 17u;
    x ^= x << 5u;
    rngState = x == 0u ? 0x6D2B79F5u : x;
    return rngState;
}

float strokeRandomFloat(std::uint32_t& rngState) {
    return static_cast<float>(nextStrokeRandom(rngState) & 0x00FFFFFFu) /
           static_cast<float>(0x01000000u);
}

float strokeRandomFloatSigned(std::uint32_t& rngState) {
    return (strokeRandomFloat(rngState) - 0.5f) * 2.0f;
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

TEST(BrushStrokeSamplerTest, FirstLiquifyPushStampEmitsWithStrengthSuppressed) {
    AnimationAPP::BrushSettings settings = makeCoverageBrush();
    settings.type = AnimationAPP::BrushType::Liquify;
    settings.liquify.mode = AnimationAPP::LiquifyMode::Push;
    settings.liquify.strength = AnimationAPP::ParameterSettings(
        0.75f,
        AnimationAPP::InputSource::Constant);
    settings.liquify.radius = AnimationAPP::ParameterSettings(
        0.5f,
        AnimationAPP::InputSource::Constant);

    AnimationAPP::BrushStrokeState state;
    AnimationAPP::reset_stroke_state(state, 512, 512);
    state.scratchStoresColor = true;

    std::vector<std::uint32_t> packed;
    const AnimationAPP::StrokePoint firstPoint(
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
        firstPoint.position,
        firstPoint.pressure,
        0.0f,
        0.0f,
        0.0f,
        0.0f,
        &firstPoint);

    ASSERT_EQ(packed.size(), AnimationAPP::PACKED_SMUDGE_STAMP_SIZE);
    EXPECT_EQ(
        packed[AnimationAPP::packed_stamp::kSmudgePickupLengthWord],
        AnimationAPP::Utilities::packUnorms(0.0f, 0.0f));

    const AnimationAPP::StrokePoint secondPoint(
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
        secondPoint.position,
        secondPoint.pressure,
        0.0f,
        0.0f,
        8.0f,
        0.0f,
        &secondPoint);

    ASSERT_EQ(packed.size(), AnimationAPP::PACKED_SMUDGE_STAMP_SIZE * 2u);
    const std::size_t secondStamp = AnimationAPP::PACKED_SMUDGE_STAMP_SIZE;
    EXPECT_EQ(
        packed[secondStamp + AnimationAPP::packed_stamp::kSmudgePickupLengthWord],
        AnimationAPP::Utilities::packUnorms(0.75f, 0.0f));
}

TEST(BrushStrokeSamplerTest, SourceDrivenToolsUseRealtimeSpacingFloor) {
    AnimationAPP::BrushSettings standard = makeCoverageBrush();
    standard.size = AnimationAPP::ParameterSettings(
        100.0f,
        AnimationAPP::InputSource::Constant);
    standard.spacing = AnimationAPP::ParameterSettings(
        0.01f,
        AnimationAPP::InputSource::Constant);
    standard.dabsPerBasicRadius = 0.0f;
    standard.dabsPerActualRadius = 0.0f;

    const AnimationAPP::StrokePoint p0 = point(-32.0f, 0.0);
    const AnimationAPP::StrokePoint p1 = point(0.0f, 0.1);
    const AnimationAPP::StrokePoint p2 = point(96.0f, 0.2);
    const AnimationAPP::StrokePoint p3 = point(128.0f, 0.3);

    AnimationAPP::BrushStrokeState standardState;
    AnimationAPP::reset_stroke_state(standardState, 512, 512);
    std::vector<std::uint32_t> standardPacked;
    AnimationAPP::sample_stroke_segment_catmull_rom(
        standard,
        standardState,
        p0,
        p1,
        p2,
        p3,
        standardPacked);
    const std::size_t standardCount =
        standardPacked.size() / AnimationAPP::PACKED_COVERAGE_STAMP_SIZE;

    AnimationAPP::BrushSettings blur = standard;
    blur.type = AnimationAPP::BrushType::Blur;
    AnimationAPP::BrushStrokeState blurState;
    AnimationAPP::reset_stroke_state(blurState, 512, 512);
    blurState.scratchStoresColor = true;
    std::vector<std::uint32_t> blurPacked;
    AnimationAPP::sample_stroke_segment_catmull_rom(
        blur,
        blurState,
        p0,
        p1,
        p2,
        p3,
        blurPacked);
    const std::size_t blurCount =
        blurPacked.size() / AnimationAPP::PACKED_BLUR_STAMP_SIZE;

    AnimationAPP::BrushSettings smudge = standard;
    smudge.type = AnimationAPP::BrushType::Smudge;
    smudge.smudge.pickup = AnimationAPP::ParameterSettings(
        0.8f,
        AnimationAPP::InputSource::Constant);
    smudge.smudge.length = AnimationAPP::ParameterSettings(
        0.5f,
        AnimationAPP::InputSource::Constant);
    smudge.smudge.radius = AnimationAPP::ParameterSettings(
        0.5f,
        AnimationAPP::InputSource::Constant);
    smudge.smudge.colorBlend = AnimationAPP::ParameterSettings(
        0.0f,
        AnimationAPP::InputSource::Constant);
    AnimationAPP::BrushStrokeState smudgeState;
    AnimationAPP::reset_stroke_state(smudgeState, 512, 512);
    smudgeState.scratchStoresColor = true;
    std::vector<std::uint32_t> smudgePacked;
    AnimationAPP::sample_stroke_segment_catmull_rom(
        smudge,
        smudgeState,
        p0,
        p1,
        p2,
        p3,
        smudgePacked);
    const std::size_t smudgeCount =
        smudgePacked.size() / AnimationAPP::PACKED_SMUDGE_STAMP_SIZE;

    AnimationAPP::BrushSettings liquify = standard;
    liquify.type = AnimationAPP::BrushType::Liquify;
    liquify.liquify.mode = AnimationAPP::LiquifyMode::Push;
    liquify.liquify.strength = AnimationAPP::ParameterSettings(
        1.0f,
        AnimationAPP::InputSource::Constant);
    liquify.liquify.radius = AnimationAPP::ParameterSettings(
        1.0f,
        AnimationAPP::InputSource::Constant);
    AnimationAPP::BrushStrokeState liquifyState;
    AnimationAPP::reset_stroke_state(liquifyState, 512, 512);
    liquifyState.scratchStoresColor = true;
    std::vector<std::uint32_t> liquifyPacked;
    AnimationAPP::sample_stroke_segment_catmull_rom(
        liquify,
        liquifyState,
        p0,
        p1,
        p2,
        p3,
        liquifyPacked);
    const std::size_t liquifyCount =
        liquifyPacked.size() / AnimationAPP::PACKED_SMUDGE_STAMP_SIZE;

    EXPECT_GE(standardCount, 80u);
    EXPECT_LE(blurCount, 20u);
    EXPECT_LT(smudgeCount, standardCount / 2u);
    EXPECT_LT(liquifyCount, standardCount / 2u);
    EXPECT_LT(blurCount, standardCount / 3u);
}

TEST(BrushStrokeSamplerTest, LiquifyDefaultSpacingFloorKeepsFastStrokeStampCountBounded) {
    AnimationAPP::BrushSettings standard = makeCoverageBrush();
    standard.size = AnimationAPP::ParameterSettings(
        42.0f,
        AnimationAPP::InputSource::Pressure);
    standard.spacing = AnimationAPP::ParameterSettings(
        0.025f,
        AnimationAPP::InputSource::Constant);
    standard.dabsPerBasicRadius = 0.0f;
    standard.dabsPerActualRadius = 0.0f;

    AnimationAPP::BrushSettings liquify =
        AnimationAPP::make_liquify_tool_brush_settings();
    liquify.dabsPerBasicRadius = 0.0f;
    liquify.dabsPerActualRadius = 0.0f;

    const AnimationAPP::StrokePoint p0 = point(-64.0f, 0.000);
    const AnimationAPP::StrokePoint p1 = point(0.0f, 0.005);
    const AnimationAPP::StrokePoint p2 = point(1920.0f, 0.010);
    const AnimationAPP::StrokePoint p3 = point(1984.0f, 0.015);

    AnimationAPP::BrushStrokeState standardState;
    AnimationAPP::reset_stroke_state(standardState, 2048, 1152);
    std::vector<std::uint32_t> standardPacked;
    AnimationAPP::sample_stroke_segment_catmull_rom(
        standard,
        standardState,
        p0,
        p1,
        p2,
        p3,
        standardPacked);
    const std::size_t standardCount =
        standardPacked.size() / AnimationAPP::PACKED_COVERAGE_STAMP_SIZE;

    AnimationAPP::BrushStrokeState liquifyState;
    AnimationAPP::reset_stroke_state(liquifyState, 2048, 1152);
    liquifyState.scratchStoresColor = true;
    std::vector<std::uint32_t> liquifyPacked;
    AnimationAPP::sample_stroke_segment_catmull_rom(
        liquify,
        liquifyState,
        p0,
        p1,
        p2,
        p3,
        liquifyPacked);
    const std::size_t liquifyCount =
        liquifyPacked.size() / AnimationAPP::PACKED_SMUDGE_STAMP_SIZE;

    EXPECT_GT(standardCount, liquifyCount * 2u);
    EXPECT_GT(liquifyCount, 350u);
    EXPECT_LT(liquifyCount, 700u);
}

TEST(BrushStrokeSamplerTest, DynamicMaterialParametersPackPerStamp) {
    AnimationAPP::BrushSettings settings = makeCoverageBrush();
    settings.hardness = AnimationAPP::ParameterSettings(1.0f, AnimationAPP::InputSource::Pressure);
    settings.softness = AnimationAPP::ParameterSettings(1.0f, AnimationAPP::InputSource::Pressure);
    settings.sharpness = AnimationAPP::ParameterSettings(32.0f, AnimationAPP::InputSource::Pressure);

    AnimationAPP::BrushStrokeState state;
    AnimationAPP::reset_stroke_state(state, 256, 256);

    std::vector<std::uint32_t> packed;
    AnimationAPP::StrokePoint lowPoint(glm::vec2(16.0f), 0.25f, glm::vec2(0.0f), 0.0f, 0.0f, 0u, 0.0);
    AnimationAPP::emit_brush_stamp(
        settings,
        state,
        packed,
        lowPoint.position,
        lowPoint.pressure,
        0.0f,
        0.0f,
        0.0f,
        0.0f,
        &lowPoint);
    AnimationAPP::StrokePoint highPoint(glm::vec2(48.0f), 1.0f, glm::vec2(0.0f), 0.0f, 0.0f, 0u, 0.1);
    AnimationAPP::emit_brush_stamp(
        settings,
        state,
        packed,
        highPoint.position,
        highPoint.pressure,
        0.0f,
        0.0f,
        8.0f,
        0.0f,
        &highPoint);

    ASSERT_EQ(packed.size(), AnimationAPP::PACKED_COVERAGE_STAMP_SIZE * 2u);
    const auto lowHardSoft = unpackUnormPair(
        packed[AnimationAPP::packed_stamp::kMaterialHardnessSoftnessWord]);
    const auto highHardSoft = unpackUnormPair(
        packed[AnimationAPP::PACKED_COVERAGE_STAMP_SIZE +
               AnimationAPP::packed_stamp::kMaterialHardnessSoftnessWord]);
    const auto lowSharpRatio = unpackUnormPair(
        packed[AnimationAPP::packed_stamp::kMaterialSharpnessMaskRatioWord]);
    const auto highSharpRatio = unpackUnormPair(
        packed[AnimationAPP::PACKED_COVERAGE_STAMP_SIZE +
               AnimationAPP::packed_stamp::kMaterialSharpnessMaskRatioWord]);

    EXPECT_NEAR(lowHardSoft.x, 0.25f, 0.001f);
    EXPECT_NEAR(lowHardSoft.y, 0.25f, 0.001f);
    EXPECT_NEAR(highHardSoft.x, 1.0f, 0.001f);
    EXPECT_NEAR(highHardSoft.y, 1.0f, 0.001f);
    EXPECT_NEAR(lowSharpRatio.x * 32.0f, 8.0f, 0.01f);
    EXPECT_NEAR(highSharpRatio.x * 32.0f, 32.0f, 0.01f);
}

TEST(BrushStrokeSamplerTest, MaskDynamicsPackPerStamp) {
    AnimationAPP::BrushSettings settings = makeCoverageBrush();
    settings.maskingBrush.enabled = true;
    settings.maskingBrush.useMasterSize = false;
    settings.maskingBrush.maskSize = AnimationAPP::ParameterSettings(2.0f, AnimationAPP::InputSource::Constant);
    settings.maskingBrush.maskOpacity = AnimationAPP::ParameterSettings(0.5f, AnimationAPP::InputSource::Constant);
    settings.maskingBrush.maskFlow = AnimationAPP::ParameterSettings(0.25f, AnimationAPP::InputSource::Constant);
    settings.maskingBrush.maskScatter = AnimationAPP::ParameterSettings(0.75f, AnimationAPP::InputSource::Constant);
    settings.maskingBrush.maskRatio = AnimationAPP::ParameterSettings(2.0f, AnimationAPP::InputSource::Constant);
    settings.maskingBrush.pressureRatio = true;
    settings.maskingBrush.pressureMirror = true;
    settings.maskingBrush.maskMirror.horizontalEnabled = true;
    settings.maskingBrush.maskMirror.verticalEnabled = true;
    settings.maskingBrush.maskMirror.sensor = AnimationAPP::ParameterSettings(2.0f, AnimationAPP::InputSource::Constant);

    std::uint32_t rngSeed = 7u;
    std::uint32_t expectedRngState = rngSeed;
    const glm::vec2 expectedScatter(
        strokeRandomFloatSigned(expectedRngState) * 0.75f,
        strokeRandomFloatSigned(expectedRngState) * 0.75f);
    const float expectedMaskFlipH = strokeRandomFloat(expectedRngState) < 0.5f ? 1.0f : 0.0f;
    const float expectedMaskFlipV = strokeRandomFloat(expectedRngState) < 0.5f ? 1.0f : 0.0f;

    AnimationAPP::BrushStrokeState state;
    AnimationAPP::reset_stroke_state(state, 256, 256);
    state.rngState = rngSeed;

    std::vector<std::uint32_t> packed;
    AnimationAPP::StrokePoint samplePoint(glm::vec2(32.0f), 0.5f, glm::vec2(0.0f), 0.0f, 0.0f, 0u, 0.0);
    AnimationAPP::emit_brush_stamp(
        settings,
        state,
        packed,
        samplePoint.position,
        samplePoint.pressure,
        0.0f,
        0.0f,
        0.0f,
        0.0f,
        &samplePoint);

    ASSERT_EQ(packed.size(), AnimationAPP::PACKED_COVERAGE_STAMP_SIZE);
    EXPECT_EQ(
        packed[AnimationAPP::packed_stamp::kMaskOpacityFlowWord],
        AnimationAPP::Utilities::packUnorms(0.5f, 0.25f));
    const auto sharpnessMaskRatio =
        unpackUnormPair(packed[AnimationAPP::packed_stamp::kMaterialSharpnessMaskRatioWord]);
    EXPECT_NEAR(sharpnessMaskRatio.y * 16.0f, 1.0f, 0.001f);
    EXPECT_EQ(
        packed[AnimationAPP::packed_stamp::kMaskScatterWord],
        AnimationAPP::Utilities::packSnorm2x16(expectedScatter.x / 4.0f, expectedScatter.y / 4.0f));
    EXPECT_EQ(
        packed[AnimationAPP::packed_stamp::kMaskMirrorFlagsWord],
        AnimationAPP::Utilities::packUnorms(expectedMaskFlipH, expectedMaskFlipV));
}

TEST(BrushStrokeSamplerTest, TextureLayerSelectionSupportsVelocityAndAngularModes) {
    int counter = 0;
    EXPECT_FLOAT_EQ(
        AnimationAPP::select_brush_texture_layer_index(
            AnimationAPP::LayerSelectionMode::Velocity,
            5,
            0.0f,
            0.75f,
            0.0f,
            &counter),
        3.0f);
    EXPECT_FLOAT_EQ(
        AnimationAPP::select_brush_texture_layer_index(
            AnimationAPP::LayerSelectionMode::Angular,
            5,
            0.0f,
            0.0f,
            0.0f,
            &counter),
        2.0f);
    EXPECT_FLOAT_EQ(
        AnimationAPP::select_brush_texture_layer_index(
            AnimationAPP::LayerSelectionMode::Incremental,
            3,
            0.0f,
            0.0f,
            0.0f,
            &counter),
        0.0f);
    EXPECT_FLOAT_EQ(
        AnimationAPP::select_brush_texture_layer_index(
            AnimationAPP::LayerSelectionMode::Incremental,
            3,
            0.0f,
            0.0f,
            0.0f,
            &counter),
        1.0f);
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
