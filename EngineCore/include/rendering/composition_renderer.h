#pragma once

#include "project/project_document.h"
#include "rendering/effect_pass.h"
#include "rendering/frame_cache.h"
#include "rendering/gl/framebuffer.h"
#include "rendering/layer_transform_math.h"
#include "rendering/layer_composite_pass.h"
#include "rendering/onion_skin_pass.h"
#include "rendering/raster_layer_runtime.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace AnimationAPP {

struct CompositionRenderRequest {
    const ProjectDocument* document = nullptr;
    std::uint32_t composition_id = 0u;
    FrameTime frame;
    const RasterLayerRuntimeLookup* runtime_lookup = nullptr;
    std::uint32_t quality_tier = 0u;
};

class CompositionRenderer {
public:
    CompositionRenderer(
        LayerCompositePass* layer_composite_pass,
        OnionSkinPass* onion_skin_pass,
        EffectPass* effect_pass = nullptr);

    bool initialize();
    void shutdown();

    bool ensureOutputSize(int width, int height);
    bool renderComposition(
        const ProjectDocument& document,
        std::uint32_t composition_id,
        FrameTime frame,
        const RasterLayerRuntimeLookup& runtime_lookup);
    bool renderWithCache(
        FrameCache* cache,
        const CompositionRenderRequest& request);
    bool renderCompositionPrefixToTarget(
        const ProjectDocument& document,
        std::uint32_t composition_id,
        const RasterLayerRuntimeLookup& runtime_lookup,
        FrameTime frame,
        std::size_t layer_end_exclusive,
        Framebuffer& output_target);

    const Framebuffer* currentOutput() const;

private:
    bool renderCompositionToTarget(
        const ProjectDocument& document,
        const Composition& composition,
        const RasterLayerRuntimeLookup& runtime_lookup,
        FrameTime frame,
        Framebuffer& output_target,
        std::size_t layer_end_exclusive,
        bool include_onion_skin,
        bool preserve_output_target,
        const Framebuffer** out_final_output,
        std::vector<std::uint32_t>& recursion_stack);

    LayerCompositePass* m_layer_composite_pass = nullptr;
    OnionSkinPass* m_onion_skin_pass = nullptr;
    EffectPass* m_effect_pass = nullptr;
    Framebuffer m_output;
    std::vector<Framebuffer> m_composite_scratch_by_depth;
    Framebuffer m_effect_output;
    Framebuffer m_effect_scratch;
    std::vector<Framebuffer> m_composition_layer_output_by_depth;
    const Framebuffer* m_current_output = nullptr;
};

inline bool buildLayerCompositeStateForPayload(
    const Layer& layer,
    const Composition& composition,
    std::uint32_t raster_layer_index,
    LayerCompositeState* out_state) {
    if (!out_state) {
        return false;
    }
    if (layer.kind != LayerKind::Raster) {
        return false;
    }
    if (raster_layer_index >= composition.raster_layers.size()) {
        return false;
    }

    const RasterLayer& raster = composition.raster_layers[raster_layer_index];
    if (raster.layer_id != layer.id || raster.width == 0u || raster.height == 0u) {
        return false;
    }

    out_state->layer_id = layer.id;
    out_state->opacity = std::clamp(layer.opacity, 0.0f, 1.0f);
    out_state->source_width = raster.width;
    out_state->source_height = raster.height;

    glm::mat3 layer_to_composition(1.0f);
    if (!build_layer_to_composition_matrix(
            layer,
            composition,
            raster_layer_index,
            &layer_to_composition)) {
        return false;
    }
    out_state->composition_to_layer = glm::inverse(layer_to_composition);
    return true;
}

inline bool buildLayerCompositeState(
    const Layer& layer,
    const Composition& composition,
    LayerCompositeState* out_state) {
    return buildLayerCompositeStateForPayload(
        layer,
        composition,
        layer.raster_layer_index,
        out_state);
}

} // namespace AnimationAPP
