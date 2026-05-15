#include "brush_engine/stamp_packing.h"

#include "core/constants.h"
#include "utils/utilities.h"

#include <algorithm>

namespace AnimationAPP {

static_assert(PACKED_STAMP_SIZE == packed_stamp::kColorStampWordCount);
static_assert(PACKED_COVERAGE_STAMP_SIZE == packed_stamp::kCoverageStampWordCount);
static_assert(PACKED_SOFT_SEGMENT_SIZE == packed_stamp::kSoftSegmentWordCount);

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
    const glm::vec2& previousDabOffset,
    float smudgeTransparency,
    float smudgeBucket,
    std::uint16_t seed14)
{
    const float safeSize = std::max(1.0f, std::abs(size));
    const glm::vec2 normalizedPreviousOffset = previousDabOffset / safeSize;
    buffer.push_back(Utilities::floatToUint(position.x));
    buffer.push_back(Utilities::floatToUint(position.y));
    buffer.push_back(Utilities::floatToUint(size));
    buffer.push_back(Utilities::packRotations(rotation, maskRotation));
    buffer.push_back(Utilities::packUnorms(opacity, flow));
    buffer.push_back(Utilities::packFixed4_12s(aspect, maskScale));
    buffer.push_back(Utilities::packFlags(layerIndex, maskLayerIndex, flipH, flipV, seed14));
    buffer.push_back(Utilities::packRgba8(paintColor.r, paintColor.g, paintColor.b, paintColor.a));
    buffer.push_back(Utilities::packUnorms(mixAmount, darkenAmount));
    buffer.push_back(Utilities::packUnorms(smudgePickup, smudgeLength));
    buffer.push_back(Utilities::packUnorms(smudgeRadius, smudgeColorBlend));
    buffer.push_back(Utilities::packSnorm2x16(strokeDirection.x, strokeDirection.y));
    buffer.push_back(Utilities::packSnorm2x16(normalizedPreviousOffset.x, normalizedPreviousOffset.y));
    buffer.push_back(Utilities::packUnorms((smudgeTransparency + 1.0f) * 0.5f, smudgeBucket / 255.0f));
}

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
    std::uint16_t seed14)
{
    buffer.push_back(Utilities::floatToUint(position.x));
    buffer.push_back(Utilities::floatToUint(position.y));
    buffer.push_back(Utilities::floatToUint(size));
    buffer.push_back(Utilities::packRotations(rotation, maskRotation));
    buffer.push_back(Utilities::packUnorms(opacity, flow));
    buffer.push_back(Utilities::packFixed4_12s(aspect, maskScale));
    buffer.push_back(Utilities::packFlags(layerIndex, maskLayerIndex, flipH, flipV, seed14));
}

void append_packed_soft_segment(
    std::vector<std::uint32_t>& buffer,
    glm::vec2 start,
    glm::vec2 end,
    float startSize,
    float endSize,
    float startOpacity,
    float startFlow,
    float endOpacity,
    float endFlow)
{
    buffer.push_back(Utilities::floatToUint(start.x));
    buffer.push_back(Utilities::floatToUint(start.y));
    buffer.push_back(Utilities::floatToUint(end.x));
    buffer.push_back(Utilities::floatToUint(end.y));
    buffer.push_back(Utilities::floatToUint(startSize));
    buffer.push_back(Utilities::floatToUint(endSize));
    buffer.push_back(Utilities::packUnorms(startOpacity, startFlow));
    buffer.push_back(Utilities::packUnorms(endOpacity, endFlow));
}

} // namespace AnimationAPP
