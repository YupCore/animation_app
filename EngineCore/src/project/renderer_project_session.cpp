#include "project/renderer_project_session.h"

#include "io/project/raster_payload_runtime_bridge.h"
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

void invalidate_runtime_payload_proxies(RasterLayerRuntimeState* runtime) {
    if (!runtime) {
        return;
    }
    for (std::size_t index = 0u; index < runtime->proxy_runtimes.size(); ++index) {
        if (runtime->proxy_runtimes[index]) {
            runtime->proxy_runtimes[index]->shutdown();
            runtime->proxy_runtimes[index].reset();
        }
        runtime->proxy_source_revisions[index] = 0u;
    }
}

bool build_runtime_proxy_payload_tiles_rgba8(
    const RasterLayerRuntimeState& runtime,
    RasterProxyLevel proxy_level,
    RasterPayloadManifest* out_manifest,
    std::vector<RasterPayloadTilePixels>* out_tiles) {
    if (!out_manifest || !out_tiles) {
        return false;
    }
    std::vector<RasterPayloadTilePixels> source_tiles;
    RasterPayloadManifest source_manifest;
    if (!make_raster_payload_manifest(
            runtime.drawing_id,
            runtime.width,
            runtime.height,
            &source_manifest) ||
        !export_all_raster_runtime_payload_tiles_rgba8(runtime, &source_tiles)) {
        return false;
    }
    ImageRgba8 source_image;
    if (!compose_raster_payload_image(source_manifest, source_tiles, &source_image)) {
        return false;
    }
    return build_raster_proxy_payload_tiles_rgba8(
        runtime.drawing_id,
        source_image,
        proxy_level,
        out_manifest,
        out_tiles);
}

std::vector<RasterTileCoord> affected_proxy_tile_coords(
    const std::vector<RasterTileCoord>& source_tiles,
    std::uint32_t full_width,
    std::uint32_t full_height,
    RasterProxyLevel proxy_level) {
    if (source_tiles.empty() ||
        full_width == 0u ||
        full_height == 0u ||
        raster_proxy_level_is_full(proxy_level)) {
        return {};
    }

    const std::uint32_t divisor = raster_proxy_divisor(proxy_level);
    const std::uint32_t proxy_width = raster_proxy_dimension(full_width, proxy_level);
    const std::uint32_t proxy_height = raster_proxy_dimension(full_height, proxy_level);
    if (proxy_width == 0u || proxy_height == 0u) {
        return {};
    }

    std::vector<RasterTileCoord> proxy_tiles;
    for (const RasterTileCoord source_tile : source_tiles) {
        const RasterIntRect source_rect = raster_tile_bounds(
            source_tile,
            static_cast<int>(full_width),
            static_cast<int>(full_height));
        if (raster_rect_empty(source_rect)) {
            continue;
        }
        const std::uint32_t proxy_pixel_x0 =
            static_cast<std::uint32_t>(source_rect.x) / divisor;
        const std::uint32_t proxy_pixel_y0 =
            static_cast<std::uint32_t>(source_rect.y) / divisor;
        const std::uint32_t proxy_pixel_x1 =
            static_cast<std::uint32_t>(source_rect.x + source_rect.width - 1) / divisor;
        const std::uint32_t proxy_pixel_y1 =
            static_cast<std::uint32_t>(source_rect.y + source_rect.height - 1) / divisor;
        const std::uint32_t proxy_tile_x0 =
            proxy_pixel_x0 / static_cast<std::uint32_t>(kRasterTileSize);
        const std::uint32_t proxy_tile_y0 =
            proxy_pixel_y0 / static_cast<std::uint32_t>(kRasterTileSize);
        const std::uint32_t proxy_tile_x1 =
            proxy_pixel_x1 / static_cast<std::uint32_t>(kRasterTileSize);
        const std::uint32_t proxy_tile_y1 =
            proxy_pixel_y1 / static_cast<std::uint32_t>(kRasterTileSize);
        for (std::uint32_t tile_y = proxy_tile_y0; tile_y <= proxy_tile_y1; ++tile_y) {
            for (std::uint32_t tile_x = proxy_tile_x0; tile_x <= proxy_tile_x1; ++tile_x) {
                if (tile_x * static_cast<std::uint32_t>(kRasterTileSize) >= proxy_width ||
                    tile_y * static_cast<std::uint32_t>(kRasterTileSize) >= proxy_height) {
                    continue;
                }
                proxy_tiles.push_back(RasterTileCoord{
                    static_cast<int>(tile_x),
                    static_cast<int>(tile_y),
                });
            }
        }
    }
    return unique_tile_coords(proxy_tiles);
}

RasterIntRect source_rect_for_proxy_tiles(
    const std::vector<RasterTileCoord>& proxy_tiles,
    std::uint32_t full_width,
    std::uint32_t full_height,
    RasterProxyLevel proxy_level) {
    if (proxy_tiles.empty() ||
        full_width == 0u ||
        full_height == 0u ||
        raster_proxy_level_is_full(proxy_level)) {
        return RasterIntRect{};
    }
    const std::uint32_t divisor = raster_proxy_divisor(proxy_level);
    int min_tile_x = proxy_tiles.front().x;
    int min_tile_y = proxy_tiles.front().y;
    int max_tile_x = proxy_tiles.front().x;
    int max_tile_y = proxy_tiles.front().y;
    for (const RasterTileCoord coord : proxy_tiles) {
        min_tile_x = (std::min)(min_tile_x, coord.x);
        min_tile_y = (std::min)(min_tile_y, coord.y);
        max_tile_x = (std::max)(max_tile_x, coord.x);
        max_tile_y = (std::max)(max_tile_y, coord.y);
    }

    const int source_tile_span = static_cast<int>(kRasterTileSize * divisor);
    return raster_rect_intersection(
        RasterIntRect{
            min_tile_x * source_tile_span,
            min_tile_y * source_tile_span,
            (max_tile_x - min_tile_x + 1) * source_tile_span,
            (max_tile_y - min_tile_y + 1) * source_tile_span,
        },
        RasterIntRect{
            0,
            0,
            static_cast<int>(full_width),
            static_cast<int>(full_height),
        });
}

bool build_proxy_patch_payload_tiles_from_session_store(
    const RasterPayloadStore& store,
    DrawingId drawing_id,
    std::uint32_t full_width,
    std::uint32_t full_height,
    RasterProxyLevel proxy_level,
    const std::vector<RasterTileCoord>& changed_source_tiles,
    RasterPayloadManifest* out_manifest,
    std::vector<RasterPayloadTilePixels>* out_tiles) {
    if (!out_manifest || !out_tiles || drawing_id == kInvalidDrawingId) {
        return false;
    }
    const std::vector<RasterTileCoord> proxy_tiles = affected_proxy_tile_coords(
        changed_source_tiles,
        full_width,
        full_height,
        proxy_level);
    if (proxy_tiles.empty()) {
        return make_raster_payload_manifest(
            drawing_id,
            raster_proxy_dimension(full_width, proxy_level),
            raster_proxy_dimension(full_height, proxy_level),
            out_manifest) && (out_tiles->clear(), true);
    }

    const RasterIntRect source_rect = source_rect_for_proxy_tiles(
        proxy_tiles,
        full_width,
        full_height,
        proxy_level);
    if (raster_rect_empty(source_rect)) {
        return false;
    }

    RasterPayloadManifest source_manifest;
    std::vector<RasterPayloadTilePixels> source_tiles;
    if (!store.readPayloadTileRect(drawing_id, source_rect, &source_manifest, &source_tiles)) {
        return false;
    }

    ImageRgba8 source_image;
    if (!compose_raster_payload_image_region(
            source_manifest,
            source_tiles,
            source_rect,
            &source_image)) {
        return false;
    }

    ImageRgba8 proxy_patch_image;
    if (!build_raster_proxy_image_rgba8(
            source_image,
            proxy_level,
            &proxy_patch_image)) {
        return false;
    }

    RasterPayloadManifest local_manifest;
    if (!build_raster_payload_tiles_from_image(
            drawing_id,
            proxy_patch_image,
            &local_manifest,
            out_tiles) ||
        !make_raster_payload_manifest(
            drawing_id,
            raster_proxy_dimension(full_width, proxy_level),
            raster_proxy_dimension(full_height, proxy_level),
            out_manifest)) {
        return false;
    }

    const int origin_divisor =
        static_cast<int>(kRasterTileSize * raster_proxy_divisor(proxy_level));
    if (!offset_raster_payload_tiles(
        RasterTileCoord{
            source_rect.x / origin_divisor,
            source_rect.y / origin_divisor,
        },
        out_tiles)) {
        return false;
    }

    for (const RasterTileCoord coord : proxy_tiles) {
        const bool present = std::find_if(
                                 out_tiles->begin(),
                                 out_tiles->end(),
                                 [coord](const RasterPayloadTilePixels& tile) {
                                     return tile.coord == coord;
                                 }) != out_tiles->end();
        if (present) {
            continue;
        }
        const RasterIntRect tile_rect = raster_tile_bounds(
            coord,
            static_cast<int>(out_manifest->width),
            static_cast<int>(out_manifest->height));
        if (raster_rect_empty(tile_rect)) {
            return false;
        }
        out_tiles->push_back(RasterPayloadTilePixels{
            coord,
            static_cast<std::uint32_t>(tile_rect.width),
            static_cast<std::uint32_t>(tile_rect.height),
            std::vector<std::uint8_t>(
                static_cast<std::size_t>(tile_rect.width) *
                    static_cast<std::size_t>(tile_rect.height) * 4u,
                0u),
        });
    }
    return true;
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
    RasterPayloadManifest manifest;
    std::vector<RasterPayloadTilePixels> tiles;
    if (!make_raster_payload_manifest(drawing_id, width, height, &manifest) ||
        !export_all_raster_runtime_payload_tiles_rgba8(*runtime, &tiles)) {
        return false;
    }
    const bool wrote =
        m_payloadSessionStore.writePayloadTiles(drawing_id, manifest, tiles);
    if (wrote) {
        (void)syncRuntimePayloadProxiesToSessionStore(drawing_id, width, height);
        invalidate_runtime_payload_proxies(runtime);
        runtime->has_cold_store_backing = true;
        runtime->payload_fully_hydrated = true;
        runtime->workspace_dirty = false;
        runtime->workspace_pending_flush = false;
        runtime->last_dirty_rect = RasterIntRect{};
        log_payload_write_diagnostics(m_payloadSessionStore, drawing_id);
        return enforceMemoryBudgets();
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
    RasterPayloadManifest manifest;
    if (!make_raster_payload_manifest(drawing_id, width, height, &manifest)) {
        return false;
    }
    const std::vector<RasterTileCoord> unique_tiles = unique_tile_coords(changed_tiles);
    if (unique_tiles.empty()) {
        return m_payloadSessionStore.writePayloadTiles(drawing_id, manifest, {}) &&
               enforceMemoryBudgets();
    }
    std::vector<RasterPayloadTilePixels> tiles;
    if (!export_raster_runtime_payload_tiles_rgba8(*runtime, unique_tiles, &tiles)) {
        return false;
    }
    const bool wrote =
        m_payloadSessionStore.patchPayloadTiles(drawing_id, manifest, tiles);
    if (wrote) {
        (void)syncRuntimePayloadProxiesToSessionStore(
            drawing_id,
            width,
            height,
            &unique_tiles);
        invalidate_runtime_payload_proxies(runtime);
        runtime->has_cold_store_backing = true;
        runtime->payload_fully_hydrated = true;
        runtime->workspace_dirty = false;
        runtime->workspace_pending_flush = false;
        runtime->last_dirty_rect = RasterIntRect{};
        log_payload_write_diagnostics(m_payloadSessionStore, drawing_id);
        return enforceMemoryBudgets();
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
    if (!import_raster_runtime_payload_tiles_rgba8(
            *runtime,
            manifest,
            tiles,
            /*sync_workspace=*/false)) {
        return false;
    }
    runtime->payload_fully_hydrated = true;
    return enforceMemoryBudgets();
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

    std::vector<RasterPayloadTilePixels> missing_tiles;
    missing_tiles.reserve(tiles.size());
    for (const RasterPayloadTilePixels& tile : tiles) {
        if (runtime->tiled_runtime && runtime->tiled_runtime->findTile(tile.coord)) {
            continue;
        }
        missing_tiles.push_back(tile);
    }
    if (missing_tiles.empty()) {
        return true;
    }
    return import_raster_runtime_payload_tiles_rgba8(
        *runtime,
        manifest,
        missing_tiles,
        /*sync_workspace=*/false) &&
        enforceMemoryBudgets();
}

bool RendererProjectSession::ensureRuntimeProxyHydratedFromSessionStore(
    DrawingId drawing_id,
    std::uint32_t width,
    std::uint32_t height,
    RasterProxyLevel proxy_level) {
    if (raster_proxy_level_is_full(proxy_level)) {
        return ensureRuntimePayloadHydratedFromSessionStore(drawing_id, width, height);
    }
    if (drawing_id == kInvalidDrawingId ||
        width == 0u ||
        height == 0u ||
        !m_rasterLayerRuntimes.ensurePayloadRuntime(drawing_id, width, height)) {
        return false;
    }
    RasterLayerRuntimeState* runtime =
        m_rasterLayerRuntimes.findByDrawingId(drawing_id);
    if (!runtime || !runtime->tiled_runtime) {
        return false;
    }

    const int storage_index = raster_proxy_storage_index(proxy_level);
    if (storage_index < 0) {
        return false;
    }
    const std::size_t proxy_index = static_cast<std::size_t>(storage_index);
    const std::uint64_t source_revision = runtime->tiled_runtime->revision();
    if (runtime->proxy_runtimes[proxy_index] &&
        runtime->proxy_source_revisions[proxy_index] == source_revision) {
        return true;
    }

    RasterPayloadManifest manifest;
    std::vector<RasterPayloadTilePixels> tiles;
    if (!m_payloadSessionStore.readProxyPayloadTiles(
            drawing_id,
            proxy_level,
            &manifest,
            &tiles)) {
        if (!ensureRuntimePayloadHydratedFromSessionStore(drawing_id, width, height) ||
            !build_runtime_proxy_payload_tiles_rgba8(
                *runtime,
                proxy_level,
                &manifest,
                &tiles)) {
            return false;
        }
    }

    auto proxy_runtime = std::make_unique<TiledRasterRuntime>();
    if (!proxy_runtime->initialize(
            static_cast<int>(manifest.width),
            static_cast<int>(manifest.height))) {
        return false;
    }
    RasterLayerRuntimeState proxy_state;
    proxy_state.drawing_id = drawing_id;
    proxy_state.width = manifest.width;
    proxy_state.height = manifest.height;
    proxy_state.tiled_runtime = std::move(proxy_runtime);
    if (!import_raster_runtime_payload_tiles_rgba8(
            proxy_state,
            manifest,
            tiles,
            /*sync_workspace=*/false)) {
        return false;
    }

    runtime->proxy_runtimes[proxy_index] = std::move(proxy_state.tiled_runtime);
    runtime->proxy_source_revisions[proxy_index] = source_revision;
    return enforceMemoryBudgets();
}

bool RendererProjectSession::hydrateCompositionFramePayloads(
    std::uint32_t composition_id,
    FrameTime frame,
    RasterProxyLevel proxy_level) {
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
        if (!ensureRuntimeProxyHydratedFromSessionStore(
                drawing_id,
                raster->width,
                raster->height,
                proxy_level)) {
            return false;
        }
    }
    return enforceMemoryBudgets();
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

bool RendererProjectSession::hydrateThumbnailPayload(
    DrawingId drawing_id,
    RasterProxyLevel proxy_level) {
    if (!m_hasActiveProject || drawing_id == kInvalidDrawingId) {
        return false;
    }
    std::uint32_t width = 0u;
    std::uint32_t height = 0u;
    if (!find_payload_dimensions(m_projectDocument, drawing_id, &width, &height)) {
        return false;
    }
    return ensureRuntimeProxyHydratedFromSessionStore(
        drawing_id,
        width,
        height,
        proxy_level);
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
    (void)enforceMemoryBudgets();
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
            invalidate_runtime_payload_proxies(runtime);
        }
    }
    return deleted;
}

bool RendererProjectSession::syncRuntimePayloadProxiesToSessionStore(
    DrawingId drawing_id,
    std::uint32_t width,
    std::uint32_t height,
    const std::vector<RasterTileCoord>* changed_tiles) {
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
    for (RasterProxyLevel level : {
             RasterProxyLevel::Half,
             RasterProxyLevel::Third,
             RasterProxyLevel::Quarter}) {
        RasterPayloadManifest proxy_manifest;
        std::vector<RasterPayloadTilePixels> proxy_tiles;
        const bool wrote = changed_tiles
            ? build_proxy_patch_payload_tiles_from_session_store(
                  m_payloadSessionStore,
                  drawing_id,
                  width,
                  height,
                  level,
                  *changed_tiles,
                  &proxy_manifest,
                  &proxy_tiles) &&
                  m_payloadSessionStore.patchProxyPayloadTiles(
                      drawing_id,
                      level,
                      proxy_manifest,
                      proxy_tiles)
            : build_runtime_proxy_payload_tiles_rgba8(
                  *runtime,
                  level,
                  &proxy_manifest,
                  &proxy_tiles) &&
                  m_payloadSessionStore.writeProxyPayloadTiles(
                      drawing_id,
                      level,
                      proxy_manifest,
                      proxy_tiles);
        if (!wrote) {
            return false;
        }
    }
    return true;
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

bool RendererProjectSession::enforceMemoryBudgets() {
    const RasterRuntimeResidencyBudget& budget =
        m_rasterLayerRuntimes.residencyBudget();
    if (budget.max_active_workspaces > 0u &&
        m_rasterLayerRuntimes.residencyStats().active_workspaces >
            budget.max_active_workspaces &&
        !releaseInactiveEditWorkspaces()) {
        return false;
    }
    DrawingId active_drawing_id = kInvalidDrawingId;
    (void)resolve_active_raster_drawing_id(m_projectDocument, &active_drawing_id);
    return m_rasterLayerRuntimes.enforceResidencyBudget(active_drawing_id);
}

void RendererProjectSession::shutdown()
{
    m_undoEntries.clear();

    if (m_hasActiveProject) {
        std::vector<RasterPayloadDescriptor> descriptors;
        if (collect_raster_payload_descriptors(m_projectDocument, &descriptors)) {
            for (const RasterPayloadDescriptor &desc : descriptors) {
                if (desc.drawing_id == kInvalidDrawingId ||
                    desc.width == 0u || desc.height == 0u) {
                    continue;
                }
                (void)m_rasterLayerRuntimes.flushEditWorkspace(desc.drawing_id);
                (void)syncRuntimePayloadToSessionStore(
                    desc.drawing_id, desc.width, desc.height);
            }
        }
    }

    clearPayloadSessionStore();
    m_rasterLayerRuntimes.shutdown();
    m_projectDocument = ProjectDocument{};
    m_hasActiveProject = false;
}

} // namespace AnimationAPP
