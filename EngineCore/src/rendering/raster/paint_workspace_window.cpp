#include "rendering/raster/paint_workspace_window.h"

#include "brush_engine/stamp_extents.h"
#include "common/brush_settings_utils.h"
#include "common/log.h"
#include "gpu/gl_helpers.h"
#include "rendering/render_debug.h"
#include "rendering/raster/stroke_tile_history.h"

#include <cmath>

namespace AnimationAPP {

void PaintWorkspaceWindow::bind(
    RasterPaintTargets* targets,
    TiledRasterRuntime* canonical,
    const RebuildCallback& rebuild_callback) {
    m_targets = targets;
    m_canonical = canonical;
    m_rebuildCallback = rebuild_callback;
}

void PaintWorkspaceWindow::setLayerSize(int layer_width, int layer_height) {
    m_layerWidth = layer_width;
    m_layerHeight = layer_height;
}

void PaintWorkspaceWindow::setBounded(bool enabled) {
    m_usesBoundedWorkspace = enabled;
    if (!enabled) {
        m_workspaceRect = RasterIntRect{};
    }
}

void PaintWorkspaceWindow::reset() {
    m_targetWidth = 0;
    m_targetHeight = 0;
    m_layerWidth = 0;
    m_layerHeight = 0;
    m_usesBoundedWorkspace = false;
    m_workspaceRect = RasterIntRect{};
}

bool PaintWorkspaceWindow::ensureForWriteRect(
    RasterIntRect write_rect,
    const BrushSettings& settings,
    bool samples_layer_color) {
    if (!m_usesBoundedWorkspace) {
        return true;
    }
    const RasterIntRect workspace_rect =
        workspaceRectForWriteRect(write_rect, settings, samples_layer_color);
    if (raster_rect_empty(workspace_rect)) {
        return false;
    }
    const bool existing_workspace_can_carry =
        m_targets &&
        m_targets->clean_source &&
        m_targets->clean_source->isValid() &&
        rect_contains(m_workspaceRect, workspace_rect);
        ENGINE_LOG(
            "[brush.ws] PaintWorkspaceWindow::ensureForWriteRect write=(%d,%d %dx%d) workspace_rect=(%d,%d %dx%d) current_rect=(%d,%d %dx%d) contained=%d",
            write_rect.x,
            write_rect.y,
            write_rect.width,
            write_rect.height,
            workspace_rect.x,
            workspace_rect.y,
            workspace_rect.width,
            workspace_rect.height,
            m_workspaceRect.x,
            m_workspaceRect.y,
            m_workspaceRect.width,
            m_workspaceRect.height,
            existing_workspace_can_carry ? 1 : 0);
    if (existing_workspace_can_carry) {
        return true;
    }
    return rebuild(workspace_rect);
}

bool PaintWorkspaceWindow::rebuild(RasterIntRect workspace_rect) {
    if (!m_canonical || !m_canonical->isInitialized() || !m_targets) {
        return false;
    }
    workspace_rect = raster_rect_intersection(
        workspace_rect,
        raster_layer_bounds(m_layerWidth, m_layerHeight));
    if (raster_rect_empty(workspace_rect)) {
        return false;
    }
        ENGINE_LOG(
            "[brush.ws] PaintWorkspaceWindow::rebuild requested=(%d,%d %dx%d) previous_rect=(%d,%d %dx%d) previous_targets_size=%dx%d",
            workspace_rect.x,
            workspace_rect.y,
            workspace_rect.width,
            workspace_rect.height,
            m_workspaceRect.x,
            m_workspaceRect.y,
            m_workspaceRect.width,
            m_workspaceRect.height,
            m_targets ? m_targets->width : 0,
            m_targets ? m_targets->height : 0);

    m_targets->shutdown();
    if (!m_targets->initialize(workspace_rect.width, workspace_rect.height)) {
        return false;
    }

    m_targetWidth = workspace_rect.width;
    m_targetHeight = workspace_rect.height;
    m_workspaceRect = workspace_rect;

    if (m_rebuildCallback && !m_rebuildCallback()) {
        return false;
    }
    return copyCanonicalToWorkspace();
}

bool PaintWorkspaceWindow::copyCanonicalToWorkspace() {
    if (!m_canonical ||
        !m_canonical->isInitialized() ||
        !m_targets ||
        !m_targets->clean_source ||
        !m_targets->work_dest ||
        !m_targets->clean_source->isValid() ||
        !m_targets->work_dest->isValid() ||
        raster_rect_empty(m_workspaceRect)) {
        return false;
    }

    GlHelpers::clearFramebuffer(*m_targets->clean_source, 0.0f, 0.0f, 0.0f, 0.0f);
    GlHelpers::clearFramebuffer(*m_targets->work_dest, 0.0f, 0.0f, 0.0f, 0.0f);
    const RasterIntRect local_rect{0, 0, m_workspaceRect.width, m_workspaceRect.height};
    if (!m_canonical->copyRectToFramebuffer(
            m_workspaceRect,
            *m_targets->clean_source,
            local_rect)) {
        return false;
    }
    GlHelpers::blitFramebufferColor(
        *m_targets->clean_source,
        0, 0, m_workspaceRect.width, m_workspaceRect.height,
        *m_targets->work_dest,
        0, 0, m_workspaceRect.width, m_workspaceRect.height,
        GL_NEAREST);
    return true;
}

bool PaintWorkspaceWindow::flushDirtyRect(
    RasterIntRect dirty_rect,
    StrokeTileHistory* history,
    PaintLayerUpdateResult* result) {
    if (!m_usesBoundedWorkspace) {
        return true;
    }
    if (!m_canonical || !m_targets || !m_targets->work_dest || !m_targets->work_dest->isValid()) {
        return false;
    }

    dirty_rect = raster_rect_intersection(
        dirty_rect,
        raster_layer_bounds(m_layerWidth, m_layerHeight));
    dirty_rect = raster_rect_intersection(dirty_rect, m_workspaceRect);
    if (raster_rect_empty(dirty_rect)) {
        return true;
    }

    const RasterIntRect local_dirty{
        dirty_rect.x - m_workspaceRect.x,
        dirty_rect.y - m_workspaceRect.y,
        dirty_rect.width,
        dirty_rect.height,
    };
    const std::vector<RasterTileCoord> changed_tiles =
        raster_tiles_for_rect(dirty_rect, m_layerWidth, m_layerHeight);
    if (history) {
        for (RasterTileCoord coord : changed_tiles) {
            if (!history->recordBefore(coord)) {
                return false;
            }
        }
    }
    if (!m_canonical->copyFramebufferRectToTiles(
            *m_targets->work_dest,
            local_dirty,
            dirty_rect)) {
        return false;
    }
    if (result) {
        result->dirty_rect = dirty_rect;
        result->changed_tiles = changed_tiles;
    }
    return true;
}

bool PaintWorkspaceWindow::refreshFromCanonical() {
    if (!m_usesBoundedWorkspace) {
        return true;
    }
    if (!m_canonical || !m_canonical->isInitialized()) {
        return false;
    }
    if (raster_rect_empty(m_workspaceRect)) {
        return true;
    }
    if (m_targets &&
        m_targets->clean_source &&
        m_targets->clean_source->isValid() &&
        m_targets->work_dest &&
        m_targets->work_dest->isValid() &&
        m_targets->width == m_workspaceRect.width &&
        m_targets->height == m_workspaceRect.height) {
        // Workspace targets already match the canonical window. Skip the
        // full FBO teardown/recreate and just refresh the pixel data, so
        // hydrate-on-pointer-event does not destroy 5 FBOs per event.
        return copyCanonicalToWorkspace();
    }
    return rebuild(m_workspaceRect);
}

glm::vec2 PaintWorkspaceWindow::instanceTranslation() const {
    if (!m_usesBoundedWorkspace) {
        return glm::vec2(0.0f);
    }
    return glm::vec2(
        static_cast<float>(m_workspaceRect.x),
        static_cast<float>(m_workspaceRect.y));
}

RasterIntRect PaintWorkspaceWindow::inflateForSourceSampling(
    RasterIntRect write_rect,
    const BrushSettings& settings) const {
    if (!brush_samples_layer_color(settings)) {
        return write_rect;
    }
    return inflate_rect(
        write_rect,
        static_cast<int>(std::ceil(stamp_source_padding_px(
            settings,
            nullptr,
            settings.size.baseValue))));
}

RasterIntRect PaintWorkspaceWindow::workspaceRectForWriteRect(
    RasterIntRect write_rect,
    const BrushSettings& settings,
    bool samples_layer_color) const {
    RasterIntRect read_rect = samples_layer_color
        ? inflateForSourceSampling(write_rect, settings)
        : write_rect;
    return align_rect_to_tiles(read_rect, m_layerWidth, m_layerHeight);
}

} // namespace AnimationAPP
