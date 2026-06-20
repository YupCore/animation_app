#include "io/project/raster_payload_runtime_bridge.h"

#include <algorithm>

namespace AnimationAPP {
namespace {

bool payload_tile_bounds(
    const RasterPayloadManifest& manifest,
    RasterTileCoord coord,
    std::uint32_t* out_x,
    std::uint32_t* out_y,
    std::uint32_t* out_width,
    std::uint32_t* out_height) {
    if (!out_x || !out_y || !out_width || !out_height ||
        manifest.width == 0u || manifest.height == 0u) {
        return false;
    }
    const auto tile_x = static_cast<std::uint32_t>(coord.x);
    const auto tile_y = static_cast<std::uint32_t>(coord.y);
    if (coord.x < 0 || coord.y < 0 ||
        tile_x >= manifest.tile_grid_width ||
        tile_y >= manifest.tile_grid_height) {
        return false;
    }

    const std::uint32_t x = tile_x * manifest.tile_size;
    const std::uint32_t y = tile_y * manifest.tile_size;
    if (x >= manifest.width || y >= manifest.height) {
        return false;
    }

    *out_x = x;
    *out_y = y;
    *out_width = (std::min)(manifest.tile_size, manifest.width - x);
    *out_height = (std::min)(manifest.tile_size, manifest.height - y);
    return *out_width > 0u && *out_height > 0u;
}

} // namespace

bool make_raster_payload_manifest(
    DrawingId drawing_id,
    std::uint32_t width,
    std::uint32_t height,
    RasterPayloadManifest* out_manifest) {
    if (!out_manifest || drawing_id == kInvalidDrawingId || width == 0u || height == 0u) {
        return false;
    }
    *out_manifest = RasterPayloadManifest{
        drawing_id,
        width,
        height,
        RasterPayloadPixelFormat::Rgba8Srgb,
        static_cast<std::uint32_t>(kRasterTileSize),
        (width + static_cast<std::uint32_t>(kRasterTileSize) - 1u) /
            static_cast<std::uint32_t>(kRasterTileSize),
        (height + static_cast<std::uint32_t>(kRasterTileSize) - 1u) /
            static_cast<std::uint32_t>(kRasterTileSize),
        0u,
    };
    return true;
}

bool build_raster_payload_tiles_from_image(
    DrawingId drawing_id,
    const ImageRgba8& image,
    RasterPayloadManifest* out_manifest,
    std::vector<RasterPayloadTilePixels>* out_tiles) {
    if (!out_manifest || !out_tiles || !image_rgba8_layout_valid(image) ||
        image.width <= 0 || image.height <= 0 ||
        !make_raster_payload_manifest(
            drawing_id,
            static_cast<std::uint32_t>(image.width),
            static_cast<std::uint32_t>(image.height),
            out_manifest)) {
        return false;
    }

    out_tiles->clear();
    for (std::uint32_t tile_y = 0u; tile_y < out_manifest->tile_grid_height; ++tile_y) {
        for (std::uint32_t tile_x = 0u; tile_x < out_manifest->tile_grid_width; ++tile_x) {
            std::uint32_t bounds_x = 0u;
            std::uint32_t bounds_y = 0u;
            std::uint32_t bounds_width = 0u;
            std::uint32_t bounds_height = 0u;
            if (!payload_tile_bounds(
                    *out_manifest,
                    RasterTileCoord{
                        static_cast<int>(tile_x),
                        static_cast<int>(tile_y),
                    },
                    &bounds_x,
                    &bounds_y,
                    &bounds_width,
                    &bounds_height)) {
                return false;
            }

            RasterPayloadTilePixels tile;
            tile.coord = RasterTileCoord{
                static_cast<int>(tile_x),
                static_cast<int>(tile_y),
            };
            tile.width = bounds_width;
            tile.height = bounds_height;
            tile.pixels_top_to_bottom.resize(
                static_cast<std::size_t>(bounds_width) *
                static_cast<std::size_t>(bounds_height) * 4u,
                0u);

            bool all_zero = true;
            for (std::uint32_t row = 0u; row < bounds_height; ++row) {
                for (std::uint32_t column = 0u; column < bounds_width; ++column) {
                    const std::size_t src_index =
                        (static_cast<std::size_t>(bounds_y + row) *
                             static_cast<std::size_t>(image.width) +
                         static_cast<std::size_t>(bounds_x + column)) *
                        4u;
                    const std::size_t dst_index =
                        (static_cast<std::size_t>(row) *
                             static_cast<std::size_t>(bounds_width) +
                         static_cast<std::size_t>(column)) *
                        4u;
                    for (std::size_t channel = 0u; channel < 4u; ++channel) {
                        const std::uint8_t value = image.pixels[src_index + channel];
                        tile.pixels_top_to_bottom[dst_index + channel] = value;
                        if (value != 0u) {
                            all_zero = false;
                        }
                    }
                }
            }

            if (!all_zero) {
                out_tiles->push_back(std::move(tile));
            }
        }
    }

    out_manifest->tile_record_count =
        static_cast<std::uint32_t>(out_tiles->size());
    return true;
}

bool compose_raster_payload_image(
    const RasterPayloadManifest& manifest,
    const std::vector<RasterPayloadTilePixels>& tiles,
    ImageRgba8* out_image) {
    if (!out_image || manifest.width == 0u || manifest.height == 0u ||
        manifest.pixel_format != RasterPayloadPixelFormat::Rgba8Srgb) {
        return false;
    }

    ImageRgba8 image;
    image.width = static_cast<int>(manifest.width);
    image.height = static_cast<int>(manifest.height);
    image.pixels.assign(
        static_cast<std::size_t>(manifest.width) *
            static_cast<std::size_t>(manifest.height) * 4u,
        0u);

    for (const RasterPayloadTilePixels& tile : tiles) {
        std::uint32_t bounds_x = 0u;
        std::uint32_t bounds_y = 0u;
        std::uint32_t bounds_width = 0u;
        std::uint32_t bounds_height = 0u;
        if (!payload_tile_bounds(
                manifest,
                tile.coord,
                &bounds_x,
                &bounds_y,
                &bounds_width,
                &bounds_height) ||
            tile.width != bounds_width ||
            tile.height != bounds_height ||
            tile.pixels_top_to_bottom.size() !=
                static_cast<std::size_t>(tile.width) *
                    static_cast<std::size_t>(tile.height) * 4u) {
            return false;
        }

        for (std::uint32_t row = 0u; row < tile.height; ++row) {
            for (std::uint32_t column = 0u; column < tile.width; ++column) {
                const std::size_t src_index =
                    (static_cast<std::size_t>(row) *
                         static_cast<std::size_t>(tile.width) +
                     static_cast<std::size_t>(column)) *
                    4u;
                const std::size_t dst_index =
                    (static_cast<std::size_t>(bounds_y + row) *
                         static_cast<std::size_t>(manifest.width) +
                     static_cast<std::size_t>(bounds_x + column)) *
                    4u;
                for (std::size_t channel = 0u; channel < 4u; ++channel) {
                    image.pixels[dst_index + channel] =
                        tile.pixels_top_to_bottom[src_index + channel];
                }
            }
        }
    }

    *out_image = std::move(image);
    return true;
}

} // namespace AnimationAPP
