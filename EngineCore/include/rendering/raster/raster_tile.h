#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

namespace AnimationAPP {

inline constexpr int kRasterTileSize = 256;

struct RasterTileCoord {
    int x = 0;
    int y = 0;

    bool operator==(const RasterTileCoord& other) const {
        return x == other.x && y == other.y;
    }
};

struct RasterIntRect {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;

    bool operator==(const RasterIntRect& other) const {
        return x == other.x &&
               y == other.y &&
               width == other.width &&
               height == other.height;
    }
};

inline bool raster_rect_empty(const RasterIntRect& rect) {
    return rect.width <= 0 || rect.height <= 0;
}

inline RasterIntRect raster_rect_intersection(
    const RasterIntRect& a,
    const RasterIntRect& b) {
    const int x0 = std::max(a.x, b.x);
    const int y0 = std::max(a.y, b.y);
    const int x1 = std::min(a.x + a.width, b.x + b.width);
    const int y1 = std::min(a.y + a.height, b.y + b.height);
    return RasterIntRect{x0, y0, std::max(0, x1 - x0), std::max(0, y1 - y0)};
}

inline RasterIntRect raster_rect_union(
    const RasterIntRect& a,
    const RasterIntRect& b) {
    if (raster_rect_empty(a)) {
        return b;
    }
    if (raster_rect_empty(b)) {
        return a;
    }
    const int x0 = std::min(a.x, b.x);
    const int y0 = std::min(a.y, b.y);
    const int x1 = std::max(a.x + a.width, b.x + b.width);
    const int y1 = std::max(a.y + a.height, b.y + b.height);
    return RasterIntRect{x0, y0, x1 - x0, y1 - y0};
}

inline RasterIntRect raster_layer_bounds(int width, int height) {
    return RasterIntRect{0, 0, std::max(0, width), std::max(0, height)};
}

inline RasterIntRect raster_tile_bounds(
    RasterTileCoord coord,
    int layer_width,
    int layer_height) {
    const int x = coord.x * kRasterTileSize;
    const int y = coord.y * kRasterTileSize;
    return raster_rect_intersection(
        RasterIntRect{x, y, kRasterTileSize, kRasterTileSize},
        raster_layer_bounds(layer_width, layer_height));
}

inline RasterTileCoord raster_tile_coord_for_pixel(int x, int y) {
    return RasterTileCoord{
        x >= 0 ? x / kRasterTileSize : -1,
        y >= 0 ? y / kRasterTileSize : -1,
    };
}

inline std::vector<RasterTileCoord> raster_tiles_for_rect(
    RasterIntRect rect,
    int layer_width,
    int layer_height) {
    std::vector<RasterTileCoord> coords;
    rect = raster_rect_intersection(rect, raster_layer_bounds(layer_width, layer_height));
    if (raster_rect_empty(rect)) {
        return coords;
    }

    const int first_x = rect.x / kRasterTileSize;
    const int first_y = rect.y / kRasterTileSize;
    const int last_x = (rect.x + rect.width - 1) / kRasterTileSize;
    const int last_y = (rect.y + rect.height - 1) / kRasterTileSize;
    coords.reserve(static_cast<std::size_t>((last_x - first_x + 1) * (last_y - first_y + 1)));
    for (int tile_y = first_y; tile_y <= last_y; ++tile_y) {
        for (int tile_x = first_x; tile_x <= last_x; ++tile_x) {
            coords.push_back(RasterTileCoord{tile_x, tile_y});
        }
    }
    return coords;
}

} // namespace AnimationAPP
