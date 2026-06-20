#include "common/lz4_compression.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace {

TEST(Lz4CompressionTest, RoundTripsPayload) {
    std::vector<std::uint8_t> input(4096u, 0u);
    for (std::size_t i = 0; i < input.size(); ++i) {
        input[i] = static_cast<std::uint8_t>((i * 37u) & 0xFFu);
    }

    std::vector<std::uint8_t> compressed;
    ASSERT_TRUE(AnimationAPP::compression::lz4_compress_block(
        input.data(),
        input.size(),
        &compressed));
    ASSERT_FALSE(compressed.empty());

    std::vector<std::uint8_t> decoded;
    ASSERT_TRUE(AnimationAPP::compression::lz4_decompress_block(
        compressed.data(),
        compressed.size(),
        input.size(),
        &decoded));
    EXPECT_EQ(decoded, input);
}

TEST(Lz4CompressionTest, SupportsEmptyPayload) {
    std::vector<std::uint8_t> compressed;
    ASSERT_TRUE(AnimationAPP::compression::lz4_compress_block(
        nullptr,
        0u,
        &compressed));
    EXPECT_TRUE(compressed.empty());

    std::vector<std::uint8_t> decoded;
    ASSERT_TRUE(AnimationAPP::compression::lz4_decompress_block(
        nullptr,
        0u,
        0u,
        &decoded));
    EXPECT_TRUE(decoded.empty());
}

TEST(Lz4CompressionTest, RejectsCorruptedPayload) {
    const std::vector<std::uint8_t> input(1024u, 123u);
    std::vector<std::uint8_t> compressed;
    ASSERT_TRUE(AnimationAPP::compression::lz4_compress_block(
        input.data(),
        input.size(),
        &compressed));
    ASSERT_FALSE(compressed.empty());

    compressed[compressed.size() / 2u] ^= 0x5Au;

    std::vector<std::uint8_t> decoded;
    EXPECT_FALSE(AnimationAPP::compression::lz4_decompress_block(
        compressed.data(),
        compressed.size(),
        input.size(),
        &decoded));
}

TEST(Lz4CompressionTest, RejectsWrongOutputSize) {
    const std::vector<std::uint8_t> input(512u, 42u);
    std::vector<std::uint8_t> compressed;
    ASSERT_TRUE(AnimationAPP::compression::lz4_compress_block(
        input.data(),
        input.size(),
        &compressed));

    std::vector<std::uint8_t> decoded;
    EXPECT_FALSE(AnimationAPP::compression::lz4_decompress_block(
        compressed.data(),
        compressed.size(),
        input.size() - 1u,
        &decoded));
}

} // namespace
