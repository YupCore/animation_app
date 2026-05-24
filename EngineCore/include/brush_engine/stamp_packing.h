#pragma once

#include <cstdint>
#include <cstddef>
#include <vector>
#include <glm.hpp>

namespace AnimationAPP {

namespace packed_stamp {

// Color/smudge stamp packed word indices.
inline constexpr std::size_t kPositionWord = 0;
inline constexpr std::size_t kSizeWord = 1;
inline constexpr std::size_t kRotationPackedWord = 2;
inline constexpr std::size_t kOpacityFlowWord = 3;
inline constexpr std::size_t kAspectMaskScaleWord = 4;
inline constexpr std::size_t kFlagsWord = 5;
inline constexpr std::size_t kPaintColorWord = 6;
inline constexpr std::size_t kMixDarkenWord = 7;
inline constexpr std::size_t kBlurStrengthRadiusWord = 6;
inline constexpr std::size_t kSmudgePickupLengthWord = 7;
inline constexpr std::size_t kSmudgeRadiusBlendWord = 8;
inline constexpr std::size_t kStrokeDirectionWord = 9;
inline constexpr std::size_t kPreviousDabOffsetWord = 10;
inline constexpr std::size_t kColorStampWordCount = 7;
inline constexpr std::size_t kBlurStampWordCount = 7;
inline constexpr std::size_t kColorMixStampWordCount = 8;
inline constexpr std::size_t kSmudgeStampWordCount = 11;

// Coverage-only stamp packed word indices.
inline constexpr std::size_t kCoveragePositionWord = kPositionWord;
inline constexpr std::size_t kCoverageSizeWord = kSizeWord;
inline constexpr std::size_t kCoverageRotationPackedWord = kRotationPackedWord;
inline constexpr std::size_t kCoverageOpacityFlowWord = kOpacityFlowWord;
inline constexpr std::size_t kCoverageAspectMaskScaleWord = kAspectMaskScaleWord;
inline constexpr std::size_t kCoverageFlagsWord = kFlagsWord;
inline constexpr std::size_t kCoverageStampWordCount = 6;

// Swept soft-mask segment packed word indices.
inline constexpr std::size_t kSegmentStartPositionWord = 0;
inline constexpr std::size_t kSegmentEndPositionWord = 1;
inline constexpr std::size_t kSegmentStartSizeWord = 2;
inline constexpr std::size_t kSegmentEndSizeWord = 3;
inline constexpr std::size_t kSegmentStartOpacityFlowWord = 4;
inline constexpr std::size_t kSegmentEndOpacityFlowWord = 5;
inline constexpr std::size_t kSoftSegmentWordCount = 6;

} // namespace packed_stamp

void append_packed_color_stamp(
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
    std::uint16_t seed14 = 0u);

void append_packed_color_mix_stamp(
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
    std::uint16_t seed14 = 0u);

void append_packed_blur_stamp(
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
    float strength,
    float radius,
    std::uint16_t seed14 = 0u);

void append_packed_smudge_stamp(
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
    float smudgePickup,
    float smudgeLength,
    float smudgeRadius,
    float smudgeColorBlend,
    const glm::vec2& strokeDirection,
    const glm::vec2& previousDabOffset = glm::vec2(0.0f),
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
