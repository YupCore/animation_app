#include "rendering/raster/stroke_tile_history.h"

#include "rendering/render_target_desc.h"

#include <utility>

namespace AnimationAPP {

void StrokeTileHistory::setLayerSize(int layer_width, int layer_height) {
    m_layerWidth = layer_width;
    m_layerHeight = layer_height;
}

void StrokeTileHistory::beginStroke() {
    returnFbos(m_active);
    returnFbos(m_committed);
    m_active.clear();
    m_committed.clear();

    constexpr int kTileSize = 256;
    if (m_layerWidth > 0 && m_layerHeight > 0) {
        const int tilesX = (m_layerWidth + kTileSize - 1) / kTileSize;
        const int tilesY = (m_layerHeight + kTileSize - 1) / kTileSize;
        const int maxTiles = tilesX * tilesY;
        const int fboCount = maxTiles * 2;
        constexpr size_t kMaxPoolSize = 256;
        const int toAllocate = std::min(fboCount, static_cast<int>(kMaxPoolSize - m_fboPool.size()));
        for (int i = 0; i < toAllocate; ++i) {
            Framebuffer fbo;
            if (fbo.create("BrushStrokeUndoTile", make_linear_canvas_desc(kTileSize, kTileSize))) {
                m_fboPool.push_back(std::move(fbo));
            }
        }
    }
}

bool StrokeTileHistory::recordBefore(RasterTileCoord coord) {
    if (!m_canonicalRuntime || !m_canonicalRuntime->isInitialized()) {
        return true;
    }
    if (findChange(coord)) {
        return true;
    }

    PaintStrokeTileChange change;
    change.coord = coord;
    change.bounds = raster_tile_bounds(coord, m_layerWidth, m_layerHeight);
    if (raster_rect_empty(change.bounds)) {
        return true;
    }
    change.before_present = m_canonicalRuntime->findTile(coord) != nullptr;
    if (change.before_present && !snapshotTile(coord, &change.before_framebuffer)) {
        return false;
    }
    m_active.push_back(std::move(change));
    return true;
}

bool StrokeTileHistory::recordAfter(RasterTileCoord coord) {
    if (!m_canonicalRuntime || !m_canonicalRuntime->isInitialized()) {
        return true;
    }

    PaintStrokeTileChange* change = findChange(coord);
    if (!change) {
        if (!recordBefore(coord)) {
            return false;
        }
        change = findChange(coord);
        if (!change) {
            return false;
        }
    }

    change->after_present = m_canonicalRuntime->findTile(coord) != nullptr;
    if (change->after_present && !snapshotTile(coord, &change->after_framebuffer)) {
        return false;
    }
    return true;
}

bool StrokeTileHistory::finalize() {
    returnFbos(m_committed);
    m_committed.clear();
    for (PaintStrokeTileChange& change : m_active) {
        if (!recordAfter(change.coord)) {
            m_committed.clear();
            m_active.clear();
            return false;
        }
        if (!change.before_present && !change.after_present) {
            continue;
        }
        m_committed.push_back(std::move(change));
    }
    m_active.clear();
    return true;
}

std::vector<PaintStrokeTileChange> StrokeTileHistory::consumeCommitted() {
    std::vector<PaintStrokeTileChange> changes = std::move(m_committed);
    m_committed.clear();
    return changes;
}

void StrokeTileHistory::clearCommitted() {
    returnFbos(m_committed);
    m_committed.clear();
}

PaintStrokeTileChange* StrokeTileHistory::findChange(RasterTileCoord coord) {
    for (PaintStrokeTileChange& change : m_active) {
        if (change.coord == coord) {
            return &change;
        }
    }
    return nullptr;
}

bool StrokeTileHistory::snapshotTile(RasterTileCoord coord, Framebuffer* target) {
    if (!target || !m_canonicalRuntime || !m_canonicalRuntime->isInitialized()) {
        return false;
    }
    const RasterIntRect bounds =
        raster_tile_bounds(coord, m_layerWidth, m_layerHeight);
    if (raster_rect_empty(bounds)) {
        return false;
    }
    Framebuffer pooled = checkoutFbo(bounds.width, bounds.height);
    if (pooled.isValid()) {
        *target = std::move(pooled);
    } else {
        if (!target->create(
                "BrushStrokeUndoTile",
                make_linear_canvas_desc(bounds.width, bounds.height))) {
            return false;
        }
    }
    return m_canonicalRuntime->copyTileToFramebuffer(coord, *target);
}

Framebuffer StrokeTileHistory::checkoutFbo(int width, int height) {
    for (size_t i = 0; i < m_fboPool.size(); ++i) {
        if (m_fboPool[i].isValid() &&
            m_fboPool[i].getWidth() == width &&
            m_fboPool[i].getHeight() == height) {
            Framebuffer result = std::move(m_fboPool[i]);
            m_fboPool[i] = std::move(m_fboPool.back());
            m_fboPool.pop_back();
            return result;
        }
    }
    return Framebuffer();
}

void StrokeTileHistory::returnFbos(std::vector<PaintStrokeTileChange>& changes) {
    constexpr size_t kMaxPoolSize = 256;
    for (PaintStrokeTileChange& change : changes) {
        if (m_fboPool.size() >= kMaxPoolSize) {
            break;
        }
        if (change.before_framebuffer.isValid()) {
            m_fboPool.push_back(std::move(change.before_framebuffer));
        }
        if (m_fboPool.size() >= kMaxPoolSize) {
            break;
        }
        if (change.after_framebuffer.isValid()) {
            m_fboPool.push_back(std::move(change.after_framebuffer));
        }
    }
}

} // namespace AnimationAPP
