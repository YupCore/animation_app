#pragma once

#include <cstdint>
#include <vector>

namespace AnimationAPP {

bool shuffle_rgba8_to_channel_major(
    const std::vector<std::uint8_t>& input_pixels,
    std::uint32_t width,
    std::uint32_t height,
    std::vector<std::uint8_t>* out_bytes);

bool unshuffle_rgba8_from_channel_major(
    const std::vector<std::uint8_t>& shuffled_bytes,
    std::uint32_t width,
    std::uint32_t height,
    std::vector<std::uint8_t>* out_pixels);

} // namespace AnimationAPP
