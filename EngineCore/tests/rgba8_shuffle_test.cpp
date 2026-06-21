#include "common/rgba8_shuffle.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

namespace {

std::vector<std::uint8_t> make_pixels(std::uint32_t width, std::uint32_t height) {
    std::vector<std::uint8_t> pixels;
    pixels.reserve(static_cast<std::size_t>(width) * height * 4u);
    for (std::uint32_t y = 0u; y < height; ++y) {
        for (std::uint32_t x = 0u; x < width; ++x) {
            const std::uint8_t base =
                static_cast<std::uint8_t>((x * 13u + y * 29u) & 0xFFu);
            pixels.push_back(base);
            pixels.push_back(static_cast<std::uint8_t>(base + 1u));
            pixels.push_back(static_cast<std::uint8_t>(base + 2u));
            pixels.push_back(static_cast<std::uint8_t>(base + 3u));
        }
    }
    return pixels;
}

} // namespace

TEST(Rgba8ShuffleTest, ProducesChannelMajorBytes) {
    const std::vector<std::uint8_t> pixels = {
        1u, 2u, 3u, 4u,
        5u, 6u, 7u, 8u,
        9u, 10u, 11u, 12u,
    };
    const std::vector<std::uint8_t> expected = {
        1u, 5u, 9u,
        2u, 6u, 10u,
        3u, 7u, 11u,
        4u, 8u, 12u,
    };

    std::vector<std::uint8_t> shuffled;
    ASSERT_TRUE(AnimationAPP::shuffle_rgba8_to_channel_major(
        pixels,
        3u,
        1u,
        &shuffled));
    EXPECT_EQ(shuffled, expected);
}

TEST(Rgba8ShuffleTest, RoundTripsAcrossVectorTailSizes) {
    const std::vector<std::pair<std::uint32_t, std::uint32_t>> sizes = {
        {1u, 1u},
        {3u, 1u},
        {15u, 1u},
        {16u, 1u},
        {17u, 1u},
        {31u, 1u},
        {32u, 1u},
        {33u, 1u},
        {65u, 7u},
    };

    for (const auto& size : sizes) {
        const std::vector<std::uint8_t> pixels =
            make_pixels(size.first, size.second);
        std::vector<std::uint8_t> shuffled;
        std::vector<std::uint8_t> restored;
        ASSERT_TRUE(AnimationAPP::shuffle_rgba8_to_channel_major(
            pixels,
            size.first,
            size.second,
            &shuffled));
        ASSERT_TRUE(AnimationAPP::unshuffle_rgba8_from_channel_major(
            shuffled,
            size.first,
            size.second,
            &restored));
        EXPECT_EQ(restored, pixels)
            << "size=" << size.first << "x" << size.second;
    }
}

TEST(Rgba8ShuffleTest, RejectsInvalidSizes) {
    const std::vector<std::uint8_t> pixels = make_pixels(2u, 2u);
    std::vector<std::uint8_t> shuffled;

    EXPECT_FALSE(AnimationAPP::shuffle_rgba8_to_channel_major(
        pixels,
        0u,
        2u,
        &shuffled));
    EXPECT_FALSE(AnimationAPP::shuffle_rgba8_to_channel_major(
        pixels,
        3u,
        2u,
        &shuffled));
    EXPECT_FALSE(AnimationAPP::shuffle_rgba8_to_channel_major(
        pixels,
        2u,
        2u,
        nullptr));
}

TEST(Rgba8ShuffleTest, RejectsInPlaceUse) {
    std::vector<std::uint8_t> pixels = make_pixels(4u, 1u);
    EXPECT_FALSE(AnimationAPP::shuffle_rgba8_to_channel_major(
        pixels,
        4u,
        1u,
        &pixels));
    EXPECT_FALSE(AnimationAPP::unshuffle_rgba8_from_channel_major(
        pixels,
        4u,
        1u,
        &pixels));
}
