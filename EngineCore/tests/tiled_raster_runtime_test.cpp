#include "rendering/tiled_raster_runtime.h"

#include "rendering/layer_composite_pass.h"
#include "utils/utilities.h"
#include "wgl_test_context.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace {

std::filesystem::path engine_core_root() {
    return std::filesystem::path(__FILE__).parent_path().parent_path();
}

std::string shader_assets_base_path() {
    std::string path = (engine_core_root() / "assets").string();
    std::replace(path.begin(), path.end(), '\\', '/');
    if (!path.empty() && path.back() != '/') {
        path.push_back('/');
    }
    return path;
}

class TiledRasterRuntimeGlTest : public ::testing::Test {
protected:
    void SetUp() override {
        AnimationAPP::Utilities::setBasePaths(shader_assets_base_path(), "");
        ASSERT_TRUE(context_.initialize());
        ASSERT_TRUE(context_.makeCurrent());
    }

    void TearDown() override {
        context_.destroy();
    }

    AnimationAPP::WglTestContext context_;
};

TEST_F(TiledRasterRuntimeGlTest, ImportSkipsTransparentTilesAndExportsFullImage) {
    constexpr int kWidth = 300;
    constexpr int kHeight = 260;
    std::vector<std::uint8_t> pixels(
        static_cast<std::size_t>(kWidth) *
        static_cast<std::size_t>(kHeight) *
        4u,
        0u);

    const std::size_t red_index = static_cast<std::size_t>((10 * kWidth + 20) * 4);
    pixels[red_index + 0u] = 255u;
    pixels[red_index + 3u] = 255u;

    const std::size_t green_index = static_cast<std::size_t>((258 * kWidth + 299) * 4);
    pixels[green_index + 1u] = 255u;
    pixels[green_index + 3u] = 255u;

    AnimationAPP::TiledRasterRuntime runtime;
    ASSERT_TRUE(runtime.importSrgbRgba8(pixels.data(), kWidth, kHeight, true));
    EXPECT_EQ(runtime.tileCount(), 2u);

    std::vector<std::uint8_t> exported;
    ASSERT_TRUE(runtime.exportSrgbRgba8(&exported));
    ASSERT_EQ(exported.size(), pixels.size());
    EXPECT_EQ(exported[red_index + 0u], 255u);
    EXPECT_EQ(exported[red_index + 3u], 255u);
    EXPECT_EQ(exported[green_index + 1u], 255u);
    EXPECT_EQ(exported[green_index + 3u], 255u);
}

TEST_F(TiledRasterRuntimeGlTest, RestoreTileCanClearSparseTile) {
    constexpr int kWidth = 256;
    constexpr int kHeight = 256;
    std::vector<std::uint8_t> pixels(
        static_cast<std::size_t>(kWidth) *
        static_cast<std::size_t>(kHeight) *
        4u,
        0u);
    pixels[3u] = 255u;

    AnimationAPP::TiledRasterRuntime runtime;
    ASSERT_TRUE(runtime.importSrgbRgba8(pixels.data(), kWidth, kHeight, true));
    ASSERT_EQ(runtime.tileCount(), 1u);

    std::fill(pixels.begin(), pixels.end(), 0u);
    ASSERT_TRUE(runtime.restoreTileSrgbRgba8({0, 0}, pixels.data(), kWidth, kHeight, true));
    EXPECT_EQ(runtime.tileCount(), 0u);
}

TEST_F(TiledRasterRuntimeGlTest, PartialRectImportPreservesExistingPixelsOutsideRect) {
    constexpr int kWidth = 300;
    constexpr int kHeight = 300;
    std::vector<std::uint8_t> pixels(
        static_cast<std::size_t>(kWidth) *
        static_cast<std::size_t>(kHeight) *
        4u,
        0u);

    const std::size_t preserved_index = static_cast<std::size_t>((20 * kWidth + 20) * 4);
    pixels[preserved_index + 0u] = 255u;
    pixels[preserved_index + 3u] = 255u;

    AnimationAPP::TiledRasterRuntime runtime;
    ASSERT_TRUE(runtime.importSrgbRgba8(pixels.data(), kWidth, kHeight, true));
    ASSERT_EQ(runtime.tileCount(), 1u);

    std::fill(pixels.begin(), pixels.end(), 0u);
    ASSERT_TRUE(runtime.importSrgbRgba8Rect(
        pixels.data(),
        kWidth,
        kHeight,
        true,
        AnimationAPP::RasterIntRect{100, 100, 16, 16}));

    std::vector<std::uint8_t> exported;
    ASSERT_TRUE(runtime.exportSrgbRgba8(&exported));
    ASSERT_EQ(exported.size(), pixels.size());
    EXPECT_EQ(exported[preserved_index + 0u], 255u);
    EXPECT_EQ(exported[preserved_index + 3u], 255u);
    EXPECT_EQ(runtime.tileCount(), 1u);
}

TEST_F(TiledRasterRuntimeGlTest, SubrectImportClipsDestinationAndKeepsSourceOffset) {
    constexpr int kWidth = 8;
    constexpr int kHeight = 8;
    constexpr int kSourceWidth = 4;
    constexpr int kSourceHeight = 4;
    std::vector<std::uint8_t> pixels(
        static_cast<std::size_t>(kSourceWidth) *
        static_cast<std::size_t>(kSourceHeight) *
        4u,
        0u);
    const std::size_t visible_source =
        static_cast<std::size_t>((2 * kSourceWidth + 2) * 4);
    pixels[visible_source + 0u] = 255u;
    pixels[visible_source + 3u] = 255u;

    AnimationAPP::TiledRasterRuntime runtime;
    ASSERT_TRUE(runtime.initialize(kWidth, kHeight));
    ASSERT_TRUE(runtime.importSrgbRgba8Subrect(
        pixels.data(),
        kSourceWidth,
        kSourceHeight,
        true,
        AnimationAPP::RasterIntRect{-2, -2, kSourceWidth, kSourceHeight}));

    std::vector<std::uint8_t> exported;
    ASSERT_TRUE(runtime.exportSrgbRgba8(&exported));
    ASSERT_EQ(exported.size(), static_cast<std::size_t>(kWidth * kHeight * 4));
    const std::size_t clipped_destination = static_cast<std::size_t>((0 * kWidth + 0) * 4);
    EXPECT_EQ(exported[clipped_destination + 0u], 255u);
    EXPECT_EQ(exported[clipped_destination + 3u], 255u);

    const std::size_t wrong_unclipped_destination =
        static_cast<std::size_t>((2 * kWidth + 2) * 4);
    EXPECT_EQ(exported[wrong_unclipped_destination + 3u], 0u);
}

TEST_F(TiledRasterRuntimeGlTest, LayerCompositeUsesTileSourceOrigin) {
    AnimationAPP::TiledRasterRuntime runtime;
    ASSERT_TRUE(runtime.initialize(300, 260));
    AnimationAPP::RasterTileRuntime* tile = runtime.ensureTile({1, 1});
    ASSERT_NE(tile, nullptr);
    ASSERT_TRUE(tile->framebuffer.isValid());
    tile->framebuffer.clear(1.0f, 0.0f, 0.0f, 1.0f);

    AnimationAPP::LayerCompositePass composite_pass;
    ASSERT_TRUE(composite_pass.initialize());

    AnimationAPP::Framebuffer target;
    ASSERT_TRUE(target.create(
        "tiled_composite_target",
        300,
        260,
        false,
        GL_RGBA8,
        GL_RGBA,
        GL_UNSIGNED_BYTE,
        GL_NEAREST,
        GL_CLAMP_TO_EDGE));

    const AnimationAPP::RasterIntRect bounds =
        AnimationAPP::raster_tile_bounds({1, 1}, runtime.width(), runtime.height());
    AnimationAPP::LayerCompositeState state;
    state.source_width = static_cast<std::uint32_t>(runtime.width());
    state.source_height = static_cast<std::uint32_t>(runtime.height());
    state.source_origin = glm::vec2(static_cast<float>(bounds.x), static_cast<float>(bounds.y));
    state.source_texture_width = static_cast<std::uint32_t>(bounds.width);
    state.source_texture_height = static_cast<std::uint32_t>(bounds.height);
    state.composition_to_layer = glm::mat3(1.0f);

    composite_pass.beginCompositionTarget(target, glm::vec4(0.0f));
    ASSERT_TRUE(composite_pass.compositeRasterLayerOverColor(
        state,
        tile->framebuffer.getColorTexture()->getID(),
        glm::vec4(0.0f),
        target));

    std::vector<unsigned char> outside = target.getColorTexture()->read(255, 255, 1, 1);
    ASSERT_EQ(outside.size(), 4u);
    EXPECT_LT(outside[3], 8u);

    std::vector<unsigned char> inside = target.getColorTexture()->read(299, 258, 1, 1);
    ASSERT_EQ(inside.size(), 4u);
    EXPECT_GT(inside[0], 247u);
    EXPECT_LT(inside[1], 8u);
    EXPECT_LT(inside[2], 8u);
    EXPECT_GT(inside[3], 247u);
}

} // namespace
