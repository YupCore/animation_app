#include "project/renderer_project_session.h"

#include "common/utilities.h"
#include "rendering/render_debug.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>

namespace AnimationAPP
{

namespace {

std::string normalize_path(std::filesystem::path path) {
    std::string normalized = path.string();
    std::replace(normalized.begin(), normalized.end(), '\\', '/');
    return normalized;
}

std::string make_payload_session_identity() {
    static std::atomic<std::uint64_t> counter{1u};
    const auto now_ns = static_cast<std::uint64_t>(
        std::chrono::system_clock::now().time_since_epoch().count());
    return std::to_string(now_ns) + "_" + std::to_string(counter.fetch_add(1u));
}

std::string payload_sessions_root_path() {
    std::string root = Utilities::getPrefDir("sessions/");
    if (!root.empty()) {
        return root;
    }
    return normalize_path(
        std::filesystem::path(Utilities::getTempPath()) /
        "AnimationAPP" /
        "sessions");
}

RasterPayloadManifest make_payload_manifest(
    DrawingId drawing_id,
    std::uint32_t width,
    std::uint32_t height) {
    return RasterPayloadManifest{
        drawing_id,
        width,
        height,
        static_cast<std::uint32_t>(kRasterTileSize),
        width == 0u ? 0u
            : (width + static_cast<std::uint32_t>(kRasterTileSize) - 1u) /
                static_cast<std::uint32_t>(kRasterTileSize),
        height == 0u ? 0u
            : (height + static_cast<std::uint32_t>(kRasterTileSize) - 1u) /
                static_cast<std::uint32_t>(kRasterTileSize),
        0u,
    };
}

std::vector<RasterTileCoord> unique_tile_coords(const std::vector<RasterTileCoord>& coords) {
    std::vector<RasterTileCoord> unique = coords;
    std::sort(
        unique.begin(),
        unique.end(),
        [](RasterTileCoord left, RasterTileCoord right) {
            if (left.y != right.y) {
                return left.y < right.y;
            }
            return left.x < right.x;
        });
    unique.erase(
        std::unique(
            unique.begin(),
            unique.end(),
            [](RasterTileCoord left, RasterTileCoord right) {
                return left == right;
            }),
        unique.end());
    return unique;
}

std::vector<RasterTileCoord> dirty_rect_tiles(
    const RasterIntRect& rect,
    std::uint32_t width,
    std::uint32_t height) {
    if (raster_rect_empty(rect) || width == 0u || height == 0u) {
        return {};
    }
    return raster_tiles_for_rect(
        rect,
        static_cast<int>(width),
        static_cast<int>(height));
}

bool find_payload_dimensions(
    const ProjectDocument& document,
    DrawingId drawing_id,
    std::uint32_t* out_width,
    std::uint32_t* out_height) {
    if (drawing_id == kInvalidDrawingId || !out_width || !out_height) {
        return false;
    }
    for (const RasterPayloadDescriptor& descriptor : document.raster_payloads) {
        if (descriptor.drawing_id != drawing_id) {
            continue;
        }
        *out_width = descriptor.width;
        *out_height = descriptor.height;
        return descriptor.width > 0u && descriptor.height > 0u;
    }
    return false;
}

RasterIntRect expanded_layer_rect(
    RasterIntRect rect,
    std::uint32_t layer_width,
    std::uint32_t layer_height,
    int padding) {
    rect = raster_rect_intersection(
        rect,
        RasterIntRect{
            0,
            0,
            static_cast<int>(layer_width),
            static_cast<int>(layer_height),
        });
    if (raster_rect_empty(rect)) {
        return rect;
    }
    return raster_rect_intersection(
        RasterIntRect{
            rect.x - padding,
            rect.y - padding,
            rect.width + padding * 2,
            rect.height + padding * 2,
        },
        RasterIntRect{
            0,
            0,
            static_cast<int>(layer_width),
            static_cast<int>(layer_height),
        });
}

void log_payload_write_diagnostics(
    const RasterPayloadStore& store,
    DrawingId drawing_id) {
    if (!render_debug_enabled()) {
        return;
    }
    const RasterPayloadStorageDiagnostics* diagnostics =
        store.lastWriteDiagnostics();
    if (!diagnostics || diagnostics->drawing_id != drawing_id) {
        return;
    }
    ENGINE_LOG(
        "[payload.store] drawing=%llu tiles=%u empty=%u solid=%u raw=%u lz4=%u dirty=%u bytes_before=%llu bytes_preconditioned=%llu bytes_compressed=%llu",
        static_cast<unsigned long long>(diagnostics->drawing_id),
        diagnostics->payload_tile_count,
        diagnostics->empty_tile_count,
        diagnostics->solid_tile_count,
        diagnostics->raw_tile_count,
        diagnostics->lz4_tile_count,
        diagnostics->dirty_tiles_written,
        static_cast<unsigned long long>(diagnostics->bytes_before_shuffle),
        static_cast<unsigned long long>(diagnostics->bytes_after_preconditioning),
        static_cast<unsigned long long>(diagnostics->bytes_after_compression));
}

} // namespace

RendererProjectSession::~RendererProjectSession()
{
    shutdown();
}

bool RendererProjectSession::prepareFreshPayloadSessionStore(
    RasterPayloadStore* out_store,
    std::string* out_session_identity) const
{
    if (!out_store || !out_session_identity) {
        return false;
    }

    const std::string session_identity = make_payload_session_identity();
    const std::filesystem::path root_path =
        std::filesystem::path(payload_sessions_root_path()) /
        ("session_" + session_identity) /
        "payloads";

    RasterPayloadStore store(normalize_path(root_path));
    if (!store.ensureRootExists()) {
        return false;
    }

    *out_store = std::move(store);
    *out_session_identity = session_identity;
    return true;
}

bool RendererProjectSession::ensurePayloadSessionStore()
{
    if (!m_payloadSessionIdentity.empty() &&
        !m_payloadSessionStore.rootPath().empty() &&
        m_payloadSessionStore.ensureRootExists()) {
        return true;
    }

    RasterPayloadStore new_store;
    std::string new_identity;
    if (!prepareFreshPayloadSessionStore(&new_store, &new_identity)) {
        return false;
    }

    m_payloadSessionStore = std::move(new_store);
    m_payloadSessionIdentity = std::move(new_identity);
    return true;
}

void RendererProjectSession::clearPayloadSessionStore()
{
    (void)m_payloadSessionStore.clear();
    m_payloadSessionStore.setRootPath({});
    m_payloadSessionIdentity.clear();
}

bool RendererProjectSession::syncRuntimePayloadToSessionStore(
    DrawingId drawing_id,
    std::uint32_t width,
    std::uint32_t height) {
    if (!m_hasActiveProject ||
        drawing_id == kInvalidDrawingId ||
        width == 0u ||
        height == 0u ||
        !ensurePayloadSessionStore() ||
        !m_rasterLayerRuntimes.ensurePayloadRuntime(drawing_id, width, height)) {
        return false;
    }

    RasterLayerRuntimeState* runtime =
        m_rasterLayerRuntimes.findByDrawingId(drawing_id);
    if (!runtime) {
        return false;
    }
    const RasterPayloadManifest manifest = make_payload_manifest(drawing_id, width, height);
    std::vector<RasterTileLinearRgba16Payload> runtime_tiles;
    if (!runtime->tiled_runtime ||
        !runtime->tiled_runtime->exportTilesLinearRgba16(
            runtime->tiled_runtime->exportTileCoords(),
            /*pixels_top_to_bottom=*/true,
            &runtime_tiles)) {
        return false;
    }
    std::vector<RasterPayloadTilePixels> tiles;
    tiles.reserve(runtime_tiles.size());
    for (RasterTileLinearRgba16Payload& runtime_tile : runtime_tiles) {
        tiles.push_back(RasterPayloadTilePixels{
            runtime_tile.coord,
            runtime_tile.width,
            runtime_tile.height,
            std::move(runtime_tile.pixels),
        });
    }
    const bool wrote =
        m_payloadSessionStore.writePayloadTiles(drawing_id, manifest, tiles);
    if (wrote) {
        runtime->has_cold_store_backing = true;
        runtime->payload_fully_hydrated = true;
        runtime->workspace_dirty = false;
        runtime->workspace_pending_flush = false;
        runtime->last_dirty_rect = RasterIntRect{};
        log_payload_write_diagnostics(m_payloadSessionStore, drawing_id);
    }
    return wrote;
}

bool RendererProjectSession::syncRuntimePayloadTilesToSessionStore(
    DrawingId drawing_id,
    std::uint32_t width,
    std::uint32_t height,
    const std::vector<RasterTileCoord> &changed_tiles) {
    if (!m_hasActiveProject ||
        drawing_id == kInvalidDrawingId ||
        width == 0u ||
        height == 0u ||
        !ensurePayloadSessionStore() ||
        !m_rasterLayerRuntimes.ensurePayloadRuntime(drawing_id, width, height)) {
        return false;
    }

    RasterLayerRuntimeState* runtime =
        m_rasterLayerRuntimes.findByDrawingId(drawing_id);
    if (!runtime) {
        return false;
    }
    const RasterPayloadManifest manifest = make_payload_manifest(drawing_id, width, height);
    const std::vector<RasterTileCoord> unique_tiles = unique_tile_coords(changed_tiles);
    if (unique_tiles.empty()) {
        return m_payloadSessionStore.writePayloadTiles(drawing_id, manifest, {});
    }
    std::vector<RasterTileLinearRgba16Payload> runtime_tiles;
    if (!runtime->tiled_runtime ||
        !runtime->tiled_runtime->exportTilesLinearRgba16(
            unique_tiles,
            /*pixels_top_to_bottom=*/true,
            &runtime_tiles)) {
        return false;
    }
    std::vector<RasterPayloadTilePixels> tiles;
    tiles.reserve(runtime_tiles.size());
    for (RasterTileLinearRgba16Payload& runtime_tile : runtime_tiles) {
        tiles.push_back(RasterPayloadTilePixels{
            runtime_tile.coord,
            runtime_tile.width,
            runtime_tile.height,
            std::move(runtime_tile.pixels),
        });
    }
    const bool wrote =
        m_payloadSessionStore.patchPayloadTiles(drawing_id, manifest, tiles);
    if (wrote) {
        runtime->has_cold_store_backing = true;
        runtime->payload_fully_hydrated = true;
        runtime->workspace_dirty = false;
        runtime->workspace_pending_flush = false;
        runtime->last_dirty_rect = RasterIntRect{};
        log_payload_write_diagnostics(m_payloadSessionStore, drawing_id);
    }
    return wrote;
}

bool RendererProjectSession::ensureRuntimePayloadHydratedFromSessionStore(
    DrawingId drawing_id,
    std::uint32_t width,
    std::uint32_t height) {
    if (drawing_id == kInvalidDrawingId ||
        width == 0u ||
        height == 0u ||
        !m_rasterLayerRuntimes.ensurePayloadRuntime(drawing_id, width, height)) {
        return false;
    }

    RasterLayerRuntimeState* runtime =
        m_rasterLayerRuntimes.findByDrawingId(drawing_id);
    if (!runtime) {
        return false;
    }
    if (!runtime->has_cold_store_backing || runtime->payload_fully_hydrated) {
        return true;
    }

    RasterPayloadManifest manifest;
    std::vector<RasterPayloadTilePixels> tiles;
    if (!m_payloadSessionStore.readPayloadTiles(drawing_id, &manifest, &tiles) ||
        manifest.width != width ||
        manifest.height != height) {
        return false;
    }
    if (runtime->tiled_runtime) {
        runtime->tiled_runtime->clear();
    }
    if (!runtime->tiled_runtime ||
        !runtime->tiled_runtime->importTilesLinearRgba16(
            [&tiles]() {
                std::vector<RasterTileLinearRgba16Payload> runtime_tiles;
                runtime_tiles.reserve(tiles.size());
                for (const RasterPayloadTilePixels& tile : tiles) {
                    runtime_tiles.push_back(RasterTileLinearRgba16Payload{
                        tile.coord,
                        tile.width,
                        tile.height,
                        tile.pixels_top_to_bottom,
                    });
                }
                return runtime_tiles;
            }(),
            /*pixels_top_to_bottom=*/true)) {
        return false;
    }
    runtime->payload_fully_hydrated = true;
    return true;
}

bool RendererProjectSession::ensureRuntimePayloadRectHydratedFromSessionStore(
    DrawingId drawing_id,
    std::uint32_t width,
    std::uint32_t height,
    RasterIntRect layer_rect) {
    if (drawing_id == kInvalidDrawingId ||
        width == 0u ||
        height == 0u ||
        !m_rasterLayerRuntimes.ensurePayloadRuntime(drawing_id, width, height)) {
        return false;
    }

    RasterLayerRuntimeState* runtime =
        m_rasterLayerRuntimes.findByDrawingId(drawing_id);
    if (!runtime) {
        return false;
    }
    if (!runtime->has_cold_store_backing) {
        return true;
    }
    layer_rect = raster_rect_intersection(
        layer_rect,
        RasterIntRect{
            0,
            0,
            static_cast<int>(width),
            static_cast<int>(height),
        });
    if (raster_rect_empty(layer_rect)) {
        return true;
    }

    RasterPayloadManifest manifest;
    std::vector<RasterPayloadTilePixels> tiles;
    if (!m_payloadSessionStore.readPayloadTileRect(
            drawing_id,
            layer_rect,
            &manifest,
            &tiles) ||
        manifest.width != width ||
        manifest.height != height) {
        return false;
    }

    std::vector<RasterTileLinearRgba16Payload> runtime_tiles;
    runtime_tiles.reserve(tiles.size());
    for (const RasterPayloadTilePixels& tile : tiles) {
        if (runtime->tiled_runtime && runtime->tiled_runtime->findTile(tile.coord)) {
            continue;
        }
        runtime_tiles.push_back(RasterTileLinearRgba16Payload{
            tile.coord,
            tile.width,
            tile.height,
            tile.pixels_top_to_bottom,
        });
    }
    if (runtime_tiles.empty()) {
        return true;
    }
    return runtime->tiled_runtime &&
        runtime->tiled_runtime->importTilesLinearRgba16(
            runtime_tiles,
            /*pixels_top_to_bottom=*/true);
}

bool RendererProjectSession::hydrateCompositionFramePayloads(
    std::uint32_t composition_id,
    FrameTime frame) {
    const Composition* composition =
        find_composition_by_id(m_projectDocument, composition_id);
    if (!composition) {
        return false;
    }
    for (const Layer& layer : composition->layers) {
        const RasterLayer* raster = raster_content(layer);
        if (!raster ||
            !layer.visible ||
            !layer.frame_range.contains(frame) ||
            raster->width == 0u ||
            raster->height == 0u) {
            continue;
        }
        DrawingId drawing_id = kInvalidDrawingId;
        if (!resolve_raster_drawing_for_frame(*raster, frame, &drawing_id) ||
            drawing_id == kInvalidDrawingId) {
            continue;
        }
        if (!ensureRuntimePayloadHydratedFromSessionStore(
                drawing_id,
                raster->width,
                raster->height)) {
            return false;
        }
    }
    return true;
}

bool RendererProjectSession::hydrateActiveWorkspacePayloadNeighborhood() {
    DrawingId drawing_id = kInvalidDrawingId;
    if (!resolve_active_raster_drawing_id(m_projectDocument, &drawing_id)) {
        return true;
    }
    RasterLayerRuntimeState* runtime =
        m_rasterLayerRuntimes.findByDrawingId(drawing_id);
    if (!runtime) {
        return false;
    }
    if (!runtime->has_cold_store_backing) {
        return true;
    }
    if (!runtime->paint_workspace ||
        !runtime->paint_workspace->usesBoundedWorkspace()) {
        return ensureRuntimePayloadHydratedFromSessionStore(
            drawing_id,
            runtime->width,
            runtime->height);
    }

    const RasterIntRect neighborhood = expanded_layer_rect(
        runtime->paint_workspace->getWorkspaceRect(),
        runtime->width,
        runtime->height,
        kRasterTileSize);
    if (!ensureRuntimePayloadRectHydratedFromSessionStore(
            drawing_id,
            runtime->width,
            runtime->height,
            neighborhood)) {
        return false;
    }
    return sync_paint_workspace_from_tiled_runtime(*runtime);
}

bool RendererProjectSession::hydrateThumbnailPayload(DrawingId drawing_id) {
    if (!m_hasActiveProject || drawing_id == kInvalidDrawingId) {
        return false;
    }
    std::uint32_t width = 0u;
    std::uint32_t height = 0u;
    if (!find_payload_dimensions(m_projectDocument, drawing_id, &width, &height)) {
        return false;
    }
    return ensureRuntimePayloadHydratedFromSessionStore(drawing_id, width, height);
}

void RendererProjectSession::primeRuntimePayloadResidencyFromSessionStore() {
    std::vector<RasterPayloadDescriptor> payloads;
    if (!collect_raster_payload_descriptors(m_projectDocument, &payloads)) {
        return;
    }
    for (const RasterPayloadDescriptor& payload : payloads) {
        RasterLayerRuntimeState* runtime =
            m_rasterLayerRuntimes.findByDrawingId(payload.drawing_id);
        if (!runtime) {
            continue;
        }
        runtime->has_cold_store_backing = m_payloadSessionStore.hasPayload(payload.drawing_id);
        runtime->payload_fully_hydrated = !runtime->has_cold_store_backing;
        if (!runtime->has_cold_store_backing) {
            continue;
        }
        RasterPayloadManifest manifest;
        if (m_payloadSessionStore.readPayloadManifest(payload.drawing_id, &manifest) &&
            manifest.width == payload.width &&
            manifest.height == payload.height &&
            manifest.tile_record_count == 0u) {
            runtime->payload_fully_hydrated = true;
        }
    }
}

bool RendererProjectSession::deleteRuntimePayloadFromSessionStore(
    DrawingId drawing_id) {
    const bool deleted =
        drawing_id != kInvalidDrawingId &&
        ensurePayloadSessionStore() &&
        m_payloadSessionStore.deletePayload(drawing_id);
    if (deleted) {
        if (RasterLayerRuntimeState* runtime =
                m_rasterLayerRuntimes.findByDrawingId(drawing_id)) {
            runtime->has_cold_store_backing = false;
            runtime->payload_fully_hydrated = true;
        }
    }
    return deleted;
}

bool RendererProjectSession::flushAndReleaseEditWorkspace(DrawingId drawing_id) {
    RasterLayerRuntimeState* runtime =
        m_rasterLayerRuntimes.findByDrawingId(drawing_id);
    if (!runtime || !runtime->paint_workspace) {
        return true;
    }
    if (!m_rasterLayerRuntimes.flushEditWorkspace(drawing_id)) {
        return false;
    }
    if (runtime->workspace_dirty || runtime->workspace_pending_flush) {
        const std::vector<RasterTileCoord> changed_tiles =
            dirty_rect_tiles(runtime->last_dirty_rect, runtime->width, runtime->height);
        const bool synced = changed_tiles.empty()
            ? syncRuntimePayloadToSessionStore(drawing_id, runtime->width, runtime->height)
            : syncRuntimePayloadTilesToSessionStore(
                  drawing_id,
                  runtime->width,
                  runtime->height,
                  changed_tiles);
        if (!synced) {
            return false;
        }
    }
    return m_rasterLayerRuntimes.releaseEditWorkspace(drawing_id);
}

bool RendererProjectSession::releaseInactiveEditWorkspaces() {
    DrawingId active_drawing_id = kInvalidDrawingId;
    (void)resolve_active_raster_drawing_id(m_projectDocument, &active_drawing_id);
    const RasterLayerRuntimeLookup lookup = m_rasterLayerRuntimes.lookup();
    if (!lookup.runtime_states) {
        return true;
    }
    std::vector<DrawingId> stale_drawings;
    stale_drawings.reserve(lookup.runtime_states->size());
    for (const RasterLayerRuntimeState& state : *lookup.runtime_states) {
        if (!state.paint_workspace || state.drawing_id == active_drawing_id) {
            continue;
        }
        stale_drawings.push_back(state.drawing_id);
    }
    for (DrawingId drawing_id : stale_drawings) {
        if (!flushAndReleaseEditWorkspace(drawing_id)) {
            return false;
        }
    }
    return true;
}

void RendererProjectSession::shutdown()
{
    m_undoEntries.clear();
    clearPayloadSessionStore();
    m_rasterLayerRuntimes.shutdown();
    m_projectDocument = ProjectDocument{};
    m_hasActiveProject = false;
}

} // namespace AnimationAPP
