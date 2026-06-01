#include "rendering/raster/raster_tile.h"

#include <gtest/gtest.h>

namespace {

TEST(RasterTileTest, CoordForPixelUses256PixelGrid) {
    EXPECT_EQ(AnimationAPP::raster_tile_coord_for_pixel(0, 0), (AnimationAPP::RasterTileCoord{0, 0}));
    EXPECT_EQ(AnimationAPP::raster_tile_coord_for_pixel(255, 255), (AnimationAPP::RasterTileCoord{0, 0}));
    EXPECT_EQ(AnimationAPP::raster_tile_coord_for_pixel(256, 256), (AnimationAPP::RasterTileCoord{1, 1}));
    EXPECT_EQ(AnimationAPP::raster_tile_coord_for_pixel(-1, 12), (AnimationAPP::RasterTileCoord{-1, 0}));
}

TEST(RasterTileTest, TileBoundsClampPartialEdges) {
    EXPECT_EQ(
        AnimationAPP::raster_tile_bounds({1, 1}, 300, 300),
        (AnimationAPP::RasterIntRect{256, 256, 44, 44}));
    EXPECT_TRUE(AnimationAPP::raster_rect_empty(
        AnimationAPP::raster_tile_bounds({2, 0}, 300, 300)));
}

TEST(RasterTileTest, TilesForRectClipsToLayerBounds) {
    const std::vector<AnimationAPP::RasterTileCoord> coords =
        AnimationAPP::raster_tiles_for_rect({250, 10, 20, 20}, 512, 512);

    ASSERT_EQ(coords.size(), 2u);
    EXPECT_EQ(coords[0], (AnimationAPP::RasterTileCoord{0, 0}));
    EXPECT_EQ(coords[1], (AnimationAPP::RasterTileCoord{1, 0}));
}

TEST(RasterTileTest, EmptyAndOutOfBoundsRectsProduceNoTiles) {
    EXPECT_TRUE(AnimationAPP::raster_tiles_for_rect({0, 0, 0, 10}, 512, 512).empty());
    EXPECT_TRUE(AnimationAPP::raster_tiles_for_rect({600, 0, 10, 10}, 512, 512).empty());
}

} // namespace
