#include "rendering/presentation/readback_buffer.h"

#include <gtest/gtest.h>

TEST(ReadbackBufferTest, EnsureSizeAllocatesExpectedByteCount) {
    AnimationAPP::ReadbackBuffer buffer;
    EXPECT_TRUE(buffer.ensure_size(13, 7, 4));
    EXPECT_NE(buffer.data(), nullptr);
    EXPECT_EQ(buffer.size_bytes(), 13u * 7u * 4u);
}

TEST(ReadbackBufferTest, EnsureSizeRejectsInvalidDimensions) {
    AnimationAPP::ReadbackBuffer buffer;
    EXPECT_FALSE(buffer.ensure_size(0, 7, 4));
    EXPECT_FALSE(buffer.ensure_size(13, -1, 4));
    EXPECT_FALSE(buffer.ensure_size(13, 7, 0));
    EXPECT_EQ(buffer.data(), nullptr);
    EXPECT_EQ(buffer.size_bytes(), 0u);
}

TEST(ReadbackBufferTest, CopyToPackedDestinationFlipsGlRowsToDisplayRows) {
    AnimationAPP::ReadbackBuffer buffer;
    ASSERT_TRUE(buffer.ensure_size(2, 2, 4));
    for (std::size_t i = 0; i < buffer.size_bytes(); ++i) {
        buffer.data()[i] = static_cast<std::uint8_t>(i + 1);
    }

    std::uint8_t dst[16] = {};
    EXPECT_TRUE(buffer.copy_to(dst, 2, 2, 4, 8));
    EXPECT_EQ(dst[0], 9);
    EXPECT_EQ(dst[7], 16);
    EXPECT_EQ(dst[8], 1);
    EXPECT_EQ(dst[15], 8);
}

TEST(ReadbackBufferTest, CopyToStridedDestinationFlipsRowsAndPadsRows) {
    AnimationAPP::ReadbackBuffer buffer;
    ASSERT_TRUE(buffer.ensure_size(2, 2, 4));
    for (std::size_t i = 0; i < buffer.size_bytes(); ++i) {
        buffer.data()[i] = static_cast<std::uint8_t>(i + 10);
    }

    std::uint8_t dst[24] = {};
    EXPECT_TRUE(buffer.copy_to(dst, 2, 2, 4, 12));
    EXPECT_EQ(dst[0], 18);
    EXPECT_EQ(dst[7], 25);
    EXPECT_EQ(dst[8], 0);
    EXPECT_EQ(dst[11], 0);
    EXPECT_EQ(dst[12], 10);
    EXPECT_EQ(dst[19], 17);
}
