#include "rendering/raster_layer_runtime.h"

#include "platform/log.h"
#include "rendering/paint_layer_runtime.h"

#include <algorithm>
#include <limits>

namespace AnimationAPP {

namespace {

bool raster_layer_entry_is_valid(const Composition& composition, const Layer& layer) {
    if (layer.kind != LayerKind::Raster) {
        return false;
    }
    if (layer.raster_layer_index >= composition.raster_layers.size()) {
        return false;
    }
    const RasterLayer& raster = composition.raster_layers[layer.raster_layer_index];
    if (raster.layer_id != layer.id) {
        return false;
    }
    return raster.width > 0u && raster.height > 0u;
}

bool ensure_runtime_dimensions(
    RasterLayerRuntimeState* runtime,
    std::uint32_t width,
    std::uint32_t height) {
    if (!runtime) {
        return false;
    }
    if (width > static_cast<std::uint32_t>((std::numeric_limits<int>::max)()) ||
        height > static_cast<std::uint32_t>((std::numeric_limits<int>::max)())) {
        ENGINE_LOG_ERROR("RasterLayerRuntimeTable - layer size too large for paint runtime");
        return false;
    }

    const bool needs_init =
        !runtime->paint_runtime ||
        runtime->width != width ||
        runtime->height != height;
    if (!needs_init) {
        return runtime->paint_runtime && runtime->paint_runtime->isValid();
    }

    if (!runtime->paint_runtime) {
        runtime->paint_runtime = std::make_unique<PaintLayerRuntime>();
    } else {
        runtime->paint_runtime->shutdown();
    }
    if (!runtime->paint_runtime->initialize(
            static_cast<int>(width),
            static_cast<int>(height))) {
        ENGINE_LOG_ERROR("RasterLayerRuntimeTable - failed to initialize paint runtime");
        return false;
    }
    runtime->width = width;
    runtime->height = height;
    return runtime->paint_runtime->isValid();
}

} // namespace

bool resolve_active_raster_payload_id(
    const ProjectDocument& document,
    std::uint32_t* out_payload_id) {
    if (!out_payload_id) {
        return false;
    }
    const Composition* composition = find_composition_by_id(
        document,
        document.active_composition_id);
    if (!composition) {
        return false;
    }
    const Layer* layer = find_layer_by_id(*composition, composition->active_layer_id);
    if (!layer || layer->kind != LayerKind::Raster || !layer->visible) {
        return false;
    }
    if (!layer->frame_range.contains(composition->active_frame)) {
        return false;
    }
    if (layer->raster_layer_index >= composition->raster_layers.size()) {
        return false;
    }
    const RasterLayer& canonical = composition->raster_layers[layer->raster_layer_index];
    if (canonical.layer_id != layer->id ||
        canonical.width == 0u ||
        canonical.height == 0u) {
        return false;
    }
    std::uint32_t payload_id = kInvalidRasterPayloadId;
    if (!resolve_raster_payload_for_frame(
            canonical,
            composition->active_frame,
            canonical.exposure_mode,
            &payload_id)) {
        return false;
    }
    if (payload_id == kInvalidRasterPayloadId) {
        return false;
    }
    *out_payload_id = payload_id;
    return true;
}

std::size_t count_raster_runtime_entries(const ProjectDocument& document) {
    std::size_t count = 0u;
    for (const Composition& composition : document.compositions) {
        for (const Layer& layer : composition.layers) {
            if (!raster_layer_entry_is_valid(composition, layer)) {
                continue;
            }
            std::vector<std::uint32_t> payload_ids;
            const RasterLayer& canonical = composition.raster_layers[layer.raster_layer_index];
            for (const RasterLayer::RasterFrameExposure& exposure : canonical.exposures) {
                if (exposure.payload_id == kInvalidRasterPayloadId) {
                    continue;
                }
                if (std::find(
                        payload_ids.begin(),
                        payload_ids.end(),
                        exposure.payload_id) == payload_ids.end()) {
                    payload_ids.push_back(exposure.payload_id);
                }
            }
            count += payload_ids.size();
        }
    }
    return count;
}

void RasterLayerRuntimeTable::clear() {
    m_runtimeStates.clear();
    m_bindings.clear();
}

void RasterLayerRuntimeTable::shutdown() {
    for (RasterLayerRuntimeState& runtime_state : m_runtimeStates) {
        if (!runtime_state.paint_runtime) {
            continue;
        }
        runtime_state.paint_runtime->shutdown();
        runtime_state.paint_runtime.reset();
    }
    clear();
}

void RasterLayerRuntimeTable::backupAndReleaseGpuResourcesForContextLoss() {
    for (RasterLayerRuntimeState& runtime_state : m_runtimeStates) {
        if (!runtime_state.paint_runtime) {
            continue;
        }
        runtime_state.paint_runtime->backup();
        runtime_state.paint_runtime->releaseGpuResourcesForContextLoss();
    }
}

void RasterLayerRuntimeTable::recreateGpuResourcesForContextRestore() {
    for (RasterLayerRuntimeState& runtime_state : m_runtimeStates) {
        if (!runtime_state.paint_runtime) {
            continue;
        }
        runtime_state.paint_runtime->onResourcesRecreated();
    }
}

RasterLayerRuntimeState* RasterLayerRuntimeTable::find(
    const RasterLayerRuntimeKey& key) {
    for (const RasterLayerBinding& binding : m_bindings) {
        if (binding.composition_id != key.composition_id ||
            binding.layer_id != key.layer_id ||
            binding.payload_id != key.payload_id) {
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
            binding.payload_id != key.payload_id) {
            continue;
        }
        if (binding.runtime_index >= m_runtimeStates.size()) {
            return nullptr;
        }
        return &m_runtimeStates[binding.runtime_index];
    }
    return nullptr;
}

bool RasterLayerRuntimeTable::rebuild(ProjectDocument& document) {
    std::vector<RasterLayerRuntimeState> rebuilt_runtime_states;
    std::vector<RasterLayerBinding> rebuilt_bindings;

    for (Composition& composition : document.compositions) {
        for (Layer& layer : composition.layers) {
            if (!raster_layer_entry_is_valid(composition, layer)) {
                if (layer.kind == LayerKind::Raster) {
                    ENGINE_LOG_ERROR(
                        "RasterLayerRuntimeTable::rebuild - invalid raster layer entry (composition=%u layer=%u)",
                        composition.id,
                        layer.id);
                    return false;
                }
                if (layer.raster_layer_index != (std::numeric_limits<std::uint32_t>::max)()) {
                    ENGINE_LOG_ERROR(
                        "RasterLayerRuntimeTable::rebuild - non-raster layer has raster layer index (composition=%u layer=%u)",
                        composition.id,
                        layer.id);
                    return false;
                }
                continue;
            }

            const RasterLayer& canonical = composition.raster_layers[layer.raster_layer_index];
            std::vector<std::uint32_t> payload_ids;
            for (const RasterLayer::RasterFrameExposure& exposure : canonical.exposures) {
                if (exposure.payload_id == kInvalidRasterPayloadId) {
                    continue;
                }
                if (std::find(
                        payload_ids.begin(),
                        payload_ids.end(),
                        exposure.payload_id) == payload_ids.end()) {
                    payload_ids.push_back(exposure.payload_id);
                }
            }

            for (const std::uint32_t payload_id : payload_ids) {
                if (canonical.layer_id != layer.id ||
                    canonical.width == 0u ||
                    canonical.height == 0u) {
                    ENGINE_LOG_ERROR(
                        "RasterLayerRuntimeTable::rebuild - invalid raster payload binding (composition=%u layer=%u payload=%u)",
                        composition.id,
                        layer.id,
                        payload_id);
                    return false;
                }

                const RasterLayerRuntimeKey key{composition.id, layer.id, payload_id};
                RasterLayerRuntimeState runtime_state;
                RasterLayerRuntimeState* old_state = find(key);
                if (old_state && old_state->paint_runtime) {
                    runtime_state.width = old_state->width;
                    runtime_state.height = old_state->height;
                    runtime_state.paint_runtime = std::move(old_state->paint_runtime);
                } else {
                    runtime_state.width = canonical.width;
                    runtime_state.height = canonical.height;
                }

                const std::uint32_t runtime_index =
                    static_cast<std::uint32_t>(rebuilt_runtime_states.size());
                rebuilt_runtime_states.push_back(std::move(runtime_state));

                RasterLayerBinding binding;
                binding.composition_id = composition.id;
                binding.layer_id = layer.id;
                binding.payload_id = payload_id;
                binding.runtime_index = runtime_index;
                rebuilt_bindings.push_back(binding);
            }
        }
    }

    m_runtimeStates = std::move(rebuilt_runtime_states);
    m_bindings = std::move(rebuilt_bindings);
    return true;
}

bool RasterLayerRuntimeTable::ensurePayloadRuntime(
    const RasterLayerRuntimeKey& key,
    std::uint32_t width,
    std::uint32_t height) {
    RasterLayerRuntimeState* runtime = find(key);
    return ensure_runtime_dimensions(runtime, width, height);
}

bool RasterLayerRuntimeTable::ensureActive(ProjectDocument& document) {
    const std::size_t expected_binding_count = count_raster_runtime_entries(document);
    if ((m_bindings.empty() || m_bindings.size() != expected_binding_count) &&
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
    if (active_layer->kind != LayerKind::Raster ||
        !active_layer->visible ||
        !active_layer->frame_range.contains(active_composition->active_frame)) {
        return true;
    }
    if (active_layer->raster_layer_index >= active_composition->raster_layers.size()) {
        return false;
    }
    RasterLayer& active_raster =
        active_composition->raster_layers[active_layer->raster_layer_index];
    if (active_raster.layer_id != active_layer->id ||
        active_raster.width == 0u ||
        active_raster.height == 0u) {
        return false;
    }

    std::uint32_t active_payload_id = 0u;
    if (!resolve_active_raster_payload_id(document, &active_payload_id)) {
        return true;
    }

    const RasterLayerRuntimeKey key{
        document.active_composition_id,
        active_composition->active_layer_id,
        active_payload_id,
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

    return ensurePayloadRuntime(key, active_raster.width, active_raster.height);
}

PaintLayerRuntime* RasterLayerRuntimeTable::active(ProjectDocument& document) {
    std::uint32_t active_payload_id = 0u;
    if (!resolve_active_raster_payload_id(document, &active_payload_id)) {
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
        active_payload_id,
    };
    RasterLayerRuntimeState* state = find(key);
    return state ? state->paint_runtime.get() : nullptr;
}

const PaintLayerRuntime* RasterLayerRuntimeTable::active(
    const ProjectDocument& document) const {
    std::uint32_t active_payload_id = 0u;
    if (!resolve_active_raster_payload_id(document, &active_payload_id)) {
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
        active_payload_id,
    };
    const RasterLayerRuntimeState* state = find(key);
    return state ? state->paint_runtime.get() : nullptr;
}

RasterLayerRuntimeLookup RasterLayerRuntimeTable::lookup() const {
    RasterLayerRuntimeLookup result;
    result.bindings = &m_bindings;
    result.runtime_states = &m_runtimeStates;
    return result;
}

} // namespace AnimationAPP
