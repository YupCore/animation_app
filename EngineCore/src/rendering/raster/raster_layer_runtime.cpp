#include "rendering/raster/raster_layer_runtime.h"

#include "common/log.h"
#include "gpu/gl_helpers.h"
#include "rendering/render_debug.h"
#include "rendering/raster/paint_layer_runtime.h"
#include "rendering/raster/tiled_raster_runtime.h"

#include <algorithm>
#include <limits>

namespace AnimationAPP {

namespace {

bool raster_layer_entry_is_valid(const Composition& composition, const Layer& layer) {
    (void)composition;
    const RasterLayer* raster = raster_content(layer);
    return raster && raster->width > 0u && raster->height > 0u;
}

bool runtime_ready_for_request(
    const RasterLayerRuntimeState* runtime,
    std::uint32_t width,
    std::uint32_t height,
    BrushToolState* brush_tool_state,
    bool require_workspace) {
    if (!runtime ||
        runtime->width != width ||
        runtime->height != height ||
        !runtime->tiled_runtime ||
        !runtime->tiled_runtime->isInitialized() ||
        runtime->tiled_runtime->width() != static_cast<int>(width) ||
        runtime->tiled_runtime->height() != static_cast<int>(height)) {
            ENGINE_LOG(
                "[brush.ws] runtime_ready_for_request=false (size/tiled mismatch) runtime=%p runtime_size=%ux%u request_size=%ux%u tiled=%p tiled_init=%d",
                static_cast<const void*>(runtime),
                runtime ? runtime->width : 0u,
                runtime ? runtime->height : 0u,
                width,
                height,
                static_cast<const void*>(runtime ? runtime->tiled_runtime.get() : nullptr),
                runtime && runtime->tiled_runtime ? (runtime->tiled_runtime->isInitialized() ? 1 : 0) : 0);
        return false;
    }
    if (!require_workspace) {
        return true;
    }
    if (!runtime->paint_workspace || !runtime->paint_workspace->isValid()) {
            ENGINE_LOG(
                "[brush.ws] runtime_ready_for_request=false (no/INVALID workspace) runtime=%p workspace=%p valid=%d",
                static_cast<const void*>(runtime),
                static_cast<const void*>(runtime ? runtime->paint_workspace.get() : nullptr),
                (runtime && runtime->paint_workspace && runtime->paint_workspace->isValid()) ? 1 : 0);
        return false;
    }
    if (brush_tool_state &&
        runtime->paint_workspace->boundBrushToolState() != brush_tool_state) {
            ENGINE_LOG(
                "[brush.ws] runtime_ready_for_request=false (brush state mismatch) bound=%p request=%p",
                static_cast<const void*>(runtime->paint_workspace->boundBrushToolState()),
                static_cast<const void*>(brush_tool_state));
        return false;
    }
    return true;
}

void refresh_runtime_metadata(RasterLayerRuntimeState* runtime) {
    if (!runtime) {
        return;
    }
    runtime->loaded_tile_count =
        runtime->tiled_runtime ? static_cast<std::uint32_t>(runtime->tiled_runtime->tileCount()) : 0u;
}

std::uint64_t runtime_proxy_bytes(const RasterLayerRuntimeState& runtime) {
    std::uint64_t total = 0u;
    for (const auto& proxy : runtime.proxy_runtimes) {
        if (proxy) {
            total += proxy->approximateResidentBytes();
        }
    }
    return total;
}

std::uint32_t runtime_proxy_tiles(const RasterLayerRuntimeState& runtime) {
    std::uint32_t total = 0u;
    for (const auto& proxy : runtime.proxy_runtimes) {
        if (proxy) {
            total += static_cast<std::uint32_t>(proxy->tileCount());
        }
    }
    return total;
}

bool ensure_payload_runtime_dimensions(
    RasterLayerRuntimeState* runtime,
    std::uint32_t width,
    std::uint32_t height) {
    if (!runtime) {
        ENGINE_LOG_ERROR(
            "RasterLayerRuntimeTable - ensure_payload_runtime_dimensions missing runtime width=%u height=%u",
            width,
            height);
        return false;
    }
    if (width > static_cast<std::uint32_t>((std::numeric_limits<int>::max)()) ||
        height > static_cast<std::uint32_t>((std::numeric_limits<int>::max)())) {
        ENGINE_LOG_ERROR("RasterLayerRuntimeTable - layer size too large for tiled runtime");
        return false;
    }

    const bool needs_init =
        !runtime->tiled_runtime ||
        runtime->width != width ||
        runtime->height != height;
    if (render_debug_enabled()) {
        ENGINE_LOG(
            "RasterLayerRuntimeTable - ensure_payload_runtime_dimensions begin width=%u height=%u needsInit=%d tiled=%p existing=%ux%u",
            width,
            height,
            needs_init ? 1 : 0,
            static_cast<void*>(runtime->tiled_runtime.get()),
            runtime->width,
            runtime->height);
    }
    if (!needs_init) {
        if (runtime_ready_for_request(runtime, width, height, nullptr, false)) {
            refresh_runtime_metadata(runtime);
            return true;
        }
        if (!runtime->tiled_runtime->isInitialized() &&
            !runtime->tiled_runtime->initialize(
                static_cast<int>(width),
                static_cast<int>(height))) {
            ENGINE_LOG_ERROR("RasterLayerRuntimeTable - failed to initialize existing tiled runtime");
            return false;
        }
        refresh_runtime_metadata(runtime);
        return true;
    }

    if (!runtime->tiled_runtime) {
        runtime->tiled_runtime = std::make_unique<TiledRasterRuntime>();
    }
    const bool preserve_tiled_content =
        runtime->tiled_runtime->isInitialized() &&
        runtime->tiled_runtime->width() == static_cast<int>(width) &&
        runtime->tiled_runtime->height() == static_cast<int>(height) &&
        runtime->tiled_runtime->tileCount() > 0u;
    if (!preserve_tiled_content &&
        !runtime->tiled_runtime->initialize(
            static_cast<int>(width),
            static_cast<int>(height))) {
        ENGINE_LOG_ERROR("RasterLayerRuntimeTable - failed to initialize tiled runtime");
        return false;
    }
    runtime->width = width;
    runtime->height = height;
    refresh_runtime_metadata(runtime);
    return true;
}

bool ensure_edit_workspace(
    RasterLayerRuntimeState* runtime,
    std::uint32_t width,
    std::uint32_t height,
    BrushToolState* brush_tool_state) {
        ENGINE_LOG(
            "[brush.ws] ensure_edit_workspace enter runtime=%p size=%ux%u brushState=%p existing_workspace=%p",
            static_cast<void*>(runtime),
            width,
            height,
            static_cast<void*>(brush_tool_state),
            runtime ? static_cast<void*>(runtime->paint_workspace.get()) : nullptr);
    if (!ensure_payload_runtime_dimensions(runtime, width, height)) {
        return false;
    }
    if (runtime_ready_for_request(runtime, width, height, brush_tool_state, true)) {
            ENGINE_LOG(
                "[brush.ws] ensure_edit_workspace reuse existing workspace=%p",
                static_cast<void*>(runtime->paint_workspace.get()));
        runtime->paint_workspace->setCanonicalRuntime(runtime->tiled_runtime.get());
        refresh_runtime_metadata(runtime);
        return true;
    }
        ENGINE_LOG(
            "[brush.ws] ensure_edit_workspace must REBUILD workspace=%p (existing=%s)",
            static_cast<void*>(runtime->paint_workspace.get()),
            runtime->paint_workspace ? "yes" : "no");
    if (!runtime->paint_workspace) {
        runtime->paint_workspace = std::make_unique<PaintLayerRuntime>();
    } else {
        runtime->paint_workspace->shutdown();
    }
    if (!runtime->paint_workspace->initializeLayerWorkspace(
            static_cast<int>(width),
            static_cast<int>(height))) {
        ENGINE_LOG_ERROR("RasterLayerRuntimeTable - failed to initialize paint workspace");
        return false;
    }
    runtime->paint_workspace->setCanonicalRuntime(runtime->tiled_runtime.get());
    if (!runtime->paint_workspace->setBrushToolState(brush_tool_state)) {
        ENGINE_LOG_ERROR("RasterLayerRuntimeTable - failed to bind brush tool state");
        return false;
    }
    if (!sync_paint_workspace_from_tiled_runtime(*runtime)) {
        ENGINE_LOG_ERROR("RasterLayerRuntimeTable - failed to hydrate paint workspace from tiled runtime");
        return false;
    }
    refresh_runtime_metadata(runtime);
    return true;
}

} // namespace

bool resolve_active_raster_drawing_id(
    const ProjectDocument& document,
    DrawingId* out_drawing_id) {
    if (!out_drawing_id) {
        return false;
    }
    const Composition* composition = find_composition_by_id(
        document,
        document.active_composition_id);
    if (!composition) {
        return false;
    }
    const Layer* layer = find_layer_by_id(*composition, composition->active_layer_id);
    const RasterLayer* canonical = layer ? raster_content(*layer) : nullptr;
    if (!layer || !canonical || !layer->visible) {
        return false;
    }
    if (!layer->frame_range.contains(composition->active_frame)) {
        return false;
    }
    if (canonical->width == 0u || canonical->height == 0u) {
        return false;
    }
    DrawingId drawing_id = kInvalidDrawingId;
    if (!resolve_raster_drawing_for_frame(
            *canonical,
            composition->active_frame,
            &drawing_id)) {
        return false;
    }
    if (drawing_id == kInvalidDrawingId) {
        return false;
    }
    *out_drawing_id = drawing_id;
    return true;
}

std::size_t count_raster_runtime_entries(const ProjectDocument& document) {
    std::vector<RasterPayloadDescriptor> payloads;
    if (!collect_raster_payload_descriptors(document, &payloads)) {
        return 0u;
    }
    return payloads.size();
}

void RasterLayerRuntimeTable::clear() {
    m_runtimeStates.clear();
    m_bindings.clear();
}

void RasterLayerRuntimeTable::shutdown() {
    for (RasterLayerRuntimeState& runtime_state : m_runtimeStates) {
        if (runtime_state.paint_workspace) {
            runtime_state.paint_workspace->shutdown();
            runtime_state.paint_workspace.reset();
        }
        if (runtime_state.tiled_runtime) {
            runtime_state.tiled_runtime->shutdown();
            runtime_state.tiled_runtime.reset();
        }
    }
    clear();
}

void RasterLayerRuntimeTable::backupAndReleaseGpuResourcesForPlatformBackup() {
    for (RasterLayerRuntimeState& runtime_state : m_runtimeStates) {
        if (runtime_state.tiled_runtime) {
            runtime_state.tiled_runtime->backupAndReleaseGpuResourcesForPlatformBackup();
        }
        if (runtime_state.paint_workspace) {
            runtime_state.paint_workspace->backup();
            runtime_state.paint_workspace->releaseGpuResourcesForContextLoss();
        }
    }
}

void RasterLayerRuntimeTable::recreateGpuResourcesForContextRestore() {
    for (RasterLayerRuntimeState& runtime_state : m_runtimeStates) {
        if (runtime_state.tiled_runtime) {
            (void)runtime_state.tiled_runtime->recreateGpuResourcesForContextRestore();
        }
        if (runtime_state.paint_workspace) {
            runtime_state.paint_workspace->onResourcesRecreated();
        }
    }
}

RasterLayerRuntimeState* RasterLayerRuntimeTable::find(
    const RasterLayerRuntimeKey& key) {
    for (const RasterLayerBinding& binding : m_bindings) {
        if (binding.composition_id != key.composition_id ||
            binding.layer_id != key.layer_id ||
            binding.drawing_id != key.drawing_id) {
            continue;
        }
        if (binding.runtime_index >= m_runtimeStates.size()) {
            return nullptr;
        }
        return &m_runtimeStates[binding.runtime_index];
    }
    return nullptr;
}

const RasterLayerRuntimeState* RasterLayerRuntimeTable::find(
    const RasterLayerRuntimeKey& key) const {
    for (const RasterLayerBinding& binding : m_bindings) {
        if (binding.composition_id != key.composition_id ||
            binding.layer_id != key.layer_id ||
            binding.drawing_id != key.drawing_id) {
            continue;
        }
        if (binding.runtime_index >= m_runtimeStates.size()) {
            return nullptr;
        }
        return &m_runtimeStates[binding.runtime_index];
    }
    return nullptr;
}

RasterLayerRuntimeState* RasterLayerRuntimeTable::findByDrawingId(
    DrawingId drawing_id) {
    if (drawing_id == kInvalidDrawingId) {
        return nullptr;
    }
    for (RasterLayerRuntimeState& state : m_runtimeStates) {
        if (state.drawing_id == drawing_id) {
            return &state;
        }
    }
    return nullptr;
}

const RasterLayerRuntimeState* RasterLayerRuntimeTable::findByDrawingId(
    DrawingId drawing_id) const {
    if (drawing_id == kInvalidDrawingId) {
        return nullptr;
    }
    for (const RasterLayerRuntimeState& state : m_runtimeStates) {
        if (state.drawing_id == drawing_id) {
            return &state;
        }
    }
    return nullptr;
}

bool RasterLayerRuntimeTable::transferRuntimeFrom(
    RasterLayerRuntimeTable& source,
    const RasterLayerRuntimeKey& source_key,
    const RasterLayerRuntimeKey& destination_key) {
    RasterLayerRuntimeState* destination = find(destination_key);
    if (!destination) {
        return false;
    }
    RasterLayerRuntimeState* source_state = source.find(source_key);
    if (!source_state) {
        source_state = source.findByDrawingId(source_key.drawing_id);
    }
    if (!source_state || (!source_state->paint_workspace && !source_state->tiled_runtime)) {
        return true;
    }
    destination->drawing_id = destination_key.drawing_id;
    destination->width = source_state->width;
    destination->height = source_state->height;
    destination->has_cold_store_backing = source_state->has_cold_store_backing;
    destination->payload_fully_hydrated = source_state->payload_fully_hydrated;
    destination->tiled_runtime = std::move(source_state->tiled_runtime);
    destination->paint_workspace = std::move(source_state->paint_workspace);
    if (destination->paint_workspace) {
        destination->paint_workspace->setCanonicalRuntime(destination->tiled_runtime.get());
    }
    refresh_runtime_metadata(destination);
    return true;
}

void RasterLayerRuntimeTable::transferMatchingRuntimesFrom(
    RasterLayerRuntimeTable& source) {
    for (RasterLayerRuntimeState& destination : m_runtimeStates) {
        if (destination.drawing_id == kInvalidDrawingId) {
            continue;
        }
        RasterLayerRuntimeState* source_state =
            source.findByDrawingId(destination.drawing_id);
        if (!source_state || (!source_state->paint_workspace && !source_state->tiled_runtime)) {
            continue;
        }
        destination.width = source_state->width;
        destination.height = source_state->height;
        destination.has_cold_store_backing = source_state->has_cold_store_backing;
        destination.payload_fully_hydrated = source_state->payload_fully_hydrated;
        destination.tiled_runtime = std::move(source_state->tiled_runtime);
        destination.paint_workspace = std::move(source_state->paint_workspace);
        if (destination.paint_workspace) {
            destination.paint_workspace->setCanonicalRuntime(destination.tiled_runtime.get());
        }
        refresh_runtime_metadata(&destination);
    }
    for (const RasterLayerBinding& source_binding : source.m_bindings) {
        const RasterLayerRuntimeKey key{
            source_binding.composition_id,
            source_binding.layer_id,
            source_binding.drawing_id,
        };
        (void)transferRuntimeFrom(source, key, key);
    }
}

bool RasterLayerRuntimeTable::rebuild(ProjectDocument& document) {
    std::vector<RasterLayerRuntimeState> rebuilt_runtime_states;
    std::vector<RasterLayerBinding> rebuilt_bindings;
    struct PayloadRuntime {
        DrawingId drawing_id = kInvalidDrawingId;
        std::uint32_t width = 0u;
        std::uint32_t height = 0u;
        std::uint32_t runtime_index = 0u;
    };
    std::vector<PayloadRuntime> payload_runtimes;

    auto ensure_payload_runtime =
        [&](DrawingId drawing_id,
            std::uint32_t width,
            std::uint32_t height,
            std::uint32_t* out_runtime_index) -> bool {
        if (!out_runtime_index ||
            drawing_id == kInvalidDrawingId ||
            width == 0u ||
            height == 0u) {
            return false;
        }
        auto payload_it = std::find_if(
            payload_runtimes.begin(),
            payload_runtimes.end(),
            [drawing_id](const PayloadRuntime& payload) {
                return payload.drawing_id == drawing_id;
            });
        if (payload_it != payload_runtimes.end()) {
            if (payload_it->width != width || payload_it->height != height) {
                ENGINE_LOG_ERROR(
                    "RasterLayerRuntimeTable::rebuild - payload dimension mismatch (drawing=%llu)",
                    static_cast<unsigned long long>(drawing_id));
                return false;
            }
            *out_runtime_index = payload_it->runtime_index;
            return true;
        }

        RasterLayerRuntimeState runtime_state;
        RasterLayerRuntimeState* old_state = findByDrawingId(drawing_id);
        runtime_state.drawing_id = drawing_id;
        if (old_state && (old_state->paint_workspace || old_state->tiled_runtime)) {
            runtime_state.width = old_state->width;
            runtime_state.height = old_state->height;
            runtime_state.has_cold_store_backing = old_state->has_cold_store_backing;
            runtime_state.payload_fully_hydrated = old_state->payload_fully_hydrated;
            runtime_state.tiled_runtime = std::move(old_state->tiled_runtime);
            runtime_state.paint_workspace = std::move(old_state->paint_workspace);
        } else {
            runtime_state.width = width;
            runtime_state.height = height;
        }

        const std::uint32_t runtime_index =
            static_cast<std::uint32_t>(rebuilt_runtime_states.size());
        rebuilt_runtime_states.push_back(std::move(runtime_state));
        payload_runtimes.push_back(PayloadRuntime{
            drawing_id,
            width,
            height,
            runtime_index,
        });
        *out_runtime_index = runtime_index;
        return true;
    };

    std::vector<RasterPayloadDescriptor> retained_payloads;
    if (!collect_raster_payload_descriptors(document, &retained_payloads)) {
        return false;
    }
    for (const RasterPayloadDescriptor& payload : retained_payloads) {
        std::uint32_t runtime_index = 0u;
        if (!ensure_payload_runtime(
                payload.drawing_id,
                payload.width,
                payload.height,
                &runtime_index)) {
            return false;
        }
    }

    for (Composition& composition : document.compositions) {
        for (Layer& layer : composition.layers) {
            if (!raster_layer_entry_is_valid(composition, layer)) {
                if (raster_content(layer)) {
                    ENGINE_LOG_ERROR(
                        "RasterLayerRuntimeTable::rebuild - invalid raster layer entry (composition=%u layer=%u)",
                        composition.id,
                        layer.id);
                    return false;
                }
                continue;
            }

            const RasterLayer& canonical = layer.content.raster;
            std::vector<DrawingId> drawing_ids;
            if (!collect_raster_drawing_ids(canonical, &drawing_ids)) {
                return false;
            }

            for (const DrawingId drawing_id : drawing_ids) {
                if (canonical.width == 0u || canonical.height == 0u) {
                    ENGINE_LOG_ERROR(
                        "RasterLayerRuntimeTable::rebuild - invalid raster drawing binding (composition=%u layer=%u drawing=%llu)",
                        composition.id,
                        layer.id,
                        static_cast<unsigned long long>(drawing_id));
                    return false;
                }

                std::uint32_t runtime_index = 0u;
                if (!ensure_payload_runtime(
                        drawing_id,
                        canonical.width,
                        canonical.height,
                        &runtime_index)) {
                    return false;
                }

                RasterLayerBinding binding;
                binding.composition_id = composition.id;
                binding.layer_id = layer.id;
                binding.drawing_id = drawing_id;
                binding.runtime_index = runtime_index;
                rebuilt_bindings.push_back(binding);
            }
        }
    }

    m_runtimeStates = std::move(rebuilt_runtime_states);
    m_bindings = std::move(rebuilt_bindings);
    for (RasterLayerRuntimeState& state : m_runtimeStates) {
        if (state.paint_workspace) {
            state.paint_workspace->setCanonicalRuntime(state.tiled_runtime.get());
        }
        refresh_runtime_metadata(&state);
    }
    return true;
}

bool RasterLayerRuntimeTable::ensureDrawingRuntime(
    const RasterLayerRuntimeKey& key,
    std::uint32_t width,
    std::uint32_t height) {
    return ensureDrawingRuntime(key, width, height, nullptr);
}

bool RasterLayerRuntimeTable::ensureDrawingRuntime(
    const RasterLayerRuntimeKey& key,
    std::uint32_t width,
    std::uint32_t height,
    BrushToolState* brush_tool_state) {
    if (render_debug_enabled()) {
        ENGINE_LOG(
            "RasterLayerRuntimeTable::ensureDrawingRuntime - key composition=%u layer=%u drawing=%llu size=%ux%u brushState=%p",
            key.composition_id,
            key.layer_id,
            static_cast<unsigned long long>(key.drawing_id),
            width,
            height,
            static_cast<void*>(brush_tool_state));
    }
    RasterLayerRuntimeState* runtime = find(key);
    const bool ok = ensure_payload_runtime_dimensions(runtime, width, height);
    if (ok && runtime) {
        runtime->last_use_tick += 1u;
    }
    if (render_debug_enabled()) {
        ENGINE_LOG(
            "RasterLayerRuntimeTable::ensureDrawingRuntime - result=%d key composition=%u layer=%u drawing=%llu",
            ok ? 1 : 0,
            key.composition_id,
            key.layer_id,
            static_cast<unsigned long long>(key.drawing_id));
    }
    return ok;
}

bool RasterLayerRuntimeTable::ensurePayloadRuntime(
    DrawingId drawing_id,
    std::uint32_t width,
    std::uint32_t height) {
    RasterLayerRuntimeState* runtime = findByDrawingId(drawing_id);
    const bool ok = ensure_payload_runtime_dimensions(runtime, width, height);
    if (ok && runtime) {
        runtime->last_use_tick += 1u;
    }
    return ok;
}

bool RasterLayerRuntimeTable::acquireEditWorkspace(
    const RasterLayerRuntimeKey& key,
    std::uint32_t width,
    std::uint32_t height,
    BrushToolState* brush_tool_state) {
    RasterLayerRuntimeState* runtime = find(key);
    if (!runtime) {
        return false;
    }
    const bool ok = ensure_edit_workspace(runtime, width, height, brush_tool_state);
    if (ok) {
        runtime->last_use_tick += 1u;
    }
    return ok;
}

bool RasterLayerRuntimeTable::flushEditWorkspace(DrawingId drawing_id) {
    RasterLayerRuntimeState* runtime = findByDrawingId(drawing_id);
    if (!runtime || !runtime->paint_workspace) {
        return true;
    }
    if (!flush_paint_workspace_to_tiled_runtime(*runtime)) {
        return false;
    }
    runtime->workspace_pending_flush = false;
    refresh_runtime_metadata(runtime);
    return true;
}

bool RasterLayerRuntimeTable::releaseEditWorkspace(DrawingId drawing_id) {
    RasterLayerRuntimeState* runtime = findByDrawingId(drawing_id);
    if (!runtime || !runtime->paint_workspace) {
        return true;
    }
        ENGINE_LOG(
            "[brush.ws] RasterLayerRuntimeTable::releaseEditWorkspace drawing=%llu workspace=%p",
            static_cast<unsigned long long>(drawing_id),
            static_cast<void*>(runtime->paint_workspace.get()));
    runtime->paint_workspace->shutdown();
    runtime->paint_workspace.reset();
    runtime->workspace_dirty = false;
    runtime->workspace_pending_flush = false;
    runtime->last_dirty_rect = RasterIntRect{};
    refresh_runtime_metadata(runtime);
    return true;
}

RasterRuntimeResidencyStats RasterLayerRuntimeTable::residencyStats() const {
    RasterRuntimeResidencyStats stats;
    for (const RasterLayerRuntimeState& runtime : m_runtimeStates) {
        if (runtime.paint_workspace) {
            ++stats.active_workspaces;
            stats.active_workspace_bytes +=
                runtime.paint_workspace->approximateResidentBytes();
        }
        if (runtime.tiled_runtime) {
            stats.resident_full_res_tiles +=
                static_cast<std::uint32_t>(runtime.tiled_runtime->tileCount());
            stats.resident_full_res_bytes +=
                runtime.tiled_runtime->approximateResidentBytes();
        }
        stats.resident_proxy_tiles += runtime_proxy_tiles(runtime);
        stats.resident_proxy_bytes += runtime_proxy_bytes(runtime);
    }
    return stats;
}

bool RasterLayerRuntimeTable::enforceResidencyBudget(DrawingId protected_drawing_id) {
    auto sort_oldest_first =
        [](RasterLayerRuntimeState* left, RasterLayerRuntimeState* right) {
            return left->last_use_tick < right->last_use_tick;
        };

    RasterRuntimeResidencyStats stats = residencyStats();
    if (m_residencyBudget.max_proxy_bytes != 0u &&
        stats.resident_proxy_bytes > m_residencyBudget.max_proxy_bytes) {
        std::vector<RasterLayerRuntimeState*> candidates;
        candidates.reserve(m_runtimeStates.size());
        for (RasterLayerRuntimeState& runtime : m_runtimeStates) {
            if (runtime.drawing_id == protected_drawing_id ||
                runtime.paint_workspace ||
                runtime_proxy_tiles(runtime) == 0u) {
                continue;
            }
            candidates.push_back(&runtime);
        }
        std::sort(candidates.begin(), candidates.end(), sort_oldest_first);
        for (RasterLayerRuntimeState* runtime : candidates) {
            for (auto& proxy : runtime->proxy_runtimes) {
                if (proxy) {
                    proxy->shutdown();
                    proxy.reset();
                }
            }
            std::fill(
                runtime->proxy_source_revisions.begin(),
                runtime->proxy_source_revisions.end(),
                0u);
            stats = residencyStats();
            if (stats.resident_proxy_bytes <= m_residencyBudget.max_proxy_bytes) {
                break;
            }
        }
    }

    stats = residencyStats();
    if (m_residencyBudget.max_full_res_bytes != 0u &&
        stats.resident_full_res_bytes > m_residencyBudget.max_full_res_bytes) {
        std::vector<RasterLayerRuntimeState*> candidates;
        candidates.reserve(m_runtimeStates.size());
        for (RasterLayerRuntimeState& runtime : m_runtimeStates) {
            if (runtime.drawing_id == protected_drawing_id ||
                runtime.paint_workspace ||
                !runtime.has_cold_store_backing ||
                !runtime.tiled_runtime ||
                runtime.tiled_runtime->tileCount() == 0u) {
                continue;
            }
            candidates.push_back(&runtime);
        }
        std::sort(candidates.begin(), candidates.end(), sort_oldest_first);
        for (RasterLayerRuntimeState* runtime : candidates) {
            runtime->tiled_runtime->clear();
            refresh_runtime_metadata(runtime);
            stats = residencyStats();
            if (stats.resident_full_res_bytes <=
                m_residencyBudget.max_full_res_bytes) {
                break;
            }
        }
    }
    return true;
}

bool RasterLayerRuntimeTable::ensureActive(ProjectDocument& document) {
    return ensureActive(document, nullptr);
}

bool RasterLayerRuntimeTable::ensureActive(
    ProjectDocument& document,
    BrushToolState* brush_tool_state) {
        ENGINE_LOG(
            "[brush.ws] RasterLayerRuntimeTable::ensureActive enter brushState=%p",
            static_cast<void*>(brush_tool_state));
    const std::size_t expected_binding_count = count_raster_runtime_entries(document);
    if ((m_bindings.empty() || m_runtimeStates.size() != expected_binding_count) &&
        !rebuild(document)) {
        return false;
    }

    Composition* active_composition = find_composition_by_id(
        document,
        document.active_composition_id);
    if (!active_composition) {
        return false;
    }
    if (active_composition->active_layer_id == 0u) {
        return true;
    }

    Layer* active_layer = find_layer_by_id(
        *active_composition,
        active_composition->active_layer_id);
    if (!active_layer) {
        return false;
    }
    RasterLayer* active_raster = raster_content(*active_layer);
    if (!active_raster ||
        !active_layer->visible ||
        !active_layer->frame_range.contains(active_composition->active_frame)) {
        return true;
    }
    if (active_raster->width == 0u || active_raster->height == 0u) {
        return false;
    }

    DrawingId active_drawing_id = kInvalidDrawingId;
    if (!resolve_active_raster_drawing_id(document, &active_drawing_id)) {
        return true;
    }

    const RasterLayerRuntimeKey key{
        document.active_composition_id,
        active_composition->active_layer_id,
        active_drawing_id,
    };
    if (!find(key)) {
        if (!rebuild(document)) {
            return false;
        }
        if (!find(key)) {
            ENGINE_LOG_ERROR("RasterLayerRuntimeTable::ensureActive - runtime binding missing after rebuild");
            return false;
        }
    }

    return ensureDrawingRuntime(
        key,
        active_raster->width,
        active_raster->height,
        brush_tool_state);
}

PaintLayerRuntime* RasterLayerRuntimeTable::active(ProjectDocument& document) {
    RasterLayerRuntimeState* state = activeState(document);
    return state ? state->paint_workspace.get() : nullptr;
}

const PaintLayerRuntime* RasterLayerRuntimeTable::active(
    const ProjectDocument& document) const {
    const RasterLayerRuntimeState* state = activeState(document);
    return state ? state->paint_workspace.get() : nullptr;
}

RasterLayerRuntimeState* RasterLayerRuntimeTable::activeState(ProjectDocument& document) {
    DrawingId active_drawing_id = kInvalidDrawingId;
    if (!resolve_active_raster_drawing_id(document, &active_drawing_id)) {
        return nullptr;
    }
    Composition* active_composition = find_composition_by_id(
        document,
        document.active_composition_id);
    if (!active_composition) {
        return nullptr;
    }
    const RasterLayerRuntimeKey key{
        document.active_composition_id,
        active_composition->active_layer_id,
        active_drawing_id,
    };
    return find(key);
}

const RasterLayerRuntimeState* RasterLayerRuntimeTable::activeState(
    const ProjectDocument& document) const {
    DrawingId active_drawing_id = kInvalidDrawingId;
    if (!resolve_active_raster_drawing_id(document, &active_drawing_id)) {
        return nullptr;
    }
    const Composition* active_composition = find_composition_by_id(
        document,
        document.active_composition_id);
    if (!active_composition) {
        return nullptr;
    }
    const RasterLayerRuntimeKey key{
        document.active_composition_id,
        active_composition->active_layer_id,
        active_drawing_id,
    };
    return find(key);
}

RasterLayerRuntimeLookup RasterLayerRuntimeTable::lookup() const {
    RasterLayerRuntimeLookup result;
    result.bindings = &m_bindings;
    result.runtime_states = &m_runtimeStates;
    return result;
}

bool sync_paint_workspace_from_tiled_runtime(RasterLayerRuntimeState& runtime) {
    if (!runtime.tiled_runtime || !runtime.tiled_runtime->isInitialized() ||
        !runtime.paint_workspace) {
        return true;
    }
    runtime.paint_workspace->setCanonicalRuntime(runtime.tiled_runtime.get());
    if (runtime.paint_workspace->usesBoundedWorkspace()) {
        return runtime.paint_workspace->refreshWorkspaceFromCanonical();
    }
    Framebuffer* clean_source = runtime.paint_workspace->cleanSourceFramebuffer();
    Framebuffer* work_dest = runtime.paint_workspace->workDestinationFramebuffer();
    if (!clean_source || !clean_source->isValid() ||
        !work_dest || !work_dest->isValid()) {
        return false;
    }
    const RasterIntRect full_rect{
        0,
        0,
        runtime.tiled_runtime->width(),
        runtime.tiled_runtime->height(),
    };
    GlHelpers::clearFramebuffer(*clean_source, 0.0f, 0.0f, 0.0f, 0.0f);
    GlHelpers::clearFramebuffer(*work_dest, 0.0f, 0.0f, 0.0f, 0.0f);
    if (!runtime.tiled_runtime->copyRectToFramebuffer(full_rect, *clean_source, full_rect)) {
        return false;
    }
    GlHelpers::blitFramebufferColor(
        *clean_source,
        0,
        0,
        clean_source->getWidth(),
        clean_source->getHeight(),
        *work_dest,
        0,
        0,
        work_dest->getWidth(),
        work_dest->getHeight(),
        GL_NEAREST);
    GlHelpers::bindDefaultFramebuffer();
    return true;
}

bool flush_paint_workspace_to_tiled_runtime(RasterLayerRuntimeState& runtime) {
    if (!runtime.paint_workspace || !runtime.paint_workspace->isValid()) {
        return true;
    }
    if (runtime.paint_workspace->usesBoundedWorkspace()) {
        return true;
    }
    if (!runtime.tiled_runtime) {
        runtime.tiled_runtime = std::make_unique<TiledRasterRuntime>();
    }
    if (!runtime.tiled_runtime->initialize(
            runtime.paint_workspace->getWidth(),
            runtime.paint_workspace->getHeight())) {
        return false;
    }
    const Framebuffer* clean_source = runtime.paint_workspace->cleanSourceFramebuffer();
    if (!clean_source || !clean_source->isValid()) {
        return false;
    }
    RasterIntRect dirty_rect = runtime.last_dirty_rect;
    if (raster_rect_empty(dirty_rect)) {
        dirty_rect = RasterIntRect{
            0,
            0,
            runtime.paint_workspace->getWidth(),
            runtime.paint_workspace->getHeight(),
        };
    }
    const bool copied = runtime.tiled_runtime->copyFramebufferRectToTiles(
        *clean_source,
        dirty_rect,
        dirty_rect);
    if (copied) {
        runtime.last_dirty_rect = RasterIntRect{};
    }
    return copied;
}

} // namespace AnimationAPP
