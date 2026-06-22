#include "rendering/raster/stroke_tile_history.h"

#include "common/log.h"

#include "rendering/render_target_desc.h"

#include <chrono>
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
    // Pool grows lazily via snapshotTile() / checkoutFbo(). Snapshot FBOs
    // are moved out of the pool into the undo entry at commit time and only
    // return to the pool after the stroke is consumed/undone, so eager
    // pre-allocation here would refill the entire layer's worth of FBOs at
    // the start of every stroke and stall pointer dispatch.
}

bool StrokeTileHistory::recordBefore(RasterTileCoord coord) {
    const auto t0 = std::chrono::steady_clock::now();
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
    const auto t_before_present_set = std::chrono::steady_clock::now();
    if (change.before_present && !snapshotTile(coord, &change.before_framebuffer)) {
        return false;
    }
    m_active.push_back(std::move(change));
    return true;
}

bool StrokeTileHistory::recordAfter(RasterTileCoord coord) {
    const auto t0 = std::chrono::steady_clock::now();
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
    const auto t_before_snapshot = std::chrono::steady_clock::now();
    if (change->after_present && !snapshotTile(coord, &change->after_framebuffer)) {
        return false;
    }
    return true;
}

bool StrokeTileHistory::finalize() {
    const auto t0 = std::chrono::steady_clock::now();
    returnFbos(m_committed);
    m_committed.clear();
    int per_record_calls = 0;
    for (PaintStrokeTileChange& change : m_active) {
        if (!recordAfter(change.coord)) {
            m_committed.clear();
            m_active.clear();
            return false;
        }
        ++per_record_calls;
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
    const auto t0 = std::chrono::steady_clock::now();
    if (!target || !m_canonicalRuntime || !m_canonicalRuntime->isInitialized()) {
        return false;
    }
    const RasterIntRect bounds =
        raster_tile_bounds(coord, m_layerWidth, m_layerHeight);
    if (raster_rect_empty(bounds)) {
        return false;
    }
    bool allocated_new = false;
    Framebuffer pooled = checkoutFbo(bounds.width, bounds.height);
    if (pooled.isValid()) {
        *target = std::move(pooled);
    } else {
        allocated_new = true;
        if (!target->create(
                "BrushStrokeUndoTile",
                make_linear_canvas_desc(bounds.width, bounds.height))) {
            return false;
        }
    }
    const bool copy_ok = m_canonicalRuntime->copyTileToFramebuffer(coord, *target);
    return copy_ok;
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
