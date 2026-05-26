#pragma once

#include "rendering/gl/framebuffer.h"
#include "rendering/raster_tile.h"

#include <cstdint>
#include <vector>

namespace AnimationAPP {

struct RasterTileRuntime {
    RasterTileCoord coord;
    Framebuffer framebuffer;
    std::vector<std::uint8_t> backup_rgba8;
};

class TiledRasterRuntime {
public:
    TiledRasterRuntime() = default;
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
    const std::vector<RasterTileRuntime>& tiles() const { return m_tiles; }
    std::size_t tileCount() const { return m_tiles.size(); }

    const RasterTileRuntime* findTile(RasterTileCoord coord) const;
    RasterTileRuntime* findTile(RasterTileCoord coord);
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

    void backupAndReleaseGpuResourcesForContextLoss();
    bool recreateGpuResourcesForContextRestore();

private:
    int m_width = 0;
    int m_height = 0;
    std::vector<RasterTileRuntime> m_tiles;

    bool createTileFramebuffer(RasterTileRuntime& tile);
};

} // namespace AnimationAPP
