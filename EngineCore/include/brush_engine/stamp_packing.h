#pragma once

#include <cstdint>
#include <cstddef>
#include <vector>
#include <glm.hpp>

namespace AnimationAPP {

struct BrushSettingsLayout;

struct BrushSettings;
struct BrushStamp;

namespace packed_stamp {

// Color/smudge stamp packed word indices.
inline constexpr std::size_t kPositionWord = 0;
inline constexpr std::size_t kSizeWord = 1;
inline constexpr std::size_t kRotationPackedWord = 2;
inline constexpr std::size_t kOpacityFlowWord = 3;
inline constexpr std::size_t kAspectMaskScaleWord = 4;
inline constexpr std::size_t kFlagsWord = 5;
inline constexpr std::size_t kMaterialHardnessSoftnessWord = 6;
inline constexpr std::size_t kMaterialSharpnessMaskRatioWord = 7;
inline constexpr std::size_t kMaskOpacityFlowWord = 8;
inline constexpr std::size_t kMaskScatterWord = 9;
inline constexpr std::size_t kMaskMirrorFlagsWord = 10;
inline constexpr std::size_t kPaintColorWord = 11;
inline constexpr std::size_t kBlurStrengthRadiusWord = 11;
inline constexpr std::size_t kMixDarkenWord = 12;
inline constexpr std::size_t kSmudgePickupLengthWord = 12;
inline constexpr std::size_t kSmudgeRadiusBlendWord = 13;
inline constexpr std::size_t kStrokeDirectionWord = 14;
inline constexpr std::size_t kPreviousDabOffsetWord = 15;
inline constexpr std::size_t kColorStampWordCount = 12;
inline constexpr std::size_t kBlurStampWordCount = 12;
inline constexpr std::size_t kColorMixStampWordCount = 13;
inline constexpr std::size_t kSmudgeStampWordCount = 16;

// Coverage-only stamp packed word indices.
inline constexpr std::size_t kCoveragePositionWord = kPositionWord;
inline constexpr std::size_t kCoverageSizeWord = kSizeWord;
inline constexpr std::size_t kCoverageRotationPackedWord = kRotationPackedWord;
inline constexpr std::size_t kCoverageOpacityFlowWord = kOpacityFlowWord;
inline constexpr std::size_t kCoverageAspectMaskScaleWord = kAspectMaskScaleWord;
inline constexpr std::size_t kCoverageFlagsWord = kFlagsWord;
inline constexpr std::size_t kCoverageMaterialHardnessSoftnessWord = kMaterialHardnessSoftnessWord;
inline constexpr std::size_t kCoverageMaterialSharpnessMaskRatioWord = kMaterialSharpnessMaskRatioWord;
inline constexpr std::size_t kCoverageMaskOpacityFlowWord = kMaskOpacityFlowWord;
inline constexpr std::size_t kCoverageMaskScatterWord = kMaskScatterWord;
inline constexpr std::size_t kCoverageMaskMirrorFlagsWord = kMaskMirrorFlagsWord;
inline constexpr std::size_t kCoverageStampWordCount = 11;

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
    float hardness = 1.0f,
    float softness = 0.0f,
    float sharpness = 8.0f,
    float maskOpacity = 1.0f,
    float maskFlow = 1.0f,
    float maskRatio = 1.0f,
    const glm::vec2& maskScatter = glm::vec2(0.0f),
    float maskFlipH = 0.0f,
    float maskFlipV = 0.0f,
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
    float hardness = 1.0f,
    float softness = 0.0f,
    float sharpness = 8.0f,
    float maskOpacity = 1.0f,
    float maskFlow = 1.0f,
    float maskRatio = 1.0f,
    const glm::vec2& maskScatter = glm::vec2(0.0f),
    float maskFlipH = 0.0f,
    float maskFlipV = 0.0f,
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
    float hardness = 1.0f,
    float softness = 0.0f,
    float sharpness = 8.0f,
    float maskOpacity = 1.0f,
    float maskFlow = 1.0f,
    float maskRatio = 1.0f,
    const glm::vec2& maskScatter = glm::vec2(0.0f),
    float maskFlipH = 0.0f,
    float maskFlipV = 0.0f,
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
    float hardness = 1.0f,
    float softness = 0.0f,
    float sharpness = 8.0f,
    float maskOpacity = 1.0f,
    float maskFlow = 1.0f,
    float maskRatio = 1.0f,
    const glm::vec2& maskScatter = glm::vec2(0.0f),
    float maskFlipH = 0.0f,
    float maskFlipV = 0.0f,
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
    float hardness = 1.0f,
    float softness = 0.0f,
    float sharpness = 8.0f,
    float maskOpacity = 1.0f,
    float maskFlow = 1.0f,
    float maskRatio = 1.0f,
    const glm::vec2& maskScatter = glm::vec2(0.0f),
    float maskFlipH = 0.0f,
    float maskFlipV = 0.0f,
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

BrushSettingsLayout make_brush_settings_layout(const BrushSettings& brush_settings);

void append_packed_brush_stamp_for_settings(
    std::vector<std::uint32_t>& buffer,
    const BrushSettings& settings,
    const BrushStamp& stamp,
    float size,
    float opacity);

std::size_t packed_words_per_brush_stamp(
    const BrushSettings& settings,
    bool swept_soft_mask,
    bool scratch_stores_color);

} // namespace AnimationAPP
