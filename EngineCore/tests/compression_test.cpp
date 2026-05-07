#include "utils/compression.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <vector>

using AnimationAPP::Compression::compress;
using AnimationAPP::Compression::decompress;

TEST(CompressionTest, RoundTripsBinaryPayload) {
    const std::string text = "AnimationAPP brush preset payload";
    std::vector<uint8_t> payload(text.begin(), text.end());
    payload.push_back(0);
    payload.push_back(255);
    payload.push_back(127);

    const std::vector<uint8_t> compressed = compress(payload);
    ASSERT_FALSE(compressed.empty());

    const std::vector<uint8_t> decompressed = decompress(compressed, payload.size());
    EXPECT_EQ(decompressed, payload);
}

TEST(CompressionTest, RejectsEmptyInput) {
    const std::vector<uint8_t> empty;

    EXPECT_TRUE(compress(empty).empty());
    EXPECT_TRUE(decompress(empty, 16).empty());
    EXPECT_TRUE(decompress(static_cast<const uint8_t*>(nullptr), 12, 16).empty());
}

TEST(CompressionTest, RejectsInvalidOrTruncatedPayload) {
    const std::vector<uint8_t> invalid = {0x78, 0x9c, 0x03};
    EXPECT_TRUE(decompress(invalid, 32).empty());

    const std::vector<uint8_t> payload = {1, 2, 3, 4, 5, 6, 7, 8};
    std::vector<uint8_t> compressed = compress(payload);
    ASSERT_GT(compressed.size(), 1u);
    compressed.pop_back();

    EXPECT_TRUE(decompress(compressed, payload.size()).empty());
}
