#pragma once

#include "rendering/gl/framebuffer.h"
#include "rendering/raster/raster_tile.h"

#include <cstdint>
#include <vector>

namespace AnimationAPP {

struct RasterTileDirtyRecord {
    std::uint64_t revision = 0u;
    RasterIntRect rect;
};

struct RasterTileRuntime {
    RasterTileCoord coord;
    Framebuffer framebuffer;
    std::vector<std::uint8_t> backup_rgba8;
    std::uint64_t revision = 0u;
    std::vector<RasterTileDirtyRecord> dirty_history;
};

class TiledRasterRuntime {
public:
    TiledRasterRuntime();
    TiledRasterRuntime(TiledRasterRuntime&&) noexcept = default;
    TiledRasterRuntime& operator=(TiledRasterRuntime&&) noexcept = default;
    TiledRasterRuntime(const TiledRasterRuntime&) = delete;
    TiledRasterRuntime& operator=(const TiledRasterRuntime&) = delete;

    bool initialize(int width, int height);
    void shutdown();
    void clear();

    bool isInitialized() const { return m_width > 0 && m_height > 0; }
    int width() const { return m_width; }
    int height() const { return m_height; }
    std::uint64_t instanceId() const { return m_instance_id; }
    std::uint64_t revision() const { return m_revision; }
    std::uint64_t tileCoordHash() const { return m_tile_coord_hash; }
    const std::vector<RasterTileRuntime>& tiles() const { return m_tiles; }
    std::size_t tileCount() const { return m_tiles.size(); }

    const RasterTileRuntime* findTile(RasterTileCoord coord) const;
    RasterTileRuntime* findTile(RasterTileCoord coord);
    bool dirtyRectSince(
        const RasterTileRuntime& tile,
        std::uint64_t revision,
        RasterIntRect* out_rect) const;
    RasterTileRuntime* ensureTile(RasterTileCoord coord);
    bool clearTile(RasterTileCoord coord);

    bool importSrgbRgba8(
        const std::uint8_t* pixels,
        int width,
        int height,
        bool pixels_top_to_bottom);
    bool importSrgbRgba8Rect(
        const std::uint8_t* pixels,
        int width,
        int height,
        bool pixels_top_to_bottom,
        RasterIntRect rect);
    bool importSrgbRgba8Subrect(
        const std::uint8_t* pixels,
        int source_width,
        int source_height,
        bool pixels_top_to_bottom,
        RasterIntRect dest_rect);
    bool exportSrgbRgba8(std::vector<std::uint8_t>* out_pixels) const;
    bool exportSrgbRgba8Rect(
        RasterIntRect rect,
        std::vector<std::uint8_t>* out_pixels) const;
    bool exportTileSrgbRgba8(
        RasterTileCoord coord,
        std::vector<std::uint8_t>* out_pixels) const;
    bool copyRectToFramebuffer(
        RasterIntRect source_rect,
        Framebuffer& target,
        RasterIntRect target_rect) const;
    bool copyFramebufferRectToTiles(
        const Framebuffer& source,
        RasterIntRect source_rect,
        RasterIntRect dest_rect);
    bool copyTileToFramebuffer(
        RasterTileCoord coord,
        Framebuffer& target) const;
    bool restoreTileFromFramebuffer(
        RasterTileCoord coord,
        const Framebuffer* source);
    bool restoreTileSrgbRgba8(
        RasterTileCoord coord,
        const std::uint8_t* pixels,
        int width,
        int height,
        bool pixels_top_to_bottom);
    bool importTileSrgbRgba8(
        RasterTileCoord coord,
        const std::uint8_t* pixels,
        int width,
        int height,
        bool pixels_top_to_bottom);

    void backupAndReleaseGpuResourcesForPlatformBackup();
    bool recreateGpuResourcesForContextRestore();

private:
    std::uint64_t m_instance_id = 0u;
    int m_width = 0;
    int m_height = 0;
    std::uint64_t m_revision = 0u;
    std::uint64_t m_tile_coord_hash = 0u;
    std::vector<RasterTileRuntime> m_tiles;

    bool createTileFramebuffer(RasterTileRuntime& tile);
    void markTileModified(RasterTileRuntime& tile, RasterIntRect dirty_rect);
    void rebuildTileCoordHash();
};

} // namespace AnimationAPP
