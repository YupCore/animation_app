#include "rendering/raster/tiled_raster_runtime.h"
#include "test_compat.h"

#include "rendering/composition/layer_composite_pass.h"
#include "rendering/render_target_desc.h"
#include "gpu/gl_helpers.h"
#include "common/utilities.h"
#include "wgl_test_context.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <iterator>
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

std::vector<std::uint16_t> make_linear_test_pixels(int width, int height) {
    std::vector<std::uint16_t> pixels(
        static_cast<std::size_t>(width) *
        static_cast<std::size_t>(height) *
        4u,
        0u);
    static constexpr std::uint16_t kChannels[] = {
        0x0000u,
        0x2E66u,
        0x3400u,
        0x3800u,
        0x3A00u,
        0x3C00u,
    };
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const std::size_t index =
                static_cast<std::size_t>((y * width + x) * 4);
            pixels[index + 0u] = kChannels[(x + y) % std::size(kChannels)];
            pixels[index + 1u] = kChannels[(x + 2 * y + 1) % std::size(kChannels)];
            pixels[index + 2u] = kChannels[(2 * x + y + 2) % std::size(kChannels)];
            pixels[index + 3u] = 0x3C00u;
        }
    }
    return pixels;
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
    ASSERT_TRUE(AnimationAPP::import_tiled_raster_runtime_srgb_rgba8_for_test(runtime, pixels.data(), kWidth, kHeight, true));
    EXPECT_GT(runtime.tileCount(), 0u);

    std::vector<std::uint8_t> exported;
    ASSERT_TRUE(AnimationAPP::export_tiled_raster_runtime_srgb_rgba8_for_test(runtime, &exported));
    ASSERT_EQ(exported.size(), pixels.size());
    EXPECT_EQ(exported[red_index + 0u], 255u);
    EXPECT_EQ(exported[red_index + 3u], 255u);
    EXPECT_EQ(exported[green_index + 1u], 255u);
    EXPECT_EQ(exported[green_index + 3u], 255u);
}

TEST_F(TiledRasterRuntimeGlTest, ImportLinearRgba16RoundTripsExactHalfWords) {
    constexpr int kWidth = 4;
    constexpr int kHeight = 3;
    const std::vector<std::uint16_t> pixels =
        make_linear_test_pixels(kWidth, kHeight);

    AnimationAPP::TiledRasterRuntime runtime;
    ASSERT_TRUE(runtime.importLinearRgba16(
        pixels.data(),
        kWidth,
        kHeight,
        /*pixels_top_to_bottom=*/false));

    std::vector<std::uint16_t> exported;
    ASSERT_TRUE(runtime.exportLinearRgba16(&exported));
    EXPECT_EQ(exported, pixels);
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
    ASSERT_TRUE(AnimationAPP::import_tiled_raster_runtime_srgb_rgba8_for_test(runtime, pixels.data(), kWidth, kHeight, true));
    ASSERT_GT(runtime.tileCount(), 0u);

    std::fill(pixels.begin(), pixels.end(), 0u);
    ASSERT_TRUE(AnimationAPP::restore_tile_srgb_rgba8_for_test(runtime, {0, 0}, pixels.data(), kWidth, kHeight, true));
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
    ASSERT_TRUE(AnimationAPP::import_tiled_raster_runtime_srgb_rgba8_for_test(runtime, pixels.data(), kWidth, kHeight, true));
    ASSERT_GT(runtime.tileCount(), 0u);

    std::fill(pixels.begin(), pixels.end(), 0u);
    ASSERT_TRUE(AnimationAPP::import_tiled_raster_runtime_srgb_rgba8_rect_for_test(runtime, 
        pixels.data(),
        kWidth,
        kHeight,
        true,
        AnimationAPP::RasterIntRect{100, 100, 16, 16}));

    std::vector<std::uint8_t> exported;
    ASSERT_TRUE(AnimationAPP::export_tiled_raster_runtime_srgb_rgba8_for_test(runtime, &exported));
    ASSERT_EQ(exported.size(), pixels.size());
    EXPECT_EQ(exported[preserved_index + 0u], 255u);
    EXPECT_EQ(exported[preserved_index + 3u], 255u);
    EXPECT_GT(runtime.tileCount(), 0u);
}

TEST_F(TiledRasterRuntimeGlTest, DirtyRectSinceTracksSubTileImports) {
    constexpr int kWidth = 300;
    constexpr int kHeight = 300;
    std::vector<std::uint8_t> pixels(
        static_cast<std::size_t>(kWidth) *
        static_cast<std::size_t>(kHeight) *
        4u,
        0u);
    pixels[3u] = 255u;

    AnimationAPP::TiledRasterRuntime runtime;
    ASSERT_TRUE(AnimationAPP::import_tiled_raster_runtime_srgb_rgba8_for_test(runtime, pixels.data(), kWidth, kHeight, true));
    const std::uint64_t clean_revision = runtime.revision();

    std::fill(pixels.begin(), pixels.end(), 0u);
    const AnimationAPP::RasterIntRect update_rect{20, 30, 7, 5};
    for (int y = update_rect.y; y < update_rect.y + update_rect.height; ++y) {
        for (int x = update_rect.x; x < update_rect.x + update_rect.width; ++x) {
            const std::size_t index = static_cast<std::size_t>((y * kWidth + x) * 4);
            pixels[index + 1u] = 255u;
            pixels[index + 3u] = 255u;
        }
    }
    ASSERT_TRUE(AnimationAPP::import_tiled_raster_runtime_srgb_rgba8_rect_for_test(runtime, 
        pixels.data(),
        kWidth,
        kHeight,
        true,
        update_rect));

    const AnimationAPP::RasterTileRuntime* tile = runtime.findTile({0, 0});
    ASSERT_NE(tile, nullptr);
    AnimationAPP::RasterIntRect dirty;
    ASSERT_TRUE(runtime.dirtyRectSince(*tile, clean_revision, &dirty));
    EXPECT_EQ(dirty, update_rect);
}

TEST_F(TiledRasterRuntimeGlTest, DirtyRectSinceCollapsesHistoryConservatively) {
    constexpr int kWidth = 300;
    constexpr int kHeight = 300;
    std::vector<std::uint8_t> pixels(
        static_cast<std::size_t>(kWidth) *
        static_cast<std::size_t>(kHeight) *
        4u,
        0u);
    pixels[3u] = 255u;

    AnimationAPP::TiledRasterRuntime runtime;
    ASSERT_TRUE(AnimationAPP::import_tiled_raster_runtime_srgb_rgba8_for_test(runtime, pixels.data(), kWidth, kHeight, true));

    std::uint64_t revision_after_five_updates = 0u;
    for (int index = 0; index < 40; ++index) {
        std::fill(pixels.begin(), pixels.end(), 0u);
        const AnimationAPP::RasterIntRect update_rect{index + 1, 1, 1, 1};
        const std::size_t pixel_index =
            static_cast<std::size_t>((update_rect.y * kWidth + update_rect.x) * 4);
        pixels[pixel_index + 0u] = 255u;
        pixels[pixel_index + 3u] = 255u;
        ASSERT_TRUE(AnimationAPP::import_tiled_raster_runtime_srgb_rgba8_rect_for_test(runtime, 
            pixels.data(),
            kWidth,
            kHeight,
            true,
            update_rect));
        if (index == 4) {
            revision_after_five_updates = runtime.revision();
        }
    }

    const AnimationAPP::RasterTileRuntime* tile = runtime.findTile({0, 0});
    ASSERT_NE(tile, nullptr);
    AnimationAPP::RasterIntRect dirty;
    ASSERT_TRUE(runtime.dirtyRectSince(*tile, revision_after_five_updates, &dirty));
    EXPECT_LE(dirty.x, 6);
    EXPECT_GE(dirty.x + dirty.width, 41);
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
    ASSERT_TRUE(AnimationAPP::import_tiled_raster_runtime_srgb_rgba8_subrect_for_test(runtime, 
        pixels.data(),
        kSourceWidth,
        kSourceHeight,
        true,
        AnimationAPP::RasterIntRect{-2, -2, kSourceWidth, kSourceHeight}));

    std::vector<std::uint8_t> exported;
    ASSERT_TRUE(AnimationAPP::export_tiled_raster_runtime_srgb_rgba8_for_test(runtime, &exported));
    ASSERT_EQ(exported.size(), static_cast<std::size_t>(kWidth * kHeight * 4));
    const std::size_t clipped_destination = static_cast<std::size_t>((0 * kWidth + 0) * 4);
    EXPECT_EQ(exported[clipped_destination + 0u], 255u);
    EXPECT_EQ(exported[clipped_destination + 3u], 255u);

    const std::size_t wrong_unclipped_destination =
        static_cast<std::size_t>((2 * kWidth + 2) * 4);
    EXPECT_EQ(exported[wrong_unclipped_destination + 3u], 0u);
}

TEST_F(TiledRasterRuntimeGlTest, LinearSubrectImportClipsDestinationAndKeepsSourceOffset) {
    constexpr int kWidth = 8;
    constexpr int kHeight = 8;
    constexpr int kSourceWidth = 4;
    constexpr int kSourceHeight = 4;
    std::vector<std::uint16_t> pixels(
        static_cast<std::size_t>(kSourceWidth) *
        static_cast<std::size_t>(kSourceHeight) *
        4u,
        0u);
    const std::size_t visible_source =
        static_cast<std::size_t>(((1 * kSourceWidth) + 2) * 4);
    pixels[visible_source + 0u] = 0x3C00u;
    pixels[visible_source + 1u] = 0x3400u;
    pixels[visible_source + 2u] = 0x2E66u;
    pixels[visible_source + 3u] = 0x3C00u;

    AnimationAPP::TiledRasterRuntime runtime;
    ASSERT_TRUE(runtime.initialize(kWidth, kHeight));
    ASSERT_TRUE(runtime.importLinearRgba16Subrect(
        pixels.data(),
        kSourceWidth,
        kSourceHeight,
        /*pixels_top_to_bottom=*/false,
        AnimationAPP::RasterIntRect{-2, -2, kSourceWidth, kSourceHeight}));

    std::vector<std::uint16_t> exported;
    ASSERT_TRUE(runtime.exportLinearRgba16(&exported));
    ASSERT_EQ(
        exported.size(),
        static_cast<std::size_t>(kWidth * kHeight * 4));
    const std::size_t clipped_destination =
        static_cast<std::size_t>((((kHeight - 1) * kWidth) + 0) * 4);
    EXPECT_EQ(exported[clipped_destination + 0u], 0x3C00u);
    EXPECT_EQ(exported[clipped_destination + 1u], 0x3400u);
    EXPECT_EQ(exported[clipped_destination + 2u], 0x2E66u);
    EXPECT_EQ(exported[clipped_destination + 3u], 0x3C00u);

    const std::size_t wrong_unclipped_destination =
        static_cast<std::size_t>((((kHeight - 1 - 2) * kWidth) + 2) * 4);
    EXPECT_EQ(exported[wrong_unclipped_destination + 3u], 0x0000u);
}

TEST_F(TiledRasterRuntimeGlTest, FramebufferCopyToTilesClipsDestinationAndKeepsSourceOffset) {
    constexpr int kLayerSize = 8;
    constexpr int kSourceSize = 4;
    std::vector<std::uint8_t> pixels(
        static_cast<std::size_t>(kSourceSize) *
        static_cast<std::size_t>(kSourceSize) *
        4u,
        0u);
    const std::size_t visible_source =
        static_cast<std::size_t>((2 * kSourceSize + 2) * 4);
    pixels[visible_source + 0u] = 255u;
    pixels[visible_source + 3u] = 255u;

    AnimationAPP::TiledRasterRuntime source_runtime;
    ASSERT_TRUE(AnimationAPP::import_tiled_raster_runtime_srgb_rgba8_for_test(source_runtime,
        pixels.data(),
        kSourceSize,
        kSourceSize,
        true));
    AnimationAPP::Framebuffer source_framebuffer;
    ASSERT_TRUE(source_framebuffer.create(
        "copy_source",
        AnimationAPP::make_linear_canvas_desc(kSourceSize, kSourceSize)));
    ASSERT_TRUE(source_runtime.copyRectToFramebuffer(
        AnimationAPP::RasterIntRect{0, 0, kSourceSize, kSourceSize},
        source_framebuffer,
        AnimationAPP::RasterIntRect{0, 0, kSourceSize, kSourceSize}));

    AnimationAPP::TiledRasterRuntime runtime;
    ASSERT_TRUE(runtime.initialize(kLayerSize, kLayerSize));
    ASSERT_TRUE(runtime.copyFramebufferRectToTiles(
        source_framebuffer,
        AnimationAPP::RasterIntRect{0, 0, kSourceSize, kSourceSize},
        AnimationAPP::RasterIntRect{-2, -2, kSourceSize, kSourceSize}));

    std::vector<std::uint8_t> exported;
    ASSERT_TRUE(AnimationAPP::export_tiled_raster_runtime_srgb_rgba8_for_test(runtime, &exported));
    const std::size_t clipped_destination =
        static_cast<std::size_t>((0 * kLayerSize + 0) * 4);
    EXPECT_EQ(exported[clipped_destination + 0u], 255u);
    EXPECT_EQ(exported[clipped_destination + 3u], 255u);

    const std::size_t wrong_unclipped_destination =
        static_cast<std::size_t>((2 * kLayerSize + 2) * 4);
    EXPECT_EQ(exported[wrong_unclipped_destination + 3u], 0u);
}

TEST_F(TiledRasterRuntimeGlTest, CopyRectToFramebufferClipsSourceAndKeepsTargetOffset) {
    constexpr int kLayerSize = 8;
    constexpr int kTargetSize = 4;
    std::vector<std::uint8_t> pixels(
        static_cast<std::size_t>(kLayerSize) *
        static_cast<std::size_t>(kLayerSize) *
        4u,
        0u);
    const std::size_t visible_source =
        static_cast<std::size_t>((0 * kLayerSize + 0) * 4);
    pixels[visible_source + 0u] = 255u;
    pixels[visible_source + 3u] = 255u;

    AnimationAPP::TiledRasterRuntime source_runtime;
    ASSERT_TRUE(AnimationAPP::import_tiled_raster_runtime_srgb_rgba8_for_test(source_runtime,
        pixels.data(),
        kLayerSize,
        kLayerSize,
        true));
    AnimationAPP::Framebuffer target_framebuffer;
    ASSERT_TRUE(target_framebuffer.create(
        "copy_target",
        AnimationAPP::make_linear_canvas_desc(kTargetSize, kTargetSize)));
    AnimationAPP::GlHelpers::clearFramebuffer(target_framebuffer, 0.0f, 0.0f, 0.0f, 0.0f);
    ASSERT_TRUE(source_runtime.copyRectToFramebuffer(
        AnimationAPP::RasterIntRect{-2, -2, kTargetSize, kTargetSize},
        target_framebuffer,
        AnimationAPP::RasterIntRect{0, 0, kTargetSize, kTargetSize}));

    AnimationAPP::TiledRasterRuntime copied_runtime;
    ASSERT_TRUE(copied_runtime.initialize(kTargetSize, kTargetSize));
    ASSERT_TRUE(copied_runtime.copyFramebufferRectToTiles(
        target_framebuffer,
        AnimationAPP::RasterIntRect{0, 0, kTargetSize, kTargetSize},
        AnimationAPP::RasterIntRect{0, 0, kTargetSize, kTargetSize}));

    std::vector<std::uint8_t> exported;
    ASSERT_TRUE(AnimationAPP::export_tiled_raster_runtime_srgb_rgba8_for_test(copied_runtime, &exported));
    const std::size_t adjusted_destination =
        static_cast<std::size_t>((2 * kTargetSize + 2) * 4);
    EXPECT_EQ(exported[adjusted_destination + 0u], 255u);
    EXPECT_EQ(exported[adjusted_destination + 3u], 255u);

    const std::size_t wrong_unadjusted_destination =
        static_cast<std::size_t>((0 * kTargetSize + 0) * 4);
    EXPECT_EQ(exported[wrong_unadjusted_destination + 3u], 0u);
}

TEST_F(TiledRasterRuntimeGlTest, LayerCompositeUsesTileSourceOrigin) {
    AnimationAPP::TiledRasterRuntime runtime;
    ASSERT_TRUE(runtime.initialize(300, 260));
    AnimationAPP::RasterTileRuntime* tile = runtime.ensureTile({1, 1});
    ASSERT_NE(tile, nullptr);
    ASSERT_TRUE(tile->framebuffer.isValid());
    AnimationAPP::GlHelpers::clearFramebuffer(tile->framebuffer, 1.0f, 0.0f, 0.0f, 1.0f);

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
    AnimationAPP::LayerRenderTransform state;
    state.source_geometry.full_local_rect =
        AnimationAPP::RasterIntRect{0, 0, runtime.width(), runtime.height()};
    state.source_geometry.visible_local_rect = state.source_geometry.full_local_rect;
    state.source_geometry.sample_local_rect = bounds;
    state.source_geometry.texture_width = static_cast<std::uint32_t>(bounds.width);
    state.source_geometry.texture_height = static_cast<std::uint32_t>(bounds.height);
    state.composition_to_local = glm::mat3(1.0f);

    composite_pass.beginCompositionTarget(target, glm::vec4(0.0f));
    ASSERT_TRUE(composite_pass.compositeRasterLayerOverColor(
        state,
        tile->framebuffer.getColorTexture()->getID(),
        glm::vec4(0.0f),
        target));

    std::vector<unsigned char> outside = target.getColorTexture()->read(255, 1, 1, 1);
    ASSERT_EQ(outside.size(), 4u);
    EXPECT_LT(outside[3], 8u);

    std::vector<unsigned char> inside = target.getColorTexture()->read(299, 1, 1, 1);
    ASSERT_EQ(inside.size(), 4u);
    EXPECT_GT(inside[0], 247u);
    EXPECT_LT(inside[1], 8u);
    EXPECT_LT(inside[2], 8u);
    EXPECT_GT(inside[3], 247u);

    std::vector<unsigned char> wrong_top = target.getColorTexture()->read(299, 258, 1, 1);
    ASSERT_EQ(wrong_top.size(), 4u);
    EXPECT_LT(wrong_top[3], 8u);
}

TEST_F(TiledRasterRuntimeGlTest, LayerCompositeUsesSourceClipRect) {
    AnimationAPP::TiledRasterRuntime runtime;
    ASSERT_TRUE(runtime.initialize(64, 64));
    AnimationAPP::RasterTileRuntime* tile = runtime.ensureTile({0, 0});
    ASSERT_NE(tile, nullptr);
    ASSERT_TRUE(tile->framebuffer.isValid());
    AnimationAPP::GlHelpers::clearFramebuffer(tile->framebuffer, 1.0f, 0.0f, 0.0f, 1.0f);

    AnimationAPP::LayerCompositePass composite_pass;
    ASSERT_TRUE(composite_pass.initialize());

    AnimationAPP::Framebuffer target;
    ASSERT_TRUE(target.create(
        "tiled_composite_clip_target",
        64,
        64,
        false,
        GL_RGBA8,
        GL_RGBA,
        GL_UNSIGNED_BYTE,
        GL_NEAREST,
        GL_CLAMP_TO_EDGE));

    AnimationAPP::LayerRenderTransform state;
    state.source_geometry.full_local_rect =
        AnimationAPP::RasterIntRect{0, 0, runtime.width(), runtime.height()};
    state.source_geometry.visible_local_rect = state.source_geometry.full_local_rect;
    state.source_geometry.sample_local_rect = state.source_geometry.full_local_rect;
    state.source_geometry.texture_width = 64u;
    state.source_geometry.texture_height = 64u;
    state.source_geometry.clip_local_rect = AnimationAPP::RasterIntRect{10, 20, 8, 6};
    state.composition_to_local = glm::mat3(1.0f);

    composite_pass.beginCompositionTarget(target, glm::vec4(0.0f));
    ASSERT_TRUE(composite_pass.compositeRasterLayerOverColor(
        state,
        tile->framebuffer.getColorTexture()->getID(),
        glm::vec4(0.0f),
        target));

    std::vector<unsigned char> above_clip = target.getColorTexture()->read(12, 44, 1, 1);
    ASSERT_EQ(above_clip.size(), 4u);
    EXPECT_LT(above_clip[3], 8u);

    std::vector<unsigned char> inside_clip = target.getColorTexture()->read(12, 41, 1, 1);
    ASSERT_EQ(inside_clip.size(), 4u);
    EXPECT_GT(inside_clip[0], 247u);
    EXPECT_LT(inside_clip[1], 8u);
    EXPECT_LT(inside_clip[2], 8u);
    EXPECT_GT(inside_clip[3], 247u);

    std::vector<unsigned char> right_of_clip = target.getColorTexture()->read(18, 41, 1, 1);
    ASSERT_EQ(right_of_clip.size(), 4u);
    EXPECT_LT(right_of_clip[3], 8u);

    state.source_geometry.clip_local_rect = AnimationAPP::RasterIntRect{70, 70, 4, 4};
    composite_pass.beginCompositionTarget(target, glm::vec4(0.0f));
    ASSERT_TRUE(composite_pass.compositeRasterLayerOverColor(
        state,
        tile->framebuffer.getColorTexture()->getID(),
        glm::vec4(0.0f),
        target));
    std::vector<unsigned char> skipped_clip = target.getColorTexture()->read(12, 41, 1, 1);
    ASSERT_EQ(skipped_clip.size(), 4u);
    EXPECT_LT(skipped_clip[3], 8u);
}

} // namespace
