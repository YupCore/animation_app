#pragma once

#include "brush_engine/brush.h"
#include "rendering/raster/raster_paint_targets.h"
#include "rendering/raster/raster_tile.h"
#include "rendering/raster/tiled_raster_runtime.h"

#include <functional>

namespace AnimationAPP {

class StrokeTileHistory;

struct PaintLayerUpdateResult {
    bool painted = false;
    bool stroke_active = false;
    RasterIntRect dirty_rect;
    std::vector<RasterTileCoord> changed_tiles;
};

class PaintWorkspaceWindow {
public:
    using RebuildCallback = std::function<bool()>;

    void bind(
        RasterPaintTargets* targets,
        TiledRasterRuntime* canonical,
        const RebuildCallback& rebuild_callback);
    void setCanonicalRuntime(TiledRasterRuntime* runtime) { m_canonical = runtime; }
    TiledRasterRuntime* canonicalRuntime() const { return m_canonical; }
    void setLayerSize(int layer_width, int layer_height);
    void setBounded(bool enabled);
    void reset();

    bool ensureForWriteRect(
        RasterIntRect write_rect,
        const BrushSettings& settings,
        bool samples_layer_color);
    bool rebuild(RasterIntRect workspace_rect);
    bool copyCanonicalToWorkspace();
    bool flushDirtyRect(
        RasterIntRect dirty_rect,
        StrokeTileHistory* history,
        PaintLayerUpdateResult* result);
    bool refreshFromCanonical();

    glm::vec2 instanceTranslation() const;
    int targetWidth() const { return m_targetWidth; }
    int targetHeight() const { return m_targetHeight; }
    int layerWidth() const { return m_layerWidth; }
    int layerHeight() const { return m_layerHeight; }
    bool usesBoundedWorkspace() const { return m_usesBoundedWorkspace; }
    RasterIntRect workspaceRect() const { return m_workspaceRect; }

private:
    RasterIntRect inflateForSourceSampling(
        RasterIntRect write_rect,
        const BrushSettings& settings) const;
    RasterIntRect workspaceRectForWriteRect(
        RasterIntRect write_rect,
        const BrushSettings& settings,
        bool samples_layer_color) const;

    TiledRasterRuntime* m_canonical = nullptr;
    RasterPaintTargets* m_targets = nullptr;
    RebuildCallback m_rebuildCallback;
    int m_targetWidth = 0;
    int m_targetHeight = 0;
    int m_layerWidth = 0;
    int m_layerHeight = 0;
    bool m_usesBoundedWorkspace = false;
    RasterIntRect m_workspaceRect;
};

} // namespace AnimationAPP
