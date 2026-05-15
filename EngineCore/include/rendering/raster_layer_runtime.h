#pragma once

#include <cstdint>
#include <memory>
#include <vector>

namespace AnimationAPP {

class PaintLayerRuntime;

struct RasterLayerRuntimeState {
    std::uint32_t width = 0u;
    std::uint32_t height = 0u;
    std::unique_ptr<PaintLayerRuntime> paint_runtime;
};

struct RasterLayerBinding {
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    std::uint32_t payload_index = 0u;
    std::uint32_t runtime_index = 0u;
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
        std::uint32_t payload_index) const {
        if (!bindings || !runtime_states) {
            return nullptr;
        }
        for (const RasterLayerBinding& binding : *bindings) {
            if (binding.composition_id != composition_id ||
                binding.layer_id != layer_id ||
                binding.payload_index != payload_index) {
                continue;
            }
            if (binding.runtime_index >= runtime_states->size()) {
                return nullptr;
            }
            return &(*runtime_states)[binding.runtime_index];
        }
        return nullptr;
    }
};

} // namespace AnimationAPP
