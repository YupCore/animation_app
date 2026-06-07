#include "brush_engine/stamp_packing.h"

#include "common/constants.h"
#include "common/utilities.h"

#include <gtest/gtest.h>

#include <cstring>
#include <vector>

namespace {

float unpackFloat(std::uint32_t word) {
    float value = 0.0f;
    std::memcpy(&value, &word, sizeof(float));
    return value;
}

glm::vec2 unpackUnormPair(std::uint32_t word) {
    return glm::vec2(
        static_cast<float>((word >> 16u) & 0xFFFFu) / 65535.0f,
        static_cast<float>(word & 0xFFFFu) / 65535.0f);
}

} // namespace

TEST(BrushStampPackingTest, PackedWordCountsStayStable) {
    std::vector<std::uint32_t> colorStamp;
    AnimationAPP::append_packed_color_stamp(
        colorStamp,
        glm::vec2(10.0f, 20.0f),
        32.0f,
        0.2f,
        0.1f,
        0.9f,
        0.7f,
        1.2f,
        1.0f,
        2.0f,
        1.0f,
        0.0f,
        1.0f,
        glm::vec4(0.1f, 0.2f, 0.3f, 1.0f),
        1.0f,
        0.0f,
        8.0f,
        1.0f,
        1.0f,
        1.0f,
        glm::vec2(0.0f),
        0.0f,
        0.0f,
        123u);

    std::vector<std::uint32_t> colorMixStamp;
    AnimationAPP::append_packed_color_mix_stamp(
        colorMixStamp,
        glm::vec2(10.0f, 20.0f),
        32.0f,
        0.2f,
        0.1f,
        0.9f,
        0.7f,
        1.2f,
        1.0f,
        2.0f,
        1.0f,
        0.0f,
        1.0f,
        glm::vec4(0.1f, 0.2f, 0.3f, 1.0f),
        0.4f,
        0.5f,
        1.0f,
        0.0f,
        8.0f,
        1.0f,
        1.0f,
        1.0f,
        glm::vec2(0.0f),
        0.0f,
        0.0f,
        123u);

    std::vector<std::uint32_t> blurStamp;
    AnimationAPP::append_packed_blur_stamp(
        blurStamp,
        glm::vec2(10.0f, 20.0f),
        32.0f,
        0.2f,
        0.1f,
        0.9f,
        0.7f,
        1.2f,
        1.0f,
        2.0f,
        1.0f,
        0.0f,
        1.0f,
        0.6f,
        0.2f,
        1.0f,
        0.0f,
        8.0f,
        1.0f,
        1.0f,
        1.0f,
        glm::vec2(0.0f),
        0.0f,
        0.0f,
        123u);

    std::vector<std::uint32_t> smudgeStamp;
    AnimationAPP::append_packed_smudge_stamp(
        smudgeStamp,
        glm::vec2(10.0f, 20.0f),
        32.0f,
        0.2f,
        0.1f,
        0.9f,
        0.7f,
        1.2f,
        1.0f,
        2.0f,
        1.0f,
        0.0f,
        1.0f,
        glm::vec4(0.1f, 0.2f, 0.3f, 1.0f),
        0.6f,
        0.3f,
        0.2f,
        0.8f,
        glm::vec2(1.0f, 0.0f),
        glm::vec2(-4.0f, 2.0f),
        1.0f,
        0.0f,
        8.0f,
        1.0f,
        1.0f,
        1.0f,
        glm::vec2(0.0f),
        0.0f,
        0.0f,
        123u);

    std::vector<std::uint32_t> coverageStamp;
    AnimationAPP::append_packed_coverage_stamp(
        coverageStamp,
        glm::vec2(10.0f, 20.0f),
        32.0f,
        0.2f,
        0.1f,
        0.9f,
        0.7f,
        1.2f,
        1.0f,
        2.0f,
        1.0f,
        0.0f,
        1.0f,
        1.0f,
        0.0f,
        8.0f,
        1.0f,
        1.0f,
        1.0f,
        glm::vec2(0.0f),
        0.0f,
        0.0f,
        123u);

    std::vector<std::uint32_t> softSegment;
    AnimationAPP::append_packed_soft_segment(
        softSegment,
        glm::vec2(1.0f, 2.0f),
        glm::vec2(3.0f, 4.0f),
        5.0f,
        6.0f,
        0.7f,
        0.8f,
        0.9f,
        1.0f);

    EXPECT_EQ(colorStamp.size(), AnimationAPP::PACKED_COLOR_STAMP_SIZE);
    EXPECT_EQ(colorMixStamp.size(), AnimationAPP::PACKED_COLOR_MIX_STAMP_SIZE);
    EXPECT_EQ(blurStamp.size(), AnimationAPP::PACKED_BLUR_STAMP_SIZE);
    EXPECT_EQ(smudgeStamp.size(), AnimationAPP::PACKED_SMUDGE_STAMP_SIZE);
    EXPECT_EQ(coverageStamp.size(), AnimationAPP::PACKED_COVERAGE_STAMP_SIZE);
    EXPECT_EQ(softSegment.size(), AnimationAPP::PACKED_SOFT_SEGMENT_SIZE);
}

TEST(BrushStampPackingTest, PackedColorStampFieldsMatchExpectedEncoding) {
    std::vector<std::uint32_t> stamp;
    AnimationAPP::append_packed_smudge_stamp(
        stamp,
        glm::vec2(10.0f, 20.0f),
        32.0f,
        0.2f,
        0.1f,
        0.9f,
        0.7f,
        1.2f,
        1.0f,
        2.0f,
        1.0f,
        0.0f,
        1.0f,
        glm::vec4(0.1f, 0.2f, 0.3f, 1.0f),
        0.6f,
        0.3f,
        0.2f,
        0.8f,
        glm::vec2(1.0f, 0.0f),
        glm::vec2(-4.0f, 2.0f),
        0.65f,
        0.25f,
        12.0f,
        0.75f,
        0.5f,
        1.5f,
        glm::vec2(0.25f, -0.5f),
        1.0f,
        0.0f,
        123u);

    ASSERT_EQ(stamp.size(), AnimationAPP::PACKED_SMUDGE_STAMP_SIZE);
    EXPECT_EQ(stamp[0], AnimationAPP::Utilities::packFixed13_3s(10.0f, 20.0f));
    EXPECT_FLOAT_EQ(unpackFloat(stamp[1]), 32.0f);
    EXPECT_EQ(stamp[2], AnimationAPP::Utilities::packRotations(0.2f, 0.1f));
    EXPECT_EQ(stamp[3], AnimationAPP::Utilities::packUnorms(0.9f, 0.7f));
    EXPECT_EQ(stamp[5], AnimationAPP::Utilities::packFlags(2.0f, 1.0f, 0.0f, 1.0f, 123u));
    EXPECT_EQ(stamp[6], AnimationAPP::Utilities::packUnorms(0.65f, 0.25f));
    const glm::vec2 sharpnessMaskRatio = unpackUnormPair(stamp[7]);
    EXPECT_NEAR(sharpnessMaskRatio.x * 32.0f, 12.0f, 0.001f);
    EXPECT_NEAR(sharpnessMaskRatio.y * 16.0f, 1.5f, 0.001f);
    EXPECT_EQ(stamp[8], AnimationAPP::Utilities::packUnorms(0.75f, 0.5f));
    EXPECT_EQ(stamp[9], AnimationAPP::Utilities::packSnorm2x16(0.25f / 4.0f, -0.5f / 4.0f));
    EXPECT_EQ(stamp[10], AnimationAPP::Utilities::packUnorms(1.0f, 0.0f));
    EXPECT_EQ(stamp[11], AnimationAPP::Utilities::packRgba8(0.1f, 0.2f, 0.3f, 1.0f));
    EXPECT_EQ(stamp[14], AnimationAPP::Utilities::packSnorm2x16(1.0f, 0.0f));
    EXPECT_EQ(stamp[15], AnimationAPP::Utilities::packSnorm2x16(-4.0f / 32.0f, 2.0f / 32.0f));
}

TEST(BrushStampPackingTest, RotationPackingWrapsFullTurns) {
    std::vector<std::uint32_t> first;
    std::vector<std::uint32_t> wrapped;

    AnimationAPP::append_packed_coverage_stamp(
        first,
        glm::vec2(0.0f, 0.0f),
        5.0f,
        0.25f,
        -0.5f,
        1.0f,
        1.0f,
        1.0f,
        1.0f,
        0.0f,
        0.0f,
        0.0f,
        0.0f,
        1.0f,
        0.0f,
        8.0f,
        1.0f,
        1.0f,
        1.0f,
        glm::vec2(0.0f),
        0.0f,
        0.0f,
        1u);

    AnimationAPP::append_packed_coverage_stamp(
        wrapped,
        glm::vec2(0.0f, 0.0f),
        5.0f,
        0.25f + static_cast<float>(AnimationAPP::TWO_PI),
        -0.5f - static_cast<float>(AnimationAPP::TWO_PI),
        1.0f,
        1.0f,
        1.0f,
        1.0f,
        0.0f,
        0.0f,
        0.0f,
        0.0f,
        1.0f,
        0.0f,
        8.0f,
        1.0f,
        1.0f,
        1.0f,
        glm::vec2(0.0f),
        0.0f,
        0.0f,
        1u);

    ASSERT_EQ(first.size(), AnimationAPP::PACKED_COVERAGE_STAMP_SIZE);
    ASSERT_EQ(wrapped.size(), AnimationAPP::PACKED_COVERAGE_STAMP_SIZE);
    EXPECT_EQ(first[3], wrapped[3]);
}

TEST(BrushStampPackingTest, PackedLayoutIndicesMatchStableAbiWords) {
    using namespace AnimationAPP;
    EXPECT_EQ(packed_stamp::kCoverageStampWordCount, PACKED_COVERAGE_STAMP_SIZE);
    EXPECT_EQ(packed_stamp::kSoftSegmentWordCount, PACKED_SOFT_SEGMENT_SIZE);
    EXPECT_EQ(packed_stamp::kColorStampWordCount, PACKED_COLOR_STAMP_SIZE);
    EXPECT_EQ(packed_stamp::kBlurStampWordCount, PACKED_BLUR_STAMP_SIZE);
    EXPECT_EQ(packed_stamp::kColorMixStampWordCount, PACKED_COLOR_MIX_STAMP_SIZE);
    EXPECT_EQ(packed_stamp::kSmudgeStampWordCount, PACKED_SMUDGE_STAMP_SIZE);

    EXPECT_EQ(packed_stamp::kSizeWord, packed_stamp::kPositionWord + 1u);
    EXPECT_EQ(packed_stamp::kFlagsWord, packed_stamp::kAspectMaskScaleWord + 1u);
    EXPECT_EQ(packed_stamp::kPreviousDabOffsetWord + 1u, packed_stamp::kSmudgeStampWordCount);
}
