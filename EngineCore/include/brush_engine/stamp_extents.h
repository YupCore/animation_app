#pragma once

#include <cstdint>
#include <cstddef>
#include <vector>
#include <glm.hpp>
#include "rendering/raster/raster_tile.h"

namespace AnimationAPP {

struct BrushSettings;

glm::vec2 unpack_snorm_pair(std::uint32_t packed);
glm::vec2 unpack_unorm_pair(std::uint32_t packed);
float packed_float_word(const std::uint32_t* words, std::size_t index);
float blur_radius_px(const std::uint32_t* instance, float size);
float smudge_sample_extent_px(
    const BrushSettings& settings,
    const std::uint32_t* instance,
    float size);
float stamp_write_radius_px(
    const BrushSettings& settings,
    const std::uint32_t* instance,
    float size);
float stamp_source_padding_px(
    const BrushSettings& settings,
    const std::uint32_t* instance,
    float size);
RasterIntRect stamp_source_sampling_rect(
    const BrushSettings& settings,
    const std::uint32_t* instance,
    glm::vec2 position,
    float size,
    int width,
    int height);
RasterIntRect rect_from_packed_instances(
    const std::vector<std::uint32_t>& words,
    std::size_t words_per_instance,
    bool soft_segments,
    const BrushSettings& settings,
    int width,
    int height);
RasterIntRect source_sampling_rect_from_packed_instances(
    const std::vector<std::uint32_t>& words,
    std::size_t words_per_instance,
    bool soft_segments,
    const BrushSettings& settings,
    int width,
    int height);

} // namespace AnimationAPP
