#include "rendering/raster/tiled_layer_assembler.h"
#include "gpu/gl_helpers.h"
#include "rendering/raster/tiled_raster_runtime.h"
#include "gl_test_fixture.h"

#include <glad/glad.h>

#include <algorithm>
#include <array>
#include <cstdint>

namespace {

class TiledLayerAssemblerFixture : public animationapp_test::GlTestFixture {
protected:
    void SetUp() override {
        GlTestFixture::SetUp();
        ASSERT_TRUE(m_composite_pass.initialize());
    }

    AnimationAPP::LayerCompositePass m_composite_pass;
};

TEST_F(TiledLayerAssemblerFixture, AssemblesTilesIntoOneLayerSourceFramebuffer) {
    constexpr std::uint32_t kWidth = 300u;
    constexpr std::uint32_t kHeight = 300u;

    AnimationAPP::RasterLayerRuntimeState runtime;
    runtime.width = kWidth;
    runtime.height = kHeight;
    runtime.tiled_runtime = std::make_unique<AnimationAPP::TiledRasterRuntime>();
    ASSERT_TRUE(runtime.tiled_runtime->initialize(static_cast<int>(kWidth), static_cast<int>(kHeight)));
    ASSERT_TRUE(animationapp_test::solidTileRestore(
        *runtime.tiled_runtime, {0, 0}, 255u, 0u, 0u, 255u));
    ASSERT_TRUE(animationapp_test::solidTileRestore(
        *runtime.tiled_runtime, {1, 1}, 0u, 255u, 0u, 255u));

    AnimationAPP::TiledLayerAssembler assembler(&m_composite_pass);
    const AnimationAPP::Framebuffer* assembled = nullptr;
    ASSERT_TRUE(assembler.assembleSource(0u, runtime, 12u, 77u, &assembled));
    ASSERT_NE(assembled, nullptr);

    const AnimationAPP::Texture* texture = assembled->getColorTexture();
    ASSERT_NE(texture, nullptr);

    const std::array<unsigned char, 4u> first_pixel =
        animationapp_test::readTexturePixelTopLeft(
            texture->getID(), static_cast<int>(kHeight), 12, 12);
    EXPECT_GT(first_pixel[0], 240u);
    EXPECT_LT(first_pixel[1], 16u);
    EXPECT_LT(first_pixel[2], 16u);

    const std::array<unsigned char, 4u> second_pixel =
        animationapp_test::readTexturePixelTopLeft(
            texture->getID(), static_cast<int>(kHeight), 299, 298);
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

    ASSERT_TRUE(animationapp_test::solidTileRestore(*runtime.tiled_runtime, {0, 0}, 255u, 0u, 0u, 255u));

    AnimationAPP::TiledLayerAssembler assembler(&m_composite_pass);
    const AnimationAPP::Framebuffer* assembled = nullptr;
    ASSERT_TRUE(assembler.assembleSource(0u, runtime, 21u, 88u, &assembled));
    ASSERT_NE(assembled, nullptr);
    ASSERT_NE(assembled->getColorTexture(), nullptr);

    const std::array<unsigned char, 4u> first_pixel =
        animationapp_test::readTexturePixelTopLeft(
            assembled->getColorTexture()->getID(),
            static_cast<int>(kSize),
            kSize / 2,
            kSize / 2);
    EXPECT_GT(first_pixel[0], 240u);
    EXPECT_LT(first_pixel[1], 16u);
    EXPECT_LT(first_pixel[2], 16u);

    runtime.tiled_runtime = std::make_unique<AnimationAPP::TiledRasterRuntime>();
    ASSERT_TRUE(runtime.tiled_runtime->initialize(static_cast<int>(kSize), static_cast<int>(kSize)));
    ASSERT_TRUE(animationapp_test::solidTileRestore(*runtime.tiled_runtime, {0, 0}, 0u, 255u, 0u, 255u));

    ASSERT_TRUE(assembler.assembleSource(0u, runtime, 21u, 88u, &assembled));
    ASSERT_NE(assembled, nullptr);
    ASSERT_NE(assembled->getColorTexture(), nullptr);

    const std::array<unsigned char, 4u> second_pixel =
        animationapp_test::readTexturePixelTopLeft(
            assembled->getColorTexture()->getID(),
            static_cast<int>(kSize),
            kSize / 2,
            kSize / 2);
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
    ASSERT_TRUE(animationapp_test::solidTileRestore(*runtime.tiled_runtime, {0, 0}, 255u, 0u, 0u, 255u));

    AnimationAPP::TiledLayerAssembler assembler(&m_composite_pass);
    const AnimationAPP::Framebuffer* first_output = nullptr;
    ASSERT_TRUE(assembler.assembleSource(0u, runtime, 9u, 5u, &first_output));
    ASSERT_NE(first_output, nullptr);

    const AnimationAPP::Framebuffer* second_output = nullptr;
    ASSERT_TRUE(assembler.assembleSource(0u, runtime, 9u, 5u, &second_output));
    ASSERT_EQ(second_output, first_output);

    const std::array<unsigned char, 4u> pixel =
        animationapp_test::readTexturePixelTopLeft(
        second_output->getColorTexture()->getID(),
        static_cast<int>(kSize),
        kSize / 2,
        kSize / 2);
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
    ASSERT_TRUE(animationapp_test::solidTileRestore(
        *previous_runtime.tiled_runtime, {0, 0}, 255u, 0u, 0u, 255u));

    AnimationAPP::RasterLayerRuntimeState current_runtime;
    current_runtime.width = kSize;
    current_runtime.height = kSize;
    current_runtime.tiled_runtime = std::make_unique<AnimationAPP::TiledRasterRuntime>();
    ASSERT_TRUE(current_runtime.tiled_runtime->initialize(
        static_cast<int>(kSize),
        static_cast<int>(kSize)));
    ASSERT_TRUE(animationapp_test::solidTileRestore(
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

    const std::array<unsigned char, 4u> previous_pixel =
        animationapp_test::readTexturePixelTopLeft(
        previous_output->getColorTexture()->getID(),
        static_cast<int>(kSize),
        kSize / 2,
        kSize / 2);
    EXPECT_GT(previous_pixel[0], 240u);
    EXPECT_LT(previous_pixel[1], 16u);
    EXPECT_LT(previous_pixel[2], 16u);

    const std::array<unsigned char, 4u> current_pixel =
        animationapp_test::readTexturePixelTopLeft(
        current_output->getColorTexture()->getID(),
        static_cast<int>(kSize),
        kSize / 2,
        kSize / 2);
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
    ASSERT_TRUE(animationapp_test::solidTileRestore(*runtime.tiled_runtime, {0, 0}, 255u, 0u, 0u, 255u));
    ASSERT_TRUE(animationapp_test::solidTileRestore(*runtime.tiled_runtime, {1, 1}, 0u, 255u, 0u, 255u));

    AnimationAPP::TiledLayerAssembler assembler(&m_composite_pass);
    const AnimationAPP::Framebuffer* assembled = nullptr;
    ASSERT_TRUE(assembler.assembleSource(0u, runtime, 42u, 7u, &assembled));
    ASSERT_NE(assembled, nullptr);
    ASSERT_NE(assembled->getColorTexture(), nullptr);

    ASSERT_TRUE(animationapp_test::solidTileRestore(*runtime.tiled_runtime, {0, 0}, 0u, 0u, 255u, 255u));

    ASSERT_TRUE(assembler.assembleSource(0u, runtime, 42u, 7u, &assembled));
    ASSERT_NE(assembled, nullptr);
    ASSERT_NE(assembled->getColorTexture(), nullptr);

    const std::array<unsigned char, 4u> updated_tile_pixel =
        animationapp_test::readTexturePixelTopLeft(
        assembled->getColorTexture()->getID(),
        static_cast<int>(kHeight),
        12,
        12);
    EXPECT_LT(updated_tile_pixel[0], 16u);
    EXPECT_LT(updated_tile_pixel[1], 16u);
    EXPECT_GT(updated_tile_pixel[2], 240u);

    const std::array<unsigned char, 4u> untouched_tile_pixel =
        animationapp_test::readTexturePixelTopLeft(
        assembled->getColorTexture()->getID(),
        static_cast<int>(kHeight),
        299,
        298);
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
    ASSERT_TRUE(animationapp_test::solidTileRestore(*runtime.tiled_runtime, {0, 0}, 255u, 0u, 0u, 255u));

    AnimationAPP::TiledLayerAssembler assembler(&m_composite_pass);
    const AnimationAPP::Framebuffer* assembled = nullptr;
    ASSERT_TRUE(assembler.assembleSource(0u, runtime, 56u, 13u, &assembled));
    ASSERT_NE(assembled, nullptr);
    ASSERT_NE(assembled->getColorTexture(), nullptr);

    ASSERT_TRUE(animationapp_test::solidTileRestore(*runtime.tiled_runtime, {1, 1}, 0u, 255u, 0u, 255u));

    ASSERT_TRUE(assembler.assembleSource(0u, runtime, 56u, 13u, &assembled));
    ASSERT_NE(assembled, nullptr);
    ASSERT_NE(assembled->getColorTexture(), nullptr);

    const std::array<unsigned char, 4u> first_tile_pixel =
        animationapp_test::readTexturePixelTopLeft(
        assembled->getColorTexture()->getID(),
        static_cast<int>(kHeight),
        12,
        12);
    EXPECT_GT(first_tile_pixel[0], 240u);
    EXPECT_LT(first_tile_pixel[1], 16u);
    EXPECT_LT(first_tile_pixel[2], 16u);

    const std::array<unsigned char, 4u> second_tile_pixel =
        animationapp_test::readTexturePixelTopLeft(
        assembled->getColorTexture()->getID(),
        static_cast<int>(kHeight),
        299,
        298);
    EXPECT_LT(second_tile_pixel[0], 16u);
    EXPECT_GT(second_tile_pixel[1], 240u);
    EXPECT_LT(second_tile_pixel[2], 16u);
}

} // namespace
