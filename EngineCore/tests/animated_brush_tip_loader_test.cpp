#ifdef _WIN32

#include "io/animated_brush_tip_loader.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace {

void append_be32(std::vector<std::uint8_t>* out, std::uint32_t value) {
    out->push_back(static_cast<std::uint8_t>((value >> 24) & 0xFFu));
    out->push_back(static_cast<std::uint8_t>((value >> 16) & 0xFFu));
    out->push_back(static_cast<std::uint8_t>((value >> 8) & 0xFFu));
    out->push_back(static_cast<std::uint8_t>(value & 0xFFu));
}

std::vector<std::uint8_t> make_gbr(
    std::uint32_t width,
    std::uint32_t height,
    std::uint32_t bytes_per_pixel,
    const std::vector<std::uint8_t>& pixels) {
    std::vector<std::uint8_t> bytes;
    append_be32(&bytes, 28u);
    append_be32(&bytes, 2u);
    append_be32(&bytes, width);
    append_be32(&bytes, height);
    append_be32(&bytes, bytes_per_pixel);
    append_be32(&bytes, 1u);
    append_be32(&bytes, 0u);
    bytes.insert(bytes.end(), pixels.begin(), pixels.end());
    return bytes;
}

std::vector<std::uint8_t> make_gih(
    const std::string& name,
    const std::string& params,
    const std::vector<std::vector<std::uint8_t>>& layers) {
    std::vector<std::uint8_t> bytes(name.begin(), name.end());
    bytes.push_back('\n');
    bytes.insert(bytes.end(), params.begin(), params.end());
    bytes.push_back('\n');
    for (const std::vector<std::uint8_t>& layer : layers) {
        bytes.insert(bytes.end(), layer.begin(), layer.end());
    }
    return bytes;
}

} // namespace

TEST(AnimatedBrushTipLoaderTest, LoadGbrFromMemoryDecodesGrayscalePixels) {
    const std::vector<std::uint8_t> pixels = {10u, 20u, 30u, 40u};
    const std::vector<std::uint8_t> gbr = make_gbr(2u, 2u, 1u, pixels);

    const AnimationAPP::GBRPixelData decoded =
        AnimationAPP::AnimatedBrushTipLoader::loadGBRFromMemory(gbr.data(), gbr.size());

    EXPECT_EQ(decoded.width, 2);
    EXPECT_EQ(decoded.height, 2);
    EXPECT_EQ(decoded.bytesPerPixel, 1);
    EXPECT_TRUE(decoded.isGrayscale());
    EXPECT_EQ(decoded.pixels, pixels);
}

TEST(AnimatedBrushTipLoaderTest, DecodeGihFromMemoryPreservesAllLayerPixels) {
    const std::vector<std::uint8_t> layer0 = make_gbr(2u, 1u, 1u, {1u, 2u});
    const std::vector<std::uint8_t> layer1 = make_gbr(2u, 1u, 1u, {3u, 4u});
    const std::vector<std::uint8_t> gih = make_gih(
        "Two Layer Brush",
        "2 ncells:2 cellwidth:2 cellheight:1 spacing:0.5 dim:1 rank0:2 sel0:incremental",
        {layer0, layer1});

    const std::optional<AnimationAPP::AnimatedBrushTipDecoded> decoded =
        AnimationAPP::AnimatedBrushTipLoader::decodeFromMemory(gih.data(), gih.size());

    ASSERT_TRUE(decoded.has_value());
    EXPECT_EQ(decoded->name, "Two Layer Brush");
    EXPECT_EQ(decoded->cellWidth, 2);
    EXPECT_EQ(decoded->cellHeight, 1);
    EXPECT_EQ(decoded->cellCount, 2);
    EXPECT_EQ(decoded->bytesPerPixel, 1);
    EXPECT_FLOAT_EQ(decoded->spacing, 0.5f);
    ASSERT_EQ(decoded->dimensions.size(), 1u);
    EXPECT_EQ(decoded->dimensions[0].rank, 2);
    EXPECT_EQ(decoded->selectionMode, AnimationAPP::LayerSelectionMode::Incremental);

    const std::vector<std::uint8_t> expected_pixels = {1u, 2u, 3u, 4u};
    EXPECT_EQ(decoded->layerPixels, expected_pixels);
}

TEST(AnimatedBrushTipLoaderTest, DecodeGihRejectsMismatchedLayerDimensions) {
    const std::vector<std::uint8_t> layer0 = make_gbr(2u, 1u, 1u, {1u, 2u});
    const std::vector<std::uint8_t> layer1 = make_gbr(1u, 1u, 1u, {3u});
    const std::vector<std::uint8_t> gih = make_gih(
        "Bad Brush",
        "2 ncells:2 cellwidth:2 cellheight:1 spacing:0.25",
        {layer0, layer1});

    const std::optional<AnimationAPP::AnimatedBrushTipDecoded> decoded =
        AnimationAPP::AnimatedBrushTipLoader::decodeFromMemory(gih.data(), gih.size());

    EXPECT_FALSE(decoded.has_value());
}

#endif // _WIN32
