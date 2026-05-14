#pragma once

#include <cstdint>
#include <vector>
#include <glm.hpp>

namespace AnimationAPP {

void append_packed_stamp(
    std::vector<std::uint32_t>& buffer,
    glm::vec2 position,
    float size,
    float rotation,
    float maskRotation,
    float opacity,
    float flow,
    float aspect,
    float maskScale,
    float layerIndex,
    float maskLayerIndex,
    float flipH,
    float flipV,
    const glm::vec4& paintColor,
    float mixAmount,
    float darkenAmount,
    float smudgePickup,
    float smudgeLength,
    float smudgeRadius,
    float smudgeColorBlend,
    const glm::vec2& strokeDirection,
    const glm::vec2& previousDabOffset = glm::vec2(0.0f),
    float smudgeTransparency = 0.0f,
    float smudgeBucket = 0.0f,
    std::uint16_t seed14 = 0u);

void append_packed_coverage_stamp(
    std::vector<std::uint32_t>& buffer,
    glm::vec2 position,
    float size,
    float rotation,
    float maskRotation,
    float opacity,
    float flow,
    float aspect,
    float maskScale,
    float layerIndex,
    float maskLayerIndex,
    float flipH,
    float flipV,
    std::uint16_t seed14 = 0u);

void append_packed_soft_segment(
    std::vector<std::uint32_t>& buffer,
    glm::vec2 start,
    glm::vec2 end,
    float startSize,
    float endSize,
    float startOpacity,
    float startFlow,
    float endOpacity,
    float endFlow);

} // namespace AnimationAPP
