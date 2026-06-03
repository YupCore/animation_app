#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include <glm.hpp>

namespace AnimationAPP::color_space {

inline float srgb_to_linear_channel(float value) {
    const float c = std::clamp(value, 0.0f, 1.0f);
    return c <= 0.04045f
        ? c / 12.92f
        : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

inline float linear_to_srgb_channel(float value) {
    const float c = std::clamp(value, 0.0f, 1.0f);
    return c <= 0.0031308f
        ? c * 12.92f
        : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f;
}

inline float bt709_to_linear_channel(float value) {
    const float c = std::clamp(value, 0.0f, 1.0f);
    return c < 0.081f
        ? c / 4.5f
        : std::pow((c + 0.099f) / 1.099f, 1.0f / 0.45f);
}

inline std::uint8_t unorm8_from_float(float value) {
    return static_cast<std::uint8_t>(
        std::clamp(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f), 0l, 255l));
}

inline float srgb_byte_to_linear_float(std::uint8_t value) {
    return srgb_to_linear_channel(static_cast<float>(value) / 255.0f);
}

inline std::uint8_t linear_float_to_srgb_byte(float value) {
    return unorm8_from_float(linear_to_srgb_channel(value));
}

inline glm::vec4 srgb_to_linear_rgba(const glm::vec4& color) {
    return glm::vec4(
        srgb_to_linear_channel(color.r),
        srgb_to_linear_channel(color.g),
        srgb_to_linear_channel(color.b),
        std::clamp(color.a, 0.0f, 1.0f));
}

} // namespace AnimationAPP::color_space
