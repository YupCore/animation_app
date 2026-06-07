#include "brush_engine/stamp_packing.h"

#include "common/constants.h"
#include "common/utilities.h"
#include "brush_engine/brush.h"
#include "brush_engine/stroke_pipeline.h"

#include <algorithm>

namespace AnimationAPP {

static_assert(PACKED_COVERAGE_STAMP_SIZE == packed_stamp::kCoverageStampWordCount);
static_assert(PACKED_SOFT_SEGMENT_SIZE == packed_stamp::kSoftSegmentWordCount);
static_assert(PACKED_COLOR_STAMP_SIZE == packed_stamp::kColorStampWordCount);
static_assert(PACKED_BLUR_STAMP_SIZE == packed_stamp::kBlurStampWordCount);
static_assert(PACKED_COLOR_MIX_STAMP_SIZE == packed_stamp::kColorMixStampWordCount);
static_assert(PACKED_SMUDGE_STAMP_SIZE == packed_stamp::kSmudgeStampWordCount);

namespace {

void append_packed_shape(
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
    float hardness,
    float softness,
    float sharpness,
    float maskOpacity,
    float maskFlow,
    float maskRatio,
    const glm::vec2& maskScatter,
    float maskFlipH,
    float maskFlipV,
    std::uint16_t seed14)
{
    buffer.push_back(Utilities::packFixed13_3s(position.x, position.y));
    buffer.push_back(Utilities::floatToUint(size));
    buffer.push_back(Utilities::packRotations(rotation, maskRotation));
    buffer.push_back(Utilities::packUnorms(opacity, flow));
    buffer.push_back(Utilities::packFixed4_12s(aspect, maskScale));
    buffer.push_back(Utilities::packFlags(layerIndex, maskLayerIndex, flipH, flipV, seed14));
    buffer.push_back(Utilities::packUnorms(hardness, softness));
    buffer.push_back(Utilities::packUnorms(sharpness / 32.0f, maskRatio / 16.0f));
    buffer.push_back(Utilities::packUnorms(maskOpacity, maskFlow));
    buffer.push_back(Utilities::packSnorm2x16(maskScatter.x / 4.0f, maskScatter.y / 4.0f));
    buffer.push_back(Utilities::packUnorms(maskFlipH, maskFlipV));
}

} // namespace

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
    float hardness,
    float softness,
    float sharpness,
    float maskOpacity,
    float maskFlow,
    float maskRatio,
    const glm::vec2& maskScatter,
    float maskFlipH,
    float maskFlipV,
    std::uint16_t seed14)
{
    append_packed_shape(
        buffer,
        position,
        size,
        rotation,
        maskRotation,
        opacity,
        flow,
        aspect,
        maskScale,
        layerIndex,
        maskLayerIndex,
        flipH,
        flipV,
        hardness,
        softness,
        sharpness,
        maskOpacity,
        maskFlow,
        maskRatio,
        maskScatter,
        maskFlipH,
        maskFlipV,
        seed14);
    buffer.push_back(Utilities::packRgba8(paintColor.r, paintColor.g, paintColor.b, paintColor.a));
}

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
    float hardness,
    float softness,
    float sharpness,
    float maskOpacity,
    float maskFlow,
    float maskRatio,
    const glm::vec2& maskScatter,
    float maskFlipH,
    float maskFlipV,
    std::uint16_t seed14)
{
    append_packed_color_stamp(
        buffer,
        position,
        size,
        rotation,
        maskRotation,
        opacity,
        flow,
        aspect,
        maskScale,
        layerIndex,
        maskLayerIndex,
        flipH,
        flipV,
        paintColor,
        hardness,
        softness,
        sharpness,
        maskOpacity,
        maskFlow,
        maskRatio,
        maskScatter,
        maskFlipH,
        maskFlipV,
        seed14);
    buffer.push_back(Utilities::packUnorms(mixAmount, darkenAmount));
}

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
    float hardness,
    float softness,
    float sharpness,
    float maskOpacity,
    float maskFlow,
    float maskRatio,
    const glm::vec2& maskScatter,
    float maskFlipH,
    float maskFlipV,
    std::uint16_t seed14)
{
    append_packed_shape(
        buffer,
        position,
        size,
        rotation,
        maskRotation,
        opacity,
        flow,
        aspect,
        maskScale,
        layerIndex,
        maskLayerIndex,
        flipH,
        flipV,
        hardness,
        softness,
        sharpness,
        maskOpacity,
        maskFlow,
        maskRatio,
        maskScatter,
        maskFlipH,
        maskFlipV,
        seed14);
    buffer.push_back(Utilities::packUnorms(strength, radius));
}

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
    const glm::vec2& previousDabOffset,
    float hardness,
    float softness,
    float sharpness,
    float maskOpacity,
    float maskFlow,
    float maskRatio,
    const glm::vec2& maskScatter,
    float maskFlipH,
    float maskFlipV,
    std::uint16_t seed14)
{
    const float safeSize = std::max(1.0f, std::abs(size));
    const glm::vec2 normalizedPreviousOffset = previousDabOffset / safeSize;
    append_packed_color_stamp(
        buffer,
        position,
        size,
        rotation,
        maskRotation,
        opacity,
        flow,
        aspect,
        maskScale,
        layerIndex,
        maskLayerIndex,
        flipH,
        flipV,
        paintColor,
        hardness,
        softness,
        sharpness,
        maskOpacity,
        maskFlow,
        maskRatio,
        maskScatter,
        maskFlipH,
        maskFlipV,
        seed14);
    buffer.push_back(Utilities::packUnorms(smudgePickup, smudgeLength));
    buffer.push_back(Utilities::packUnorms(smudgeRadius, smudgeColorBlend));
    buffer.push_back(Utilities::packSnorm2x16(strokeDirection.x, strokeDirection.y));
    buffer.push_back(Utilities::packSnorm2x16(normalizedPreviousOffset.x, normalizedPreviousOffset.y));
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
    float hardness,
    float softness,
    float sharpness,
    float maskOpacity,
    float maskFlow,
    float maskRatio,
    const glm::vec2& maskScatter,
    float maskFlipH,
    float maskFlipV,
    std::uint16_t seed14)
{
    append_packed_shape(
        buffer,
        position,
        size,
        rotation,
        maskRotation,
        opacity,
        flow,
        aspect,
        maskScale,
        layerIndex,
        maskLayerIndex,
        flipH,
        flipV,
        hardness,
        softness,
        sharpness,
        maskOpacity,
        maskFlow,
        maskRatio,
        maskScatter,
        maskFlipH,
        maskFlipV,
        seed14);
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
    buffer.push_back(Utilities::packFixed13_3s(start.x, start.y));
    buffer.push_back(Utilities::packFixed13_3s(end.x, end.y));
    buffer.push_back(Utilities::floatToUint(startSize));
    buffer.push_back(Utilities::floatToUint(endSize));
    buffer.push_back(Utilities::packUnorms(startOpacity, startFlow));
    buffer.push_back(Utilities::packUnorms(endOpacity, endFlow));
}

BrushSettingsLayout make_brush_settings_layout(const BrushSettings& brush_settings)
{
    BrushSettingsLayout settings{};
    settings.bufferUniformColor = brush_settings.color;
    settings.bufferUniformStrokeOpacity = 1.0f;
    settings.bufferUniformSharpness = brush_settings.sharpness.baseValue;
    settings.bufferUniformHardness = brush_settings.hardness.baseValue;
    settings.bufferUniformMode = brush_settings.type == BrushType::Eraser
        ? -1
        : static_cast<int>(brush_settings.blendMode);
    settings.bufferUniformAccumulationMode =
        static_cast<int>(brush_settings.accumulationMode);
    settings.bufferUniformSoftness = brush_settings.softness.baseValue;
    settings.bufferUniformSharpnessThreshold = brush_settings.sharpnessThreshold;
    settings.bufferUniformAntiAliasing = brush_settings.precision.antiAliasing;
    settings.bufferUniformTipShape0 = glm::vec4(
        brush_settings.hfade,
        brush_settings.vfade,
        brush_settings.density,
        brush_settings.randomness);
    settings.bufferUniformTipShape1 = glm::vec4(
        brush_settings.superellipsePower,
        brush_settings.spikeCount,
        brush_settings.spikeDepth,
        static_cast<float>(brush_settings.dabShape));
    return settings;
}

void append_packed_brush_stamp_for_settings(
    std::vector<std::uint32_t>& buffer,
    const BrushSettings& settings,
    const BrushStamp& stamp,
    float size,
    float opacity)
{
    if (settings.type == BrushType::Blur) {
        append_packed_blur_stamp(
            buffer,
            stamp.position,
            size,
            stamp.rotation,
            stamp.maskRotation,
            opacity,
            stamp.flow,
            stamp.aspect,
            stamp.maskScale,
            stamp.layerIndex,
            stamp.maskLayerIndex,
            stamp.flipH,
            stamp.flipV,
            stamp.smudgePickup,
            stamp.smudgeRadius,
            stamp.hardness,
            stamp.softness,
            stamp.sharpness,
            stamp.maskOpacity,
            stamp.maskFlow,
            stamp.maskRatio,
            stamp.maskScatter,
            stamp.maskFlipH,
            stamp.maskFlipV,
            stamp.seed);
        return;
    }
    if (settings.type == BrushType::Liquify) {
        append_packed_smudge_stamp(
            buffer,
            stamp.position,
            size,
            stamp.rotation,
            stamp.maskRotation,
            opacity,
            stamp.flow,
            stamp.aspect,
            stamp.maskScale,
            stamp.layerIndex,
            stamp.maskLayerIndex,
            stamp.flipH,
            stamp.flipV,
            glm::vec4(0.0f),
            stamp.smudgePickup,
            0.0f,
            stamp.smudgeRadius,
            0.0f,
            stamp.strokeDirection,
            stamp.previousDabOffset,
            stamp.hardness,
            stamp.softness,
            stamp.sharpness,
            stamp.maskOpacity,
            stamp.maskFlow,
            stamp.maskRatio,
            stamp.maskScatter,
            stamp.maskFlipH,
            stamp.maskFlipV,
            stamp.seed);
        return;
    }
    if (settings.type == BrushType::Smudge) {
        append_packed_smudge_stamp(
            buffer,
            stamp.position,
            size,
            stamp.rotation,
            stamp.maskRotation,
            opacity,
            stamp.flow,
            stamp.aspect,
            stamp.maskScale,
            stamp.layerIndex,
            stamp.maskLayerIndex,
            stamp.flipH,
            stamp.flipV,
            stamp.paintColor,
            stamp.smudgePickup,
            stamp.smudgeLength,
            stamp.smudgeRadius,
            stamp.smudgeColorBlend,
            stamp.strokeDirection,
            stamp.previousDabOffset,
            stamp.hardness,
            stamp.softness,
            stamp.sharpness,
            stamp.maskOpacity,
            stamp.maskFlow,
            stamp.maskRatio,
            stamp.maskScatter,
            stamp.maskFlipH,
            stamp.maskFlipV,
            stamp.seed);
        return;
    }
    if (!settings.colorMix.isDefault()) {
        append_packed_color_mix_stamp(
            buffer,
            stamp.position,
            size,
            stamp.rotation,
            stamp.maskRotation,
            opacity,
            stamp.flow,
            stamp.aspect,
            stamp.maskScale,
            stamp.layerIndex,
            stamp.maskLayerIndex,
            stamp.flipH,
            stamp.flipV,
            stamp.paintColor,
            stamp.mixAmount,
            stamp.darkenAmount,
            stamp.hardness,
            stamp.softness,
            stamp.sharpness,
            stamp.maskOpacity,
            stamp.maskFlow,
            stamp.maskRatio,
            stamp.maskScatter,
            stamp.maskFlipH,
            stamp.maskFlipV,
            stamp.seed);
        return;
    }
    append_packed_color_stamp(
        buffer,
        stamp.position,
        size,
        stamp.rotation,
        stamp.maskRotation,
        opacity,
        stamp.flow,
        stamp.aspect,
        stamp.maskScale,
        stamp.layerIndex,
        stamp.maskLayerIndex,
        stamp.flipH,
        stamp.flipV,
        stamp.paintColor,
        stamp.hardness,
        stamp.softness,
        stamp.sharpness,
        stamp.maskOpacity,
        stamp.maskFlow,
        stamp.maskRatio,
        stamp.maskScatter,
        stamp.maskFlipH,
        stamp.maskFlipV,
        stamp.seed);
}

std::size_t packed_words_per_brush_stamp(
    const BrushSettings& settings,
    bool swept_soft_mask,
    bool scratch_stores_color)
{
    if (swept_soft_mask) {
        return PACKED_SOFT_SEGMENT_SIZE;
    }
    if (!scratch_stores_color) {
        return PACKED_COVERAGE_STAMP_SIZE;
    }
    if (settings.type == BrushType::Blur) {
        return PACKED_BLUR_STAMP_SIZE;
    }
    if (settings.type == BrushType::Smudge) {
        return PACKED_SMUDGE_STAMP_SIZE;
    }
    if (settings.type == BrushType::Liquify) {
        return PACKED_SMUDGE_STAMP_SIZE;
    }
    if (!settings.colorMix.isDefault()) {
        return PACKED_COLOR_MIX_STAMP_SIZE;
    }
    return PACKED_COLOR_STAMP_SIZE;
}

} // namespace AnimationAPP
