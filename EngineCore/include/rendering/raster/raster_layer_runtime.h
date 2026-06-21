#pragma once

#include "project/project_document.h"
#include "rendering/raster/brush_tool_state.h"
#include "rendering/raster/paint_layer_runtime.h"
#include "rendering/raster/raster_proxy_level.h"
#include "rendering/raster/tiled_raster_runtime.h"

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace AnimationAPP {

struct RasterRuntimeResidencyBudget {
    std::uint32_t max_active_workspaces = 1u;
    std::uint64_t max_full_res_bytes = 512ull * 1024ull * 1024ull;
    std::uint64_t max_proxy_bytes = 256ull * 1024ull * 1024ull;
};

struct RasterRuntimeResidencyStats {
    std::uint32_t active_workspaces = 0u;
    std::uint32_t resident_full_res_tiles = 0u;
    std::uint32_t resident_proxy_tiles = 0u;
    std::uint64_t active_workspace_bytes = 0u;
    std::uint64_t resident_full_res_bytes = 0u;
    std::uint64_t resident_proxy_bytes = 0u;
};

struct RasterLayerRuntimeState {
    DrawingId drawing_id = kInvalidDrawingId;
    std::uint32_t width = 0u;
    std::uint32_t height = 0u;
    bool has_cold_store_backing = false;
    bool payload_fully_hydrated = true;
    bool workspace_dirty = false;
    bool workspace_pending_flush = false;
    std::uint32_t loaded_tile_count = 0u;
    std::uint64_t last_use_tick = 0u;
    RasterIntRect last_dirty_rect;
    std::array<std::unique_ptr<TiledRasterRuntime>, 3u> proxy_runtimes;
    std::array<std::uint64_t, 3u> proxy_source_revisions{};
    std::unique_ptr<TiledRasterRuntime> tiled_runtime;
    std::unique_ptr<PaintLayerRuntime> paint_workspace;
};

struct RasterLayerBinding {
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    DrawingId drawing_id = kInvalidDrawingId;
    std::uint32_t runtime_index = 0u;
};

struct RasterLayerRuntimeKey {
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    DrawingId drawing_id = kInvalidDrawingId;
};

struct RasterLayerRuntimeLookup {
    const std::vector<RasterLayerBinding>* bindings = nullptr;
    const std::vector<RasterLayerRuntimeState>* runtime_states = nullptr;

    const RasterLayerRuntimeState* find(
        std::uint32_t composition_id,
        std::uint32_t layer_id) const {
        if (!bindings || !runtime_states) {
            return nullptr;
        }
        for (const RasterLayerBinding& binding : *bindings) {
            if (binding.composition_id != composition_id ||
                binding.layer_id != layer_id) {
                continue;
            }
            if (binding.runtime_index >= runtime_states->size()) {
                return nullptr;
            }
            return &(*runtime_states)[binding.runtime_index];
        }
        return nullptr;
    }

    const RasterLayerRuntimeState* find(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        DrawingId drawing_id) const {
        if (!bindings || !runtime_states) {
            return nullptr;
        }
        for (const RasterLayerBinding& binding : *bindings) {
            if (binding.composition_id != composition_id ||
                binding.layer_id != layer_id ||
                binding.drawing_id != drawing_id) {
                continue;
            }
            if (binding.runtime_index >= runtime_states->size()) {
                return nullptr;
            }
            return &(*runtime_states)[binding.runtime_index];
        }
        return nullptr;
    }

    const RasterLayerRuntimeState* findByDrawingId(DrawingId drawing_id) const {
        if (!runtime_states || drawing_id == kInvalidDrawingId) {
            return nullptr;
        }
        for (const RasterLayerRuntimeState& state : *runtime_states) {
            if (state.drawing_id == drawing_id) {
                return &state;
            }
        }
        return nullptr;
    }
};

class RasterLayerRuntimeTable {
public:
    RasterLayerRuntimeTable() = default;
    RasterLayerRuntimeTable(RasterLayerRuntimeTable&&) noexcept = default;
    RasterLayerRuntimeTable& operator=(RasterLayerRuntimeTable&&) noexcept = default;
    RasterLayerRuntimeTable(const RasterLayerRuntimeTable&) = delete;
    RasterLayerRuntimeTable& operator=(const RasterLayerRuntimeTable&) = delete;

    void clear();
    void shutdown();
    void backupAndReleaseGpuResourcesForPlatformBackup();
    void recreateGpuResourcesForContextRestore();

    bool rebuild(ProjectDocument& document);
    bool ensureActive(ProjectDocument& document);
    bool ensureActive(ProjectDocument& document, BrushToolState* brush_tool_state);
    bool ensureDrawingRuntime(
        const RasterLayerRuntimeKey& key,
        std::uint32_t width,
        std::uint32_t height);
    bool ensureDrawingRuntime(
        const RasterLayerRuntimeKey& key,
        std::uint32_t width,
        std::uint32_t height,
        BrushToolState* brush_tool_state);
    bool ensurePayloadRuntime(
        DrawingId drawing_id,
        std::uint32_t width,
        std::uint32_t height);
    bool acquireEditWorkspace(
        const RasterLayerRuntimeKey& key,
        std::uint32_t width,
        std::uint32_t height,
        BrushToolState* brush_tool_state);
    bool flushEditWorkspace(DrawingId drawing_id);
    bool releaseEditWorkspace(DrawingId drawing_id);

    PaintLayerRuntime* active(ProjectDocument& document);
    const PaintLayerRuntime* active(const ProjectDocument& document) const;
    RasterLayerRuntimeState* activeState(ProjectDocument& document);
    const RasterLayerRuntimeState* activeState(const ProjectDocument& document) const;
    RasterLayerRuntimeState* find(const RasterLayerRuntimeKey& key);
    const RasterLayerRuntimeState* find(const RasterLayerRuntimeKey& key) const;
    RasterLayerRuntimeState* findByDrawingId(DrawingId drawing_id);
    const RasterLayerRuntimeState* findByDrawingId(DrawingId drawing_id) const;
    bool transferRuntimeFrom(
        RasterLayerRuntimeTable& source,
        const RasterLayerRuntimeKey& source_key,
        const RasterLayerRuntimeKey& destination_key);
    void transferMatchingRuntimesFrom(RasterLayerRuntimeTable& source);

    RasterLayerRuntimeLookup lookup() const;
    std::size_t bindingCount() const { return m_bindings.size(); }
    std::size_t stateCount() const { return m_runtimeStates.size(); }
    void setResidencyBudget(const RasterRuntimeResidencyBudget& budget) {
        m_residencyBudget = budget;
    }
    const RasterRuntimeResidencyBudget& residencyBudget() const {
        return m_residencyBudget;
    }
    RasterRuntimeResidencyStats residencyStats() const;
    bool enforceResidencyBudget(DrawingId protected_drawing_id = kInvalidDrawingId);

private:
    std::vector<RasterLayerRuntimeState> m_runtimeStates;
    std::vector<RasterLayerBinding> m_bindings;
    RasterRuntimeResidencyBudget m_residencyBudget;
};

bool resolve_active_raster_drawing_id(
    const ProjectDocument& document,
    DrawingId* out_drawing_id);

std::size_t count_raster_runtime_entries(const ProjectDocument& document);

bool sync_paint_workspace_from_tiled_runtime(RasterLayerRuntimeState& runtime);
bool flush_paint_workspace_to_tiled_runtime(RasterLayerRuntimeState& runtime);

} // namespace AnimationAPP
