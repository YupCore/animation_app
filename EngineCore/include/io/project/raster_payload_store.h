#pragma once

#include "common/linear_rgba_image.h"
#include "project/project_document.h"
#include "rendering/raster/raster_tile.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace AnimationAPP {

bool encode_raster_payload_blob(
    const LinearRgba16Image& image,
    std::vector<std::uint8_t>* out_bytes);

bool decode_raster_payload_blob(
    const std::uint8_t* bytes,
    std::size_t size,
    LinearRgba16Image* out_image);

struct RasterPayloadManifest {
    DrawingId drawing_id = kInvalidDrawingId;
    std::uint32_t width = 0u;
    std::uint32_t height = 0u;
    std::uint32_t tile_size = 0u;
    std::uint32_t tile_grid_width = 0u;
    std::uint32_t tile_grid_height = 0u;
    std::uint32_t tile_record_count = 0u;
};

struct RasterPayloadTilePixels {
    RasterTileCoord coord;
    std::uint32_t width = 0u;
    std::uint32_t height = 0u;
    std::vector<std::uint16_t> pixels_top_to_bottom;
};

class RasterPayloadStore {
public:
    RasterPayloadStore() = default;
    explicit RasterPayloadStore(std::string root_path);

    void setRootPath(std::string root_path);
    const std::string& rootPath() const { return m_rootPath; }

    bool ensureRootExists() const;
    bool clear() const;

    bool buildPayloadBlob(
        const LinearRgba16Image& image,
        std::vector<std::uint8_t>* out_bytes) const;
    bool parsePayloadBlob(
        const std::uint8_t* bytes,
        std::size_t size,
        LinearRgba16Image* out_image) const;
    bool writePayload(DrawingId drawing_id, const LinearRgba16Image& image) const;
    bool readPayload(DrawingId drawing_id, LinearRgba16Image* out_image) const;
    bool writePayloadTiles(
        DrawingId drawing_id,
        const RasterPayloadManifest& manifest,
        const std::vector<RasterPayloadTilePixels>& tiles) const;
    bool patchPayloadTiles(
        DrawingId drawing_id,
        const RasterPayloadManifest& manifest,
        const std::vector<RasterPayloadTilePixels>& tiles) const;
    bool readPayloadTiles(
        DrawingId drawing_id,
        RasterPayloadManifest* out_manifest,
        std::vector<RasterPayloadTilePixels>* out_tiles) const;
    bool readPayloadTile(
        DrawingId drawing_id,
        RasterTileCoord coord,
        RasterPayloadManifest* out_manifest,
        RasterPayloadTilePixels* out_tile) const;
    bool readPayloadTileList(
        DrawingId drawing_id,
        const std::vector<RasterTileCoord>& coords,
        RasterPayloadManifest* out_manifest,
        std::vector<RasterPayloadTilePixels>* out_tiles) const;
    bool readPayloadTileRect(
        DrawingId drawing_id,
        RasterIntRect layer_rect,
        RasterPayloadManifest* out_manifest,
        std::vector<RasterPayloadTilePixels>* out_tiles) const;
    bool readPayloadManifest(
        DrawingId drawing_id,
        RasterPayloadManifest* out_manifest) const;
    bool hasPayload(DrawingId drawing_id) const;
    bool deletePayload(DrawingId drawing_id) const;

private:
    std::filesystem::path payloadPath(DrawingId drawing_id) const;

    std::string m_rootPath;
};

} // namespace AnimationAPP
