#pragma once

#include "common/image_rgba8.h"
#include "project/project_document.h"
#include "rendering/raster/raster_proxy_level.h"
#include "rendering/raster/raster_tile.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace AnimationAPP {

enum class RasterPayloadBlobSectionKind : std::uint32_t {
    TileRecords = 1u,
    ProxyPayloads = 2u,
};

enum class RasterPayloadPixelFormat : std::uint32_t {
    Rgba8Srgb = 1u,
};

struct RasterPayloadStorageDiagnostics {
    DrawingId drawing_id = kInvalidDrawingId;
    std::uint32_t payload_tile_count = 0u;
    std::uint32_t empty_tile_count = 0u;
    std::uint32_t solid_tile_count = 0u;
    std::uint32_t raw_tile_count = 0u;
    std::uint32_t lz4_tile_count = 0u;
    std::uint32_t dirty_tiles_written = 0u;
    std::uint64_t bytes_before_shuffle = 0u;
    std::uint64_t bytes_after_preconditioning = 0u;
    std::uint64_t bytes_after_compression = 0u;
};

struct RasterPayloadStoreIoStats {
    std::uint64_t payload_read_ops = 0u;
    std::uint64_t payload_write_ops = 0u;
    std::uint64_t proxy_read_ops = 0u;
    std::uint64_t proxy_write_ops = 0u;
    std::uint64_t bytes_read = 0u;
    std::uint64_t bytes_written = 0u;
    std::uint64_t bytes_before_shuffle_read = 0u;
    std::uint64_t bytes_before_shuffle_written = 0u;
    std::uint64_t bytes_after_preconditioning_read = 0u;
    std::uint64_t bytes_after_preconditioning_written = 0u;
    std::uint64_t bytes_after_compression_read = 0u;
    std::uint64_t bytes_after_compression_written = 0u;
};

struct RasterPayloadManifest {
    DrawingId drawing_id = kInvalidDrawingId;
    std::uint32_t width = 0u;
    std::uint32_t height = 0u;
    RasterPayloadPixelFormat pixel_format = RasterPayloadPixelFormat::Rgba8Srgb;
    std::uint32_t tile_size = 0u;
    std::uint32_t tile_grid_width = 0u;
    std::uint32_t tile_grid_height = 0u;
    std::uint32_t tile_record_count = 0u;
};

struct RasterPayloadTilePixels {
    RasterTileCoord coord;
    std::uint32_t width = 0u;
    std::uint32_t height = 0u;
    std::vector<std::uint8_t> pixels_top_to_bottom;
};

class RasterPayloadStore {
public:
    RasterPayloadStore() = default;
    explicit RasterPayloadStore(std::string root_path);

    void setRootPath(std::string root_path);
    const std::string& rootPath() const { return m_rootPath; }

    bool ensureRootExists() const;
    bool clear() const;

    bool buildTilePayloadBlob(
        const RasterPayloadManifest& manifest,
        const std::vector<RasterPayloadTilePixels>& tiles,
        std::vector<std::uint8_t>* out_bytes) const;
    bool parseTilePayloadBlob(
        const std::uint8_t* bytes,
        std::size_t size,
        RasterPayloadManifest* out_manifest,
        std::vector<RasterPayloadTilePixels>* out_tiles) const;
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
    bool readPayloadDiagnostics(
        DrawingId drawing_id,
        RasterPayloadStorageDiagnostics* out_diagnostics) const;
    bool writeProxyPayloadTiles(
        DrawingId drawing_id,
        RasterProxyLevel proxy_level,
        const RasterPayloadManifest& manifest,
        const std::vector<RasterPayloadTilePixels>& tiles) const;
    bool patchProxyPayloadTiles(
        DrawingId drawing_id,
        RasterProxyLevel proxy_level,
        const RasterPayloadManifest& manifest,
        const std::vector<RasterPayloadTilePixels>& tiles) const;
    bool readProxyPayloadTiles(
        DrawingId drawing_id,
        RasterProxyLevel proxy_level,
        RasterPayloadManifest* out_manifest,
        std::vector<RasterPayloadTilePixels>* out_tiles) const;
    bool readProxyPayloadManifest(
        DrawingId drawing_id,
        RasterProxyLevel proxy_level,
        RasterPayloadManifest* out_manifest) const;
    bool hasProxyPayload(
        DrawingId drawing_id,
        RasterProxyLevel proxy_level) const;
    bool deleteProxyPayload(
        DrawingId drawing_id,
        RasterProxyLevel proxy_level) const;
    const RasterPayloadStorageDiagnostics* lastWriteDiagnostics() const;
    const RasterPayloadStoreIoStats& stats() const { return m_stats; }
    void resetStats() const { m_stats = RasterPayloadStoreIoStats{}; }
    bool hasPayload(DrawingId drawing_id) const;
    bool deletePayload(DrawingId drawing_id) const;

private:
    std::filesystem::path payloadPath(DrawingId drawing_id) const;
    void recordReadStats(
        bool proxy_payload,
        std::size_t blob_bytes,
        const RasterPayloadStorageDiagnostics& diagnostics) const;
    void recordWriteStats(
        bool proxy_payload,
        std::size_t blob_bytes,
        const RasterPayloadStorageDiagnostics& diagnostics) const;

    std::string m_rootPath;
    mutable std::optional<RasterPayloadStorageDiagnostics> m_lastWriteDiagnostics;
    mutable RasterPayloadStoreIoStats m_stats;
};

} // namespace AnimationAPP
