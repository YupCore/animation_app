#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <glm.hpp>
#include <gtc/packing.hpp>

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

inline glm::vec4 srgb_to_linear_rgba(const glm::vec4& color) {
    return glm::vec4(
        srgb_to_linear_channel(color.r),
        srgb_to_linear_channel(color.g),
        srgb_to_linear_channel(color.b),
        std::clamp(color.a, 0.0f, 1.0f));
}

inline glm::vec4 straight_to_premul_rgba(const glm::vec4& color) {
    const float alpha = std::clamp(color.a, 0.0f, 1.0f);
    return glm::vec4(color.r * alpha, color.g * alpha, color.b * alpha, alpha);
}

inline glm::vec4 premul_to_straight_rgba(const glm::vec4& color) {
    const float alpha = std::clamp(color.a, 0.0f, 1.0f);
    if (alpha <= 1.0e-6f) {
        return glm::vec4(0.0f);
    }
    return glm::vec4(
        std::clamp(color.r / alpha, 0.0f, 1.0f),
        std::clamp(color.g / alpha, 0.0f, 1.0f),
        std::clamp(color.b / alpha, 0.0f, 1.0f),
        alpha);
}

inline glm::vec4 unpack_linear_half_rgba(const std::uint16_t* rgba_words) {
    return glm::vec4(
        glm::unpackHalf1x16(rgba_words[0]),
        glm::unpackHalf1x16(rgba_words[1]),
        glm::unpackHalf1x16(rgba_words[2]),
        glm::unpackHalf1x16(rgba_words[3]));
}

inline void pack_linear_half_rgba(
    const glm::vec4& color,
    std::uint16_t* rgba_words) {
    rgba_words[0] = glm::packHalf1x16(color.r);
    rgba_words[1] = glm::packHalf1x16(color.g);
    rgba_words[2] = glm::packHalf1x16(color.b);
    rgba_words[3] = glm::packHalf1x16(color.a);
}

} // namespace AnimationAPP::color_space
