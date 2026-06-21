#pragma once

#include "gpu/framebuffer.h"
#include "rendering/raster/raster_tile.h"
#include "rendering/raster/tiled_raster_runtime.h"

#include <vector>

namespace AnimationAPP {

struct PaintStrokeTileChange {
    RasterTileCoord coord;
    RasterIntRect bounds;
    bool before_present = false;
    bool after_present = false;
    Framebuffer before_framebuffer;
    Framebuffer after_framebuffer;
};

class StrokeTileHistory {
public:
    void setCanonicalRuntime(TiledRasterRuntime* runtime) { m_canonicalRuntime = runtime; }
    void setLayerSize(int layer_width, int layer_height);

    void beginStroke();
    bool recordBefore(RasterTileCoord coord);
    bool recordAfter(RasterTileCoord coord);
    bool finalize();

    std::vector<PaintStrokeTileChange> consumeCommitted();
    void clearCommitted();
    const std::vector<PaintStrokeTileChange>& committed() const { return m_committed; }
    std::vector<PaintStrokeTileChange>& committed() { return m_committed; }

    void returnFbos(std::vector<PaintStrokeTileChange>& changes);

private:
    PaintStrokeTileChange* findChange(RasterTileCoord coord);
    bool snapshotTile(RasterTileCoord coord, Framebuffer* target);

    Framebuffer checkoutFbo(int width, int height);

    TiledRasterRuntime* m_canonicalRuntime = nullptr;
    int m_layerWidth = 0;
    int m_layerHeight = 0;
    std::vector<PaintStrokeTileChange> m_active;
    std::vector<PaintStrokeTileChange> m_committed;
    std::vector<Framebuffer> m_fboPool;
};

} // namespace AnimationAPP
