#include "rendering/raster/tiled_layer_assembler.h"

#include "rendering/gl/gl_helpers.h"
#include "rendering/raster/tiled_raster_runtime.h"
#include "utils/utilities.h"
#include "wgl_test_context.h"

#include <glad/glad.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace {

std::string shaderAssetsBasePath() {
    std::string path =
        (std::filesystem::path(__FILE__).parent_path().parent_path() / "assets")
            .string();
    std::replace(path.begin(), path.end(), '\\', '/');
    if (!path.empty() && path.back() != '/') {
        path.push_back('/');
    }
    return path;
}

std::vector<unsigned char> readTexturePixelGlBottomLeft(GLuint texture_id, int x, int y) {
    GLuint fbo = 0u;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(
        GL_FRAMEBUFFER,
        GL_COLOR_ATTACHMENT0,
        GL_TEXTURE_2D,
        texture_id,
        0);

    std::vector<unsigned char> pixel;
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE) {
        pixel.resize(4u);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
        glPixelStorei(GL_PACK_ALIGNMENT, 4);
        if (glGetError() != GL_NO_ERROR) {
            pixel.clear();
        }
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &fbo);
    return pixel;
}

std::vector<unsigned char> readTexturePixelTopLeft(
    GLuint texture_id,
    int texture_height,
    int x,
    int y) {
    return readTexturePixelGlBottomLeft(texture_id, x, texture_height - 1 - y);
}

std::vector<std::uint8_t> solidRgba8TilePixels(
    int width,
    int height,
    std::uint8_t red,
    std::uint8_t green,
    std::uint8_t blue,
    std::uint8_t alpha) {
    std::vector<std::uint8_t> pixels(
        static_cast<std::size_t>(width) *
        static_cast<std::size_t>(height) *
        4u);
    for (std::size_t index = 0; index < pixels.size(); index += 4u) {
        pixels[index + 0u] = red;
        pixels[index + 1u] = green;
        pixels[index + 2u] = blue;
        pixels[index + 3u] = alpha;
    }
    return pixels;
}

bool restoreSolidTile(
    AnimationAPP::TiledRasterRuntime& runtime,
    AnimationAPP::RasterTileCoord coord,
    std::uint8_t red,
    std::uint8_t green,
    std::uint8_t blue,
    std::uint8_t alpha) {
    const AnimationAPP::RasterIntRect bounds =
        AnimationAPP::raster_tile_bounds(coord, runtime.width(), runtime.height());
    if (AnimationAPP::raster_rect_empty(bounds)) {
        return false;
    }
    const std::vector<std::uint8_t> pixels = solidRgba8TilePixels(
        bounds.width,
        bounds.height,
        red,
        green,
        blue,
        alpha);
    return runtime.restoreTileSrgbRgba8(
        coord,
        pixels.data(),
        bounds.width,
        bounds.height,
        true);
}

class TiledLayerAssemblerFixture : public ::testing::Test {
protected:
    static void SetUpTestSuite() {
        s_context = std::make_unique<AnimationAPP::WglTestContext>();
        s_context_ready = s_context->initialize();
    }

    static void TearDownTestSuite() {
        s_context.reset();
        s_context_ready = false;
    }

    void SetUp() override {
        if (!s_context_ready || !s_context || !s_context->makeCurrent()) {
            GTEST_SKIP() << "WGL test context unavailable";
        }
        AnimationAPP::Utilities::setBasePaths(shaderAssetsBasePath(), "");
        ASSERT_TRUE(m_composite_pass.initialize());
    }

    AnimationAPP::LayerCompositePass m_composite_pass;

private:
    static std::unique_ptr<AnimationAPP::WglTestContext> s_context;
    static bool s_context_ready;
};

std::unique_ptr<AnimationAPP::WglTestContext> TiledLayerAssemblerFixture::s_context;
bool TiledLayerAssemblerFixture::s_context_ready = false;

TEST_F(TiledLayerAssemblerFixture, AssemblesTilesIntoOneLayerSourceFramebuffer) {
    constexpr std::uint32_t kWidth = 300u;
    constexpr std::uint32_t kHeight = 300u;

    AnimationAPP::RasterLayerRuntimeState runtime;
    runtime.width = kWidth;
    runtime.height = kHeight;
    runtime.tiled_runtime = std::make_unique<AnimationAPP::TiledRasterRuntime>();
    ASSERT_TRUE(runtime.tiled_runtime->initialize(static_cast<int>(kWidth), static_cast<int>(kHeight)));

    AnimationAPP::RasterTileRuntime* first_tile = runtime.tiled_runtime->ensureTile({0, 0});
    ASSERT_NE(first_tile, nullptr);
    AnimationAPP::GlHelpers::clearFramebuffer(first_tile->framebuffer, 1.0f, 0.0f, 0.0f, 1.0f);

    AnimationAPP::RasterTileRuntime* second_tile = runtime.tiled_runtime->ensureTile({1, 1});
    ASSERT_NE(second_tile, nullptr);
    AnimationAPP::GlHelpers::clearFramebuffer(second_tile->framebuffer, 0.0f, 1.0f, 0.0f, 1.0f);

    AnimationAPP::TiledLayerAssembler assembler(&m_composite_pass);
    const AnimationAPP::Framebuffer* assembled = nullptr;
    ASSERT_TRUE(assembler.assembleSource(0u, runtime, 12u, 77u, &assembled));
    ASSERT_NE(assembled, nullptr);

    const AnimationAPP::Texture* texture = assembled->getColorTexture();
    ASSERT_NE(texture, nullptr);

    const std::vector<unsigned char> first_pixel =
        readTexturePixelTopLeft(texture->getID(), static_cast<int>(kHeight), 12, 12);
    ASSERT_EQ(first_pixel.size(), 4u);
    EXPECT_GT(first_pixel[0], 240u);
    EXPECT_LT(first_pixel[1], 16u);
    EXPECT_LT(first_pixel[2], 16u);

    const std::vector<unsigned char> second_pixel =
        readTexturePixelTopLeft(texture->getID(), static_cast<int>(kHeight), 299, 298);
    ASSERT_EQ(second_pixel.size(), 4u);
    EXPECT_LT(second_pixel[0], 16u);
    EXPECT_GT(second_pixel[1], 240u);
    EXPECT_LT(second_pixel[2], 16u);
}

TEST_F(TiledLayerAssemblerFixture, RebuildsWhenTiledRuntimeInstanceChanges) {
    constexpr std::uint32_t kSize = 64u;

    AnimationAPP::RasterLayerRuntimeState runtime;
    runtime.width = kSize;
    runtime.height = kSize;
    runtime.tiled_runtime = std::make_unique<AnimationAPP::TiledRasterRuntime>();
    ASSERT_TRUE(runtime.tiled_runtime->initialize(static_cast<int>(kSize), static_cast<int>(kSize)));

    AnimationAPP::RasterTileRuntime* original_tile = runtime.tiled_runtime->ensureTile({0, 0});
    ASSERT_NE(original_tile, nullptr);
    AnimationAPP::GlHelpers::clearFramebuffer(original_tile->framebuffer, 1.0f, 0.0f, 0.0f, 1.0f);

    AnimationAPP::TiledLayerAssembler assembler(&m_composite_pass);
    const AnimationAPP::Framebuffer* assembled = nullptr;
    ASSERT_TRUE(assembler.assembleSource(0u, runtime, 21u, 88u, &assembled));
    ASSERT_NE(assembled, nullptr);
    ASSERT_NE(assembled->getColorTexture(), nullptr);

    const std::vector<unsigned char> first_pixel =
        readTexturePixelTopLeft(
            assembled->getColorTexture()->getID(),
            static_cast<int>(kSize),
            kSize / 2,
            kSize / 2);
    ASSERT_EQ(first_pixel.size(), 4u);
    EXPECT_GT(first_pixel[0], 240u);
    EXPECT_LT(first_pixel[1], 16u);
    EXPECT_LT(first_pixel[2], 16u);

    runtime.tiled_runtime = std::make_unique<AnimationAPP::TiledRasterRuntime>();
    ASSERT_TRUE(runtime.tiled_runtime->initialize(static_cast<int>(kSize), static_cast<int>(kSize)));
    AnimationAPP::RasterTileRuntime* recreated_tile = runtime.tiled_runtime->ensureTile({0, 0});
    ASSERT_NE(recreated_tile, nullptr);
    AnimationAPP::GlHelpers::clearFramebuffer(recreated_tile->framebuffer, 0.0f, 1.0f, 0.0f, 1.0f);

    ASSERT_TRUE(assembler.assembleSource(0u, runtime, 21u, 88u, &assembled));
    ASSERT_NE(assembled, nullptr);
    ASSERT_NE(assembled->getColorTexture(), nullptr);

    const std::vector<unsigned char> second_pixel =
        readTexturePixelTopLeft(
            assembled->getColorTexture()->getID(),
            static_cast<int>(kSize),
            kSize / 2,
            kSize / 2);
    ASSERT_EQ(second_pixel.size(), 4u);
    EXPECT_LT(second_pixel[0], 16u);
    EXPECT_GT(second_pixel[1], 240u);
    EXPECT_LT(second_pixel[2], 16u);
}

TEST_F(TiledLayerAssemblerFixture, ReusesAssemblySlotWhenRevisionIsUnchanged) {
    constexpr std::uint32_t kSize = 64u;

    AnimationAPP::RasterLayerRuntimeState runtime;
    runtime.width = kSize;
    runtime.height = kSize;
    runtime.tiled_runtime = std::make_unique<AnimationAPP::TiledRasterRuntime>();
    ASSERT_TRUE(runtime.tiled_runtime->initialize(static_cast<int>(kSize), static_cast<int>(kSize)));
    ASSERT_TRUE(restoreSolidTile(*runtime.tiled_runtime, {0, 0}, 255u, 0u, 0u, 255u));

    AnimationAPP::TiledLayerAssembler assembler(&m_composite_pass);
    const AnimationAPP::Framebuffer* first_output = nullptr;
    ASSERT_TRUE(assembler.assembleSource(0u, runtime, 9u, 5u, &first_output));
    ASSERT_NE(first_output, nullptr);

    const AnimationAPP::Framebuffer* second_output = nullptr;
    ASSERT_TRUE(assembler.assembleSource(0u, runtime, 9u, 5u, &second_output));
    ASSERT_EQ(second_output, first_output);

    const std::vector<unsigned char> pixel = readTexturePixelTopLeft(
        second_output->getColorTexture()->getID(),
        static_cast<int>(kSize),
        kSize / 2,
        kSize / 2);
    ASSERT_EQ(pixel.size(), 4u);
    EXPECT_GT(pixel[0], 240u);
    EXPECT_LT(pixel[1], 16u);
    EXPECT_LT(pixel[2], 16u);
}

TEST_F(TiledLayerAssemblerFixture, KeepsDistinctDrawingSourcesInSeparateFramebuffers) {
    constexpr std::uint32_t kSize = 64u;

    AnimationAPP::RasterLayerRuntimeState previous_runtime;
    previous_runtime.width = kSize;
    previous_runtime.height = kSize;
    previous_runtime.tiled_runtime = std::make_unique<AnimationAPP::TiledRasterRuntime>();
    ASSERT_TRUE(previous_runtime.tiled_runtime->initialize(
        static_cast<int>(kSize),
        static_cast<int>(kSize)));
    ASSERT_TRUE(restoreSolidTile(
        *previous_runtime.tiled_runtime, {0, 0}, 255u, 0u, 0u, 255u));

    AnimationAPP::RasterLayerRuntimeState current_runtime;
    current_runtime.width = kSize;
    current_runtime.height = kSize;
    current_runtime.tiled_runtime = std::make_unique<AnimationAPP::TiledRasterRuntime>();
    ASSERT_TRUE(current_runtime.tiled_runtime->initialize(
        static_cast<int>(kSize),
        static_cast<int>(kSize)));
    ASSERT_TRUE(restoreSolidTile(
        *current_runtime.tiled_runtime, {0, 0}, 0u, 255u, 0u, 255u));

    AnimationAPP::TiledLayerAssembler assembler(&m_composite_pass);
    const AnimationAPP::Framebuffer* previous_output = nullptr;
    ASSERT_TRUE(assembler.assembleSource(
        0u,
        previous_runtime,
        9u,
        100u,
        &previous_output));
    ASSERT_NE(previous_output, nullptr);

    const AnimationAPP::Framebuffer* current_output = nullptr;
    ASSERT_TRUE(assembler.assembleSource(
        0u,
        current_runtime,
        9u,
        200u,
        &current_output));
    ASSERT_NE(current_output, nullptr);
    ASSERT_NE(current_output, previous_output);

    const std::vector<unsigned char> previous_pixel = readTexturePixelTopLeft(
        previous_output->getColorTexture()->getID(),
        static_cast<int>(kSize),
        kSize / 2,
        kSize / 2);
    ASSERT_EQ(previous_pixel.size(), 4u);
    EXPECT_GT(previous_pixel[0], 240u);
    EXPECT_LT(previous_pixel[1], 16u);
    EXPECT_LT(previous_pixel[2], 16u);

    const std::vector<unsigned char> current_pixel = readTexturePixelTopLeft(
        current_output->getColorTexture()->getID(),
        static_cast<int>(kSize),
        kSize / 2,
        kSize / 2);
    ASSERT_EQ(current_pixel.size(), 4u);
    EXPECT_LT(current_pixel[0], 16u);
    EXPECT_GT(current_pixel[1], 240u);
    EXPECT_LT(current_pixel[2], 16u);
}

TEST_F(TiledLayerAssemblerFixture, IncrementalTileUpdatePreservesUntouchedTiles) {
    constexpr std::uint32_t kWidth = 300u;
    constexpr std::uint32_t kHeight = 300u;

    AnimationAPP::RasterLayerRuntimeState runtime;
    runtime.width = kWidth;
    runtime.height = kHeight;
    runtime.tiled_runtime = std::make_unique<AnimationAPP::TiledRasterRuntime>();
    ASSERT_TRUE(runtime.tiled_runtime->initialize(static_cast<int>(kWidth), static_cast<int>(kHeight)));
    ASSERT_TRUE(restoreSolidTile(*runtime.tiled_runtime, {0, 0}, 255u, 0u, 0u, 255u));
    ASSERT_TRUE(restoreSolidTile(*runtime.tiled_runtime, {1, 1}, 0u, 255u, 0u, 255u));

    AnimationAPP::TiledLayerAssembler assembler(&m_composite_pass);
    const AnimationAPP::Framebuffer* assembled = nullptr;
    ASSERT_TRUE(assembler.assembleSource(0u, runtime, 42u, 7u, &assembled));
    ASSERT_NE(assembled, nullptr);
    ASSERT_NE(assembled->getColorTexture(), nullptr);

    ASSERT_TRUE(restoreSolidTile(*runtime.tiled_runtime, {0, 0}, 0u, 0u, 255u, 255u));

    ASSERT_TRUE(assembler.assembleSource(0u, runtime, 42u, 7u, &assembled));
    ASSERT_NE(assembled, nullptr);
    ASSERT_NE(assembled->getColorTexture(), nullptr);

    const std::vector<unsigned char> updated_tile_pixel = readTexturePixelTopLeft(
        assembled->getColorTexture()->getID(),
        static_cast<int>(kHeight),
        12,
        12);
    ASSERT_EQ(updated_tile_pixel.size(), 4u);
    EXPECT_LT(updated_tile_pixel[0], 16u);
    EXPECT_LT(updated_tile_pixel[1], 16u);
    EXPECT_GT(updated_tile_pixel[2], 240u);

    const std::vector<unsigned char> untouched_tile_pixel = readTexturePixelTopLeft(
        assembled->getColorTexture()->getID(),
        static_cast<int>(kHeight),
        299,
        298);
    ASSERT_EQ(untouched_tile_pixel.size(), 4u);
    EXPECT_LT(untouched_tile_pixel[0], 16u);
    EXPECT_GT(untouched_tile_pixel[1], 240u);
    EXPECT_LT(untouched_tile_pixel[2], 16u);
}

TEST_F(TiledLayerAssemblerFixture, RebuildsWhenTileLayoutChanges) {
    constexpr std::uint32_t kWidth = 300u;
    constexpr std::uint32_t kHeight = 300u;

    AnimationAPP::RasterLayerRuntimeState runtime;
    runtime.width = kWidth;
    runtime.height = kHeight;
    runtime.tiled_runtime = std::make_unique<AnimationAPP::TiledRasterRuntime>();
    ASSERT_TRUE(runtime.tiled_runtime->initialize(static_cast<int>(kWidth), static_cast<int>(kHeight)));
    ASSERT_TRUE(restoreSolidTile(*runtime.tiled_runtime, {0, 0}, 255u, 0u, 0u, 255u));

    AnimationAPP::TiledLayerAssembler assembler(&m_composite_pass);
    const AnimationAPP::Framebuffer* assembled = nullptr;
    ASSERT_TRUE(assembler.assembleSource(0u, runtime, 56u, 13u, &assembled));
    ASSERT_NE(assembled, nullptr);
    ASSERT_NE(assembled->getColorTexture(), nullptr);

    ASSERT_TRUE(restoreSolidTile(*runtime.tiled_runtime, {1, 1}, 0u, 255u, 0u, 255u));

    ASSERT_TRUE(assembler.assembleSource(0u, runtime, 56u, 13u, &assembled));
    ASSERT_NE(assembled, nullptr);
    ASSERT_NE(assembled->getColorTexture(), nullptr);

    const std::vector<unsigned char> first_tile_pixel = readTexturePixelTopLeft(
        assembled->getColorTexture()->getID(),
        static_cast<int>(kHeight),
        12,
        12);
    ASSERT_EQ(first_tile_pixel.size(), 4u);
    EXPECT_GT(first_tile_pixel[0], 240u);
    EXPECT_LT(first_tile_pixel[1], 16u);
    EXPECT_LT(first_tile_pixel[2], 16u);

    const std::vector<unsigned char> second_tile_pixel = readTexturePixelTopLeft(
        assembled->getColorTexture()->getID(),
        static_cast<int>(kHeight),
        299,
        298);
    ASSERT_EQ(second_tile_pixel.size(), 4u);
    EXPECT_LT(second_tile_pixel[0], 16u);
    EXPECT_GT(second_tile_pixel[1], 240u);
    EXPECT_LT(second_tile_pixel[2], 16u);
}

} // namespace
