#pragma once

#include <cstdint>
#include <cstddef>
#include <vector>
#include <glm.hpp>

namespace AnimationAPP {

namespace packed_stamp {

// Color/smudge stamp packed word indices.
inline constexpr std::size_t kPositionXWord = 0;
inline constexpr std::size_t kPositionYWord = 1;
inline constexpr std::size_t kSizeWord = 2;
inline constexpr std::size_t kRotationPackedWord = 3;
inline constexpr std::size_t kOpacityFlowWord = 4;
inline constexpr std::size_t kAspectMaskScaleWord = 5;
inline constexpr std::size_t kFlagsWord = 6;
inline constexpr std::size_t kPaintColorWord = 7;
inline constexpr std::size_t kMixDarkenWord = 8;
inline constexpr std::size_t kSmudgePickupLengthWord = 9;
inline constexpr std::size_t kSmudgeRadiusBlendWord = 10;
inline constexpr std::size_t kStrokeDirectionWord = 11;
inline constexpr std::size_t kPreviousDabOffsetWord = 12;
inline constexpr std::size_t kSmudgeAlphaBucketWord = 13;
inline constexpr std::size_t kColorStampWordCount = 14;

// Coverage-only stamp packed word indices.
inline constexpr std::size_t kCoveragePositionXWord = 0;
inline constexpr std::size_t kCoveragePositionYWord = 1;
inline constexpr std::size_t kCoverageSizeWord = 2;
inline constexpr std::size_t kCoverageRotationPackedWord = 3;
inline constexpr std::size_t kCoverageOpacityFlowWord = 4;
inline constexpr std::size_t kCoverageAspectMaskScaleWord = 5;
inline constexpr std::size_t kCoverageFlagsWord = 6;
inline constexpr std::size_t kCoverageStampWordCount = 7;

// Swept soft-mask segment packed word indices.
inline constexpr std::size_t kSegmentStartXWord = 0;
inline constexpr std::size_t kSegmentStartYWord = 1;
inline constexpr std::size_t kSegmentEndXWord = 2;
inline constexpr std::size_t kSegmentEndYWord = 3;
inline constexpr std::size_t kSegmentStartSizeWord = 4;
inline constexpr std::size_t kSegmentEndSizeWord = 5;
inline constexpr std::size_t kSegmentStartOpacityFlowWord = 6;
inline constexpr std::size_t kSegmentEndOpacityFlowWord = 7;
inline constexpr std::size_t kSoftSegmentWordCount = 8;

} // namespace packed_stamp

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
