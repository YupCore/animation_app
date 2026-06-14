#include "common/blend_mode.h"
#include "rendering/color_space.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <iterator>

namespace {

using AnimationAPP::BlendMode;

using Rgb = std::array<float, 3u>;
using Rgba = std::array<float, 4u>;

float lum(const Rgb& color) {
    return 0.3f * color[0] + 0.59f * color[1] + 0.11f * color[2];
}

float sat(const Rgb& color) {
    return std::max(color[0], std::max(color[1], color[2])) -
        std::min(color[0], std::min(color[1], color[2]));
}

Rgb set_lum(Rgb color, float luminosity) {
    const float delta = luminosity - lum(color);
    for (float& channel : color) {
        channel += delta;
    }

    const float resolved_luminosity = lum(color);
    const float min_component =
        std::min(color[0], std::min(color[1], color[2]));
    const float max_component =
        std::max(color[0], std::max(color[1], color[2]));
    if (min_component < 0.0f) {
        for (float& channel : color) {
            channel = resolved_luminosity +
                (channel - resolved_luminosity) *
                    resolved_luminosity /
                    (resolved_luminosity - min_component);
        }
    }
    if (max_component > 1.0f) {
        for (float& channel : color) {
            channel = resolved_luminosity +
                (channel - resolved_luminosity) *
                    (1.0f - resolved_luminosity) /
                    (max_component - resolved_luminosity);
        }
    }
    return color;
}

Rgb set_sat(const Rgb& color, float saturation) {
    const float min_value = std::min(color[0], std::min(color[1], color[2]));
    const float max_value = std::max(color[0], std::max(color[1], color[2]));
    if (max_value <= min_value) {
        return {0.0f, 0.0f, 0.0f};
    }

    const float mid_value = color[0] + color[1] + color[2] -
        max_value - min_value;
    const float new_mid =
        ((mid_value - min_value) / (max_value - min_value)) * saturation;

    Rgb result{};
    for (std::size_t i = 0u; i < result.size(); ++i) {
        if (color[i] == max_value) {
            result[i] = saturation;
        } else if (color[i] == min_value) {
            result[i] = 0.0f;
        } else {
            result[i] = new_mid;
        }
    }
    return result;
}

float burn_channel(float source, float destination) {
    if (source <= 1.0e-6f) {
        return 0.0f;
    }
    if (destination >= 1.0f - 1.0e-6f) {
        return 1.0f;
    }
    return std::clamp(
        1.0f - std::min(1.0f, (1.0f - destination) / source),
        0.0f,
        1.0f);
}

float dodge_channel(float source, float destination) {
    if (destination <= 1.0e-6f) {
        return 0.0f;
    }
    if (source >= 1.0f - 1.0e-6f) {
        return 1.0f;
    }
    return std::clamp(destination / (1.0f - source), 0.0f, 1.0f);
}

Rgb vivid_light(const Rgb& source, const Rgb& destination) {
    Rgb result{};
    for (std::size_t i = 0u; i < result.size(); ++i) {
        result[i] = source[i] < 0.5f
            ? burn_channel(2.0f * source[i], destination[i])
            : dodge_channel(2.0f * source[i] - 1.0f, destination[i]);
    }
    return result;
}

Rgb blend_srgb_core(BlendMode mode, const Rgb& source, const Rgb& destination) {
    switch (mode) {
        case BlendMode::Normal:
        case BlendMode::Dissolve:
            return source;
        case BlendMode::Darken:
            return {
                std::min(destination[0], source[0]),
                std::min(destination[1], source[1]),
                std::min(destination[2], source[2])};
        case BlendMode::Multiply:
            return {
                destination[0] * source[0],
                destination[1] * source[1],
                destination[2] * source[2]};
        case BlendMode::ColorBurn:
            return {
                burn_channel(source[0], destination[0]),
                burn_channel(source[1], destination[1]),
                burn_channel(source[2], destination[2])};
        case BlendMode::LinearBurn:
            return {
                std::max(destination[0] + source[0] - 1.0f, 0.0f),
                std::max(destination[1] + source[1] - 1.0f, 0.0f),
                std::max(destination[2] + source[2] - 1.0f, 0.0f)};
        case BlendMode::DarkerColor:
            return lum(source) < lum(destination) ? source : destination;
        case BlendMode::Lighten:
            return {
                std::max(destination[0], source[0]),
                std::max(destination[1], source[1]),
                std::max(destination[2], source[2])};
        case BlendMode::Screen:
            return {
                1.0f - (1.0f - destination[0]) * (1.0f - source[0]),
                1.0f - (1.0f - destination[1]) * (1.0f - source[1]),
                1.0f - (1.0f - destination[2]) * (1.0f - source[2])};
        case BlendMode::ColorDodge:
            return {
                dodge_channel(source[0], destination[0]),
                dodge_channel(source[1], destination[1]),
                dodge_channel(source[2], destination[2])};
        case BlendMode::LinearDodge:
            return {
                std::min(destination[0] + source[0], 1.0f),
                std::min(destination[1] + source[1], 1.0f),
                std::min(destination[2] + source[2], 1.0f)};
        case BlendMode::LighterColor:
            return lum(source) > lum(destination) ? source : destination;
        case BlendMode::Overlay:
            return {
                destination[0] < 0.5f
                    ? 2.0f * destination[0] * source[0]
                    : 1.0f - 2.0f * (1.0f - destination[0]) * (1.0f - source[0]),
                destination[1] < 0.5f
                    ? 2.0f * destination[1] * source[1]
                    : 1.0f - 2.0f * (1.0f - destination[1]) * (1.0f - source[1]),
                destination[2] < 0.5f
                    ? 2.0f * destination[2] * source[2]
                    : 1.0f - 2.0f * (1.0f - destination[2]) * (1.0f - source[2])};
        case BlendMode::SoftLight:
            return {
                source[0] < 0.5f
                    ? destination[0] - (1.0f - 2.0f * source[0]) * destination[0] * (1.0f - destination[0])
                    : destination[0] + (2.0f * source[0] - 1.0f) * (std::sqrt(destination[0]) - destination[0]),
                source[1] < 0.5f
                    ? destination[1] - (1.0f - 2.0f * source[1]) * destination[1] * (1.0f - destination[1])
                    : destination[1] + (2.0f * source[1] - 1.0f) * (std::sqrt(destination[1]) - destination[1]),
                source[2] < 0.5f
                    ? destination[2] - (1.0f - 2.0f * source[2]) * destination[2] * (1.0f - destination[2])
                    : destination[2] + (2.0f * source[2] - 1.0f) * (std::sqrt(destination[2]) - destination[2])};
        case BlendMode::HardLight:
            return {
                source[0] < 0.5f
                    ? 2.0f * source[0] * destination[0]
                    : 1.0f - 2.0f * (1.0f - source[0]) * (1.0f - destination[0]),
                source[1] < 0.5f
                    ? 2.0f * source[1] * destination[1]
                    : 1.0f - 2.0f * (1.0f - source[1]) * (1.0f - destination[1]),
                source[2] < 0.5f
                    ? 2.0f * source[2] * destination[2]
                    : 1.0f - 2.0f * (1.0f - source[2]) * (1.0f - destination[2])};
        case BlendMode::VividLight:
            return vivid_light(source, destination);
        case BlendMode::LinearLight:
            return {
                std::clamp(destination[0] + 2.0f * source[0] - 1.0f, 0.0f, 1.0f),
                std::clamp(destination[1] + 2.0f * source[1] - 1.0f, 0.0f, 1.0f),
                std::clamp(destination[2] + 2.0f * source[2] - 1.0f, 0.0f, 1.0f)};
        case BlendMode::PinLight:
            return {
                source[0] < 0.5f
                    ? std::min(destination[0], 2.0f * source[0])
                    : std::max(destination[0], 2.0f * source[0] - 1.0f),
                source[1] < 0.5f
                    ? std::min(destination[1], 2.0f * source[1])
                    : std::max(destination[1], 2.0f * source[1] - 1.0f),
                source[2] < 0.5f
                    ? std::min(destination[2], 2.0f * source[2])
                    : std::max(destination[2], 2.0f * source[2] - 1.0f)};
        case BlendMode::HardMix: {
            const Rgb vivid = vivid_light(source, destination);
            return {
                vivid[0] >= 0.5f ? 1.0f : 0.0f,
                vivid[1] >= 0.5f ? 1.0f : 0.0f,
                vivid[2] >= 0.5f ? 1.0f : 0.0f};
        }
        case BlendMode::Difference:
            return {
                std::abs(destination[0] - source[0]),
                std::abs(destination[1] - source[1]),
                std::abs(destination[2] - source[2])};
        case BlendMode::Exclusion:
            return {
                destination[0] + source[0] - 2.0f * destination[0] * source[0],
                destination[1] + source[1] - 2.0f * destination[1] * source[1],
                destination[2] + source[2] - 2.0f * destination[2] * source[2]};
        case BlendMode::Subtract:
            return {
                std::max(destination[0] - source[0], 0.0f),
                std::max(destination[1] - source[1], 0.0f),
                std::max(destination[2] - source[2], 0.0f)};
        case BlendMode::Divide:
            return {
                std::clamp(destination[0] / std::max(source[0], 0.001f), 0.0f, 1.0f),
                std::clamp(destination[1] / std::max(source[1], 0.001f), 0.0f, 1.0f),
                std::clamp(destination[2] / std::max(source[2], 0.001f), 0.0f, 1.0f)};
        case BlendMode::Hue:
            return set_lum(set_sat(source, sat(destination)), lum(destination));
        case BlendMode::Saturation:
            return set_lum(set_sat(destination, sat(source)), lum(destination));
        case BlendMode::Color:
            return set_lum(source, lum(destination));
        case BlendMode::Luminosity:
            return set_lum(destination, lum(source));
        case BlendMode::Count:
            break;
    }
    return source;
}

Rgba blend_composite_straight(
    const Rgb& source,
    float source_alpha,
    const Rgba& destination,
    const Rgb& blended) {
    const float src_alpha = std::clamp(source_alpha, 0.0f, 1.0f);
    const float dst_alpha = std::clamp(destination[3], 0.0f, 1.0f);
    const float out_alpha = src_alpha + dst_alpha * (1.0f - src_alpha);
    if (out_alpha <= 1.0e-6f) {
        return {0.0f, 0.0f, 0.0f, 0.0f};
    }
    return {
        (source[0] * src_alpha * (1.0f - dst_alpha) +
            destination[0] * dst_alpha * (1.0f - src_alpha) +
            blended[0] * src_alpha * dst_alpha) /
            out_alpha,
        (source[1] * src_alpha * (1.0f - dst_alpha) +
            destination[1] * dst_alpha * (1.0f - src_alpha) +
            blended[1] * src_alpha * dst_alpha) /
            out_alpha,
        (source[2] * src_alpha * (1.0f - dst_alpha) +
            destination[2] * dst_alpha * (1.0f - src_alpha) +
            blended[2] * src_alpha * dst_alpha) /
            out_alpha,
        out_alpha};
}

} // namespace

TEST(BlendModeReferenceTest, SrgbCoreValuesArePinnedForEveryMode) {
    constexpr Rgb kSource{0.70f, 0.25f, 0.45f};
    constexpr Rgb kDestination{0.20f, 0.60f, 0.35f};

    struct Case {
        BlendMode mode;
        Rgb expected;
    };
    constexpr Case kCases[] = {
        {BlendMode::Normal, {0.700000000f, 0.250000000f, 0.450000000f}},
        {BlendMode::Dissolve, {0.700000000f, 0.250000000f, 0.450000000f}},
        {BlendMode::Darken, {0.200000000f, 0.250000000f, 0.350000000f}},
        {BlendMode::Multiply, {0.140000000f, 0.150000000f, 0.157500000f}},
        {BlendMode::ColorBurn, {0.000000000f, 0.000000000f, 0.000000000f}},
        {BlendMode::LinearBurn, {0.000000000f, 0.000000000f, 0.000000000f}},
        {BlendMode::DarkerColor, {0.700000000f, 0.250000000f, 0.450000000f}},
        {BlendMode::Lighten, {0.700000000f, 0.600000000f, 0.450000000f}},
        {BlendMode::Screen, {0.760000000f, 0.700000000f, 0.642500000f}},
        {BlendMode::ColorDodge, {0.666666667f, 0.800000000f, 0.636363636f}},
        {BlendMode::LinearDodge, {0.900000000f, 0.850000000f, 0.800000000f}},
        {BlendMode::LighterColor, {0.200000000f, 0.600000000f, 0.350000000f}},
        {BlendMode::Overlay, {0.280000000f, 0.400000000f, 0.315000000f}},
        {BlendMode::SoftLight, {0.298885438f, 0.480000000f, 0.327250000f}},
        {BlendMode::HardLight, {0.520000000f, 0.300000000f, 0.315000000f}},
        {BlendMode::VividLight, {0.333333313f, 0.200000048f, 0.277777791f}},
        {BlendMode::LinearLight, {0.600000000f, 0.100000000f, 0.250000000f}},
        {BlendMode::PinLight, {0.400000000f, 0.500000000f, 0.350000000f}},
        {BlendMode::HardMix, {0.000000000f, 0.000000000f, 0.000000000f}},
        {BlendMode::Difference, {0.500000000f, 0.350000000f, 0.100000000f}},
        {BlendMode::Exclusion, {0.620000000f, 0.550000000f, 0.485000000f}},
        {BlendMode::Subtract, {0.000000000f, 0.350000000f, 0.000000000f}},
        {BlendMode::Divide, {0.285714286f, 1.000000000f, 0.777777778f}},
        {BlendMode::Hue, {0.712944444f, 0.312944444f, 0.490722222f}},
        {BlendMode::Saturation, {0.168437500f, 0.618437500f, 0.337187500f}},
        {BlendMode::Color, {0.745500000f, 0.295500000f, 0.495500000f}},
        {BlendMode::Luminosity, {0.154500000f, 0.554500000f, 0.304500000f}},
    };
    static_assert(
        std::size(kCases) == static_cast<std::size_t>(BlendMode::Count),
        "Every blend mode needs pinned reference values.");

    for (const Case& test_case : kCases) {
        const Rgb actual =
            blend_srgb_core(test_case.mode, kSource, kDestination);
        EXPECT_NEAR(actual[0], test_case.expected[0], 1.0e-6f)
            << AnimationAPP::blend_mode_name(test_case.mode);
        EXPECT_NEAR(actual[1], test_case.expected[1], 1.0e-6f)
            << AnimationAPP::blend_mode_name(test_case.mode);
        EXPECT_NEAR(actual[2], test_case.expected[2], 1.0e-6f)
            << AnimationAPP::blend_mode_name(test_case.mode);
    }
}

TEST(BlendModeReferenceTest, StraightAlphaBlendModesDoNotUseHiddenTransparentRgb) {
    const Rgb source{
        AnimationAPP::color_space::linear_to_srgb_channel(0.8f),
        AnimationAPP::color_space::linear_to_srgb_channel(0.2f),
        AnimationAPP::color_space::linear_to_srgb_channel(0.1f)};
    const Rgba transparent_destination{0.0f, 1.0f, 0.0f, 0.0f};
    const Rgb blended =
        blend_srgb_core(BlendMode::Multiply, source, {0.0f, 1.0f, 0.0f});

    const Rgba result =
        blend_composite_straight(source, 0.5f, transparent_destination, blended);

    EXPECT_NEAR(result[0], source[0], 1.0e-6f);
    EXPECT_NEAR(result[1], source[1], 1.0e-6f);
    EXPECT_NEAR(result[2], source[2], 1.0e-6f);
    EXPECT_NEAR(result[3], 0.5f, 1.0e-6f);
}
