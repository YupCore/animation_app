#include "rendering/raster/stroke_tile_history.h"

#include "rendering/render_target_desc.h"

#include <utility>

namespace AnimationAPP {

void StrokeTileHistory::setLayerSize(int layer_width, int layer_height) {
    m_layerWidth = layer_width;
    m_layerHeight = layer_height;
}

void StrokeTileHistory::beginStroke() {
    m_active.clear();
    m_committed.clear();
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

bool StrokeTileHistory::snapshotTile(RasterTileCoord coord, Framebuffer* target) const {
    if (!target || !m_canonicalRuntime || !m_canonicalRuntime->isInitialized()) {
        return false;
    }
    const RasterIntRect bounds =
        raster_tile_bounds(coord, m_layerWidth, m_layerHeight);
    if (raster_rect_empty(bounds)) {
        return false;
    }
    if (!target->create(
            "BrushStrokeUndoTile",
            make_linear_canvas_desc(bounds.width, bounds.height))) {
        return false;
    }
    return m_canonicalRuntime->copyTileToFramebuffer(coord, *target);
}

} // namespace AnimationAPP
