#include "io/project/raster_payload_runtime_bridge.h"

#include "common/raster_pixel_conversion.h"

namespace AnimationAPP {

bool export_all_raster_runtime_payload_tiles_rgba8(
    const RasterLayerRuntimeState& runtime,
    std::vector<RasterPayloadTilePixels>* out_tiles) {
    if (!runtime.tiled_runtime) {
        return false;
    }
    return export_raster_runtime_payload_tiles_rgba8(
        runtime,
        runtime.tiled_runtime->exportTileCoords(),
        out_tiles);
}

bool export_raster_runtime_payload_tiles_rgba8(
    const RasterLayerRuntimeState& runtime,
    const std::vector<RasterTileCoord>& coords,
    std::vector<RasterPayloadTilePixels>* out_tiles) {
    if (!out_tiles || !runtime.tiled_runtime || !runtime.tiled_runtime->isInitialized()) {
        return false;
    }

    std::vector<RasterTileLinearRgba16Payload> runtime_tiles;
    if (!runtime.tiled_runtime->exportTilesLinearRgba16(
            coords,
            /*pixels_top_to_bottom=*/true,
            &runtime_tiles)) {
        return false;
    }

    out_tiles->clear();
    out_tiles->reserve(runtime_tiles.size());
    for (RasterTileLinearRgba16Payload& runtime_tile : runtime_tiles) {
        std::vector<std::uint8_t> rgba8_pixels;
        if (!linear_rgba16_words_to_srgb_rgba8(
                runtime_tile.pixels.data(),
                static_cast<int>(runtime_tile.width),
                static_cast<int>(runtime_tile.height),
                /*pixels_top_to_bottom=*/true,
                &rgba8_pixels)) {
            return false;
        }
        out_tiles->push_back(RasterPayloadTilePixels{
            runtime_tile.coord,
            runtime_tile.width,
            runtime_tile.height,
            std::move(rgba8_pixels),
        });
    }
    return true;
}

bool import_raster_runtime_payload_tiles_rgba8(
    RasterLayerRuntimeState& runtime,
    const RasterPayloadManifest& manifest,
    const std::vector<RasterPayloadTilePixels>& tiles,
    bool sync_workspace) {
    if (!runtime.tiled_runtime ||
        !runtime.tiled_runtime->isInitialized() ||
        runtime.width != manifest.width ||
        runtime.height != manifest.height ||
        manifest.pixel_format != RasterPayloadPixelFormat::Rgba8Srgb) {
        return false;
    }

    std::vector<RasterTileLinearRgba16Payload> runtime_tiles;
    runtime_tiles.reserve(tiles.size());
    for (const RasterPayloadTilePixels& tile : tiles) {
        std::vector<std::uint16_t> linear_pixels;
        if (!srgb_rgba8_to_linear_rgba16_words(
                tile.pixels_top_to_bottom.data(),
                static_cast<int>(tile.width),
                static_cast<int>(tile.height),
                /*out_pixels_top_to_bottom=*/true,
                &linear_pixels)) {
            return false;
        }
        runtime_tiles.push_back(RasterTileLinearRgba16Payload{
            tile.coord,
            tile.width,
            tile.height,
            std::move(linear_pixels),
        });
    }

    if (!runtime.tiled_runtime->importTilesLinearRgba16(
            runtime_tiles,
            /*pixels_top_to_bottom=*/true)) {
        return false;
    }
    return !sync_workspace || sync_paint_workspace_from_tiled_runtime(runtime);
}

} // namespace AnimationAPP
