#include "rendering/color_space.h"
#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>

namespace {

constexpr float kEps = 1e-5f;

bool near(float a, float b, float eps = kEps) {
    return std::fabs(a - b) <= eps;
}

}  // namespace

TEST(ColorSpaceTest, SrgbToLinearKneeIsAt004045) {
    // The IEC 61966-2-1 inverse splits at 0.04045. Just below the knee the
    // linear segment (V/12.92) must hold; just above the knee the power
    // segment must hold. Verify the split lands in the right place and the
    // function is continuous across the transition.
    const float below = AnimationAPP::color_space::srgb_to_linear_channel(0.04f);
    const float at = AnimationAPP::color_space::srgb_to_linear_channel(0.04045f);
    const float above = AnimationAPP::color_space::srgb_to_linear_channel(0.05f);
    EXPECT_NEAR(below, 0.04f / 12.92f, 1e-6f);
    EXPECT_NEAR(above, std::pow((0.05f + 0.055f) / 1.055f, 2.4f), 1e-6f);
    EXPECT_LT(std::fabs(above - at), 0.01f);
    EXPECT_LT(std::fabs(at - below), 0.01f);
}

TEST(ColorSpaceTest, SrgbToLinearMidGray) {
    // 0.5 sRGB -> ~0.214 linear (the canonical sRGB mid-gray value).
    EXPECT_NEAR(
        AnimationAPP::color_space::srgb_to_linear_channel(0.5f),
        0.21404f,
        1e-4f);
}

TEST(ColorSpaceTest, LinearToSrgbRoundTripIdentity) {
    // Round-trip a representative sweep. The functions clamp to [0, 1] so
    // we sample inside that range; 0.5 sRGB -> 0.214 linear -> 0.5 sRGB
    // must hold to a tight tolerance.
    for (const float v : {0.0f, 0.1f, 0.18f, 0.25f, 0.5f, 0.75f, 1.0f}) {
        const float linear = AnimationAPP::color_space::srgb_to_linear_channel(v);
        const float back = AnimationAPP::color_space::linear_to_srgb_channel(linear);
        EXPECT_NEAR(back, v, 1e-4f) << "v=" << v;
    }
}

TEST(ColorSpaceTest, Bt709ToLinearKneeIsAt0081) {
    // The BT.709 OETF inverse splits at 0.081 (4.5 * 0.018). Just below the
    // knee the linear segment (V/4.5) must hold; just above the knee the
    // power segment (1/0.45 exponent) must hold.
    const float below = AnimationAPP::color_space::bt709_to_linear_channel(0.05f);
    const float at = AnimationAPP::color_space::bt709_to_linear_channel(0.081f);
    const float above = AnimationAPP::color_space::bt709_to_linear_channel(0.10f);
    EXPECT_NEAR(below, 0.05f / 4.5f, 1e-6f);
    EXPECT_NEAR(above, std::pow((0.10f + 0.099f) / 1.099f, 1.0f / 0.45f), 1e-5f);
    EXPECT_LT(std::fabs(above - at), 0.02f);
    EXPECT_LT(std::fabs(at - below), 0.02f);
}

TEST(ColorSpaceTest, Bt709ToLinearMidGray) {
    // The BT.709 OETF maps 0.18 to a linear value. We invert that here:
    // ((0.18 + 0.099) / 1.099) ^ (1 / 0.45) ~= 0.0475. The 0.018 IRE
    // reference is the forward value (linear 0.018 -> 0.18 BT.709), not the
    // inverse; we keep the inverse as the canonical test target.
    EXPECT_NEAR(
        AnimationAPP::color_space::bt709_to_linear_channel(0.18f),
        0.0475f,
        1e-4f);
}

TEST(ColorSpaceTest, Bt709AndSrgbDivergeInToe) {
    // The two OETFs agree above the knee but diverge in the toe. Pick a
    // low value and verify the BT.709 inverse produces a noticeably
    // brighter linear value than the sRGB inverse (because the BT.709
    // knee is higher and the toe segment is shallower).
    const float v = 0.02f;
    const float bt = AnimationAPP::color_space::bt709_to_linear_channel(v);
    const float srgb = AnimationAPP::color_space::srgb_to_linear_channel(v);
    EXPECT_GT(bt, srgb);
}

TEST(ColorSpaceTest, Bt709ToLinearClampsToUnitRange) {
    EXPECT_FLOAT_EQ(
        AnimationAPP::color_space::bt709_to_linear_channel(1.0f),
        1.0f);
    EXPECT_FLOAT_EQ(
        AnimationAPP::color_space::bt709_to_linear_channel(2.0f),
        1.0f);
    EXPECT_FLOAT_EQ(
        AnimationAPP::color_space::bt709_to_linear_channel(-0.5f),
        0.0f);
}

TEST(ColorSpaceTest, SrgbByteToLinearFloatMidGray) {
    // 8-bit sRGB 128 -> 128/255 ~= 0.50196 sRGB -> ~0.2159 linear. The
    // tolerance accommodates the 1/255 step at the 8-bit boundary; the
    // reference is the inverse of the exact 8-bit value, not of 0.5.
    const float v =
        AnimationAPP::color_space::srgb_to_linear_channel(128.0f / 255.0f);
    EXPECT_NEAR(v, 0.21586f, 5e-4f);
}

TEST(ColorSpaceTest, LinearFloatToSrgbByteRoundTripIdentity) {
    // Round-trip a sweep of 8-bit sRGB values: byte -> linear -> byte must
    // hold to within 1 LSB (off-by-one is expected from the float lround).
    for (int b = 0; b <= 255; ++b) {
        const float linear = AnimationAPP::color_space::srgb_to_linear_channel(
            static_cast<float>(b) / 255.0f);
        const int back = static_cast<int>(std::lround(
            AnimationAPP::color_space::linear_to_srgb_channel(linear) * 255.0f));
        EXPECT_NEAR(back, b, 1) << "b=" << b;
    }
}

TEST(ColorSpaceTest, SrgbToLinearRgbaClampsAlpha) {
    // Alpha is not color-managed. Out-of-range alpha should clamp to [0, 1]
    // and the color channels should run through the sRGB inverse.
    const glm::vec4 out = AnimationAPP::color_space::srgb_to_linear_rgba(
        glm::vec4(0.5f, 0.5f, 0.5f, 1.5f));
    EXPECT_NEAR(out.r, 0.21404f, 1e-4f);
    EXPECT_NEAR(out.g, 0.21404f, 1e-4f);
    EXPECT_NEAR(out.b, 0.21404f, 1e-4f);
    EXPECT_FLOAT_EQ(out.a, 1.0f);
}
