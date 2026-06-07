#include "brush_engine/stamp_extents.h"
#include "brush_engine/stamp_packing.h"
#include "brush_engine/brush.h"
#include "rendering/raster/raster_tile.h"
#include "common/utilities.h"
#include "common/constants.h"

#include <algorithm>
#include <cstring>
#include <cmath>

namespace AnimationAPP {

glm::vec2 unpack_snorm_pair(std::uint32_t packed)
{
    const auto unpack_one = [](std::uint32_t bits) {
        const auto signed_bits = static_cast<std::int16_t>(bits & 0xFFFFu);
        return std::clamp(
            static_cast<float>(signed_bits) / 32767.0f,
            -1.0f,
            1.0f);
    };
    return glm::vec2(
        unpack_one((packed >> 16u) & 0xFFFFu),
        unpack_one(packed & 0xFFFFu));
}

glm::vec2 unpack_unorm_pair(std::uint32_t packed)
{
    const float high = static_cast<float>((packed >> 16u) & 0xFFFFu) / 65535.0f;
    const float low = static_cast<float>(packed & 0xFFFFu) / 65535.0f;
    return glm::vec2(high, low);
}

float blur_radius_px(const std::uint32_t* instance, float size)
{
    const float safe_size = std::max(1.0f, std::abs(size));
    if (!instance) {
        return 1.0f;
    }
    const glm::vec2 strength_radius =
        unpack_unorm_pair(instance[packed_stamp::kBlurStrengthRadiusWord]);
    return std::max(1.0f, strength_radius.y * safe_size * 0.5f);
}

float smudge_sample_extent_px(
    const BrushSettings& settings,
    const std::uint32_t* instance,
    float size)
{
    const float safe_size = std::max(1.0f, std::abs(size));
    float length_factor = std::clamp(settings.smudge.length.baseValue, 0.0f, 1.0f);
    float radius_factor = std::clamp(settings.smudge.radius.baseValue, 0.0f, 1.0f);
    if (instance) {
        const glm::vec2 pickup_length =
            unpack_unorm_pair(instance[packed_stamp::kSmudgePickupLengthWord]);
        const glm::vec2 radius_blend =
            unpack_unorm_pair(instance[packed_stamp::kSmudgeRadiusBlendWord]);
        length_factor = pickup_length.y;
        radius_factor = radius_blend.x;
    }

    const float smear_back_px = length_factor * safe_size;
    const float smear_radius_px = radius_factor * safe_size * 0.5f;
    if (settings.smudge.mode == SmudgeMode::Blender) {
        const float trail_px = length_factor * safe_size * 0.65f;
        const float radius_px = radius_factor * safe_size * 0.65f;
        return 0.85f * trail_px + radius_px;
    }
    if (settings.smudge.mode == SmudgeMode::KritaDull) {
        const float base_shift_px = length_factor * safe_size * 0.25f;
        const float radius_px = radius_factor * safe_size * 0.5f;
        return base_shift_px + radius_px;
    }
    return smear_back_px + smear_radius_px;
}

float stamp_write_radius_px(
    const BrushSettings& settings,
    const std::uint32_t* instance,
    float size)
{
    const float safe_size = std::max(1.0f, std::abs(size));
    const float base_radius = safe_size * 0.5f;
    if (settings.type == BrushType::Blur) {
        return base_radius + 10.0f;
    }
    if (settings.type == BrushType::Smudge) {
        const float influence = smudge_sample_extent_px(settings, instance, size);
        return base_radius + std::min(3.5f, influence * 0.08f) + 2.0f;
    }
    if (settings.type == BrushType::Liquify) {
        return base_radius + 2.0f;
    }
    return base_radius + 10.0f;
}

float stamp_source_padding_px(
    const BrushSettings& settings,
    const std::uint32_t* instance,
    float size)
{
    const float safe_size = std::max(1.0f, std::abs(size));
    if (settings.type == BrushType::Blur) {
        return blur_radius_px(instance, size) + 2.0f;
    }
    if (settings.type == BrushType::Liquify) {
        const glm::vec2 pickup_length =
            instance != nullptr
                ? unpack_unorm_pair(instance[packed_stamp::kSmudgePickupLengthWord])
                : glm::vec2(
                      std::clamp(settings.liquify.strength.baseValue, 0.0f, 1.0f),
                      0.0f);
        const glm::vec2 radius_blend =
            instance != nullptr
                ? unpack_unorm_pair(instance[packed_stamp::kSmudgeRadiusBlendWord])
                : glm::vec2(
                      std::clamp(settings.liquify.radius.baseValue, 0.0f, 1.0f),
                      0.0f);
        const int mode =
            instance != nullptr
                ? static_cast<int>(std::round(std::clamp(pickup_length.y, 0.0f, 1.0f) * 4.0f))
                : std::clamp(
                      static_cast<int>(settings.liquify.mode),
                      static_cast<int>(LiquifyMode::Push),
                      static_cast<int>(LiquifyMode::Bloat));
        float max_displacement = pickup_length.x * radius_blend.x * safe_size;
        if (mode == static_cast<int>(LiquifyMode::TwirlClockwise) ||
            mode == static_cast<int>(LiquifyMode::TwirlCounterClockwise)) {
            const float angle = std::clamp(pickup_length.x, 0.0f, 1.0f) * 3.14159265f;
            max_displacement = safe_size * std::sin(angle * 0.5f);
        } else if (mode == static_cast<int>(LiquifyMode::Pucker) ||
                   mode == static_cast<int>(LiquifyMode::Bloat)) {
            max_displacement = 0.5f * safe_size * pickup_length.x * radius_blend.x;
        }
        return max_displacement + 2.0f;
    }
    if (settings.type == BrushType::Smudge) {
        return smudge_sample_extent_px(settings, instance, size) + 2.0f;
    }
    if (!settings.colorMix.isDefault()) {
        return std::max(2.0f, safe_size * 0.03f + 1.0f);
    }
    return 0.0f;
}

RasterIntRect stamp_source_sampling_rect(
    const BrushSettings& settings,
    const std::uint32_t* instance,
    glm::vec2 position,
    float size,
    int width,
    int height)
{
    const float stamp_radius = stamp_write_radius_px(settings, instance, size);
    RasterIntRect rect = rect_from_float_bounds(
        position - stamp_radius,
        position + stamp_radius,
        width,
        height);
    rect = inflate_rect(
        rect,
        static_cast<int>(std::ceil(stamp_source_padding_px(settings, instance, size))));
    if (settings.type == BrushType::Smudge &&
        settings.smudge.mode == SmudgeMode::KritaSmear &&
        instance != nullptr) {
        const glm::vec2 previous_offset =
            unpack_snorm_pair(instance[packed_stamp::kPreviousDabOffsetWord]) *
            std::max(1.0f, std::abs(size));
        const RasterIntRect previous_rect = rect_from_float_bounds(
            position + previous_offset - stamp_radius,
            position + previous_offset + stamp_radius,
            width,
            height);
        rect = raster_rect_union(rect, previous_rect);
    }
    return raster_rect_intersection(rect, raster_layer_bounds(width, height));
}

float packed_float_word(const std::uint32_t* words, std::size_t index) {
    float value = 0.0f;
    std::memcpy(&value, words + index, sizeof(float));
    return value;
}

RasterIntRect rect_from_packed_instances(
    const std::vector<std::uint32_t>& words,
    std::size_t words_per_instance,
    bool soft_segments,
    const BrushSettings& settings,
    int width,
    int height) {
    if (words.empty() || words_per_instance == 0u) {
        return RasterIntRect{};
    }
    glm::vec2 min_point(static_cast<float>(width), static_cast<float>(height));
    glm::vec2 max_point(0.0f);
    bool any = false;
    for (std::size_t i = 0; i + words_per_instance <= words.size(); i += words_per_instance) {
        const std::uint32_t* instance = words.data() + i;
        if (soft_segments) {
            const glm::vec2 start =
                Utilities::unpackFixed13_3s(instance[packed_stamp::kSegmentStartPositionWord]);
            const glm::vec2 end =
                Utilities::unpackFixed13_3s(instance[packed_stamp::kSegmentEndPositionWord]);
            const float start_size =
                packed_float_word(instance, packed_stamp::kSegmentStartSizeWord);
            const float end_size =
                packed_float_word(instance, packed_stamp::kSegmentEndSizeWord);
            const float radius = std::max(start_size, end_size) * 0.5f + 10.0f;
            min_point = glm::min(min_point, glm::min(start, end) - radius);
            max_point = glm::max(max_point, glm::max(start, end) + radius);
        } else {
            const glm::vec2 position =
                Utilities::unpackFixed13_3s(instance[packed_stamp::kPositionWord]);
            const float size = packed_float_word(instance, packed_stamp::kSizeWord);
            const float radius = stamp_write_radius_px(
                settings,
                instance,
                size);
            min_point = glm::min(min_point, position - radius);
            max_point = glm::max(max_point, position + radius);
        }
        any = true;
    }
    if (!any) {
        return RasterIntRect{};
    }
    return rect_from_float_bounds(min_point, max_point, width, height);
}

RasterIntRect source_sampling_rect_from_packed_instances(
    const std::vector<std::uint32_t>& words,
    std::size_t words_per_instance,
    bool soft_segments,
    const BrushSettings& settings,
    int width,
    int height) {
    if (words.empty() || words_per_instance == 0u) {
        return RasterIntRect{};
    }
    glm::vec2 min_point(static_cast<float>(width), static_cast<float>(height));
    glm::vec2 max_point(0.0f);
    bool any = false;
    for (std::size_t i = 0; i + words_per_instance <= words.size(); i += words_per_instance) {
        const std::uint32_t* instance = words.data() + i;
        if (soft_segments) {
            const glm::vec2 start =
                Utilities::unpackFixed13_3s(instance[packed_stamp::kSegmentStartPositionWord]);
            const glm::vec2 end =
                Utilities::unpackFixed13_3s(instance[packed_stamp::kSegmentEndPositionWord]);
            const float start_size =
                packed_float_word(instance, packed_stamp::kSegmentStartSizeWord);
            const float end_size =
                packed_float_word(instance, packed_stamp::kSegmentEndSizeWord);
            const float size = std::max(start_size, end_size);
            const float radius =
                size * 0.5f + 10.0f +
                stamp_source_padding_px(settings, nullptr, size);
            min_point = glm::min(min_point, glm::min(start, end) - radius);
            max_point = glm::max(max_point, glm::max(start, end) + radius);
        } else {
            const glm::vec2 position =
                Utilities::unpackFixed13_3s(instance[packed_stamp::kPositionWord]);
            const float size = packed_float_word(instance, packed_stamp::kSizeWord);
            const RasterIntRect stamp_rect = stamp_source_sampling_rect(
                settings,
                instance,
                position,
                size,
                width,
                height);
            if (raster_rect_empty(stamp_rect)) {
                continue;
            }
            min_point = glm::min(
                min_point,
                glm::vec2(
                    static_cast<float>(stamp_rect.x),
                    static_cast<float>(stamp_rect.y)));
            max_point = glm::max(
                max_point,
                glm::vec2(
                    static_cast<float>(stamp_rect.x + stamp_rect.width),
                    static_cast<float>(stamp_rect.y + stamp_rect.height)));
        }
        any = true;
    }
    if (!any) {
        return RasterIntRect{};
    }
    return rect_from_float_bounds(min_point, max_point, width, height);
}

} // namespace AnimationAPP
