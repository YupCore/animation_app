#pragma once

#include "io/project/raster_payload_store.h"
#include "rendering/raster/raster_layer_runtime.h"

#include <vector>

namespace AnimationAPP {

bool make_raster_payload_manifest(
    DrawingId drawing_id,
    std::uint32_t width,
    std::uint32_t height,
    RasterPayloadManifest* out_manifest);

bool build_raster_payload_tiles_from_image(
    DrawingId drawing_id,
    const ImageRgba8& image,
    RasterPayloadManifest* out_manifest,
    std::vector<RasterPayloadTilePixels>* out_tiles);

bool compose_raster_payload_image(
    const RasterPayloadManifest& manifest,
    const std::vector<RasterPayloadTilePixels>& tiles,
    ImageRgba8* out_image);

bool export_all_raster_runtime_payload_tiles_rgba8(
    const RasterLayerRuntimeState& runtime,
    std::vector<RasterPayloadTilePixels>* out_tiles);

bool export_raster_runtime_payload_tiles_rgba8(
    const RasterLayerRuntimeState& runtime,
    const std::vector<RasterTileCoord>& coords,
    std::vector<RasterPayloadTilePixels>* out_tiles);

bool import_raster_runtime_payload_tiles_rgba8(
    RasterLayerRuntimeState& runtime,
    const RasterPayloadManifest& manifest,
    const std::vector<RasterPayloadTilePixels>& tiles,
    bool sync_workspace = true);

} // namespace AnimationAPP
