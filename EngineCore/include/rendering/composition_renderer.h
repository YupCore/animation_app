#pragma once

#include "project/project_document.h"
#include "rendering/effect_pass.h"
#include "rendering/frame_cache.h"
#include "rendering/gl/framebuffer.h"
#include "rendering/layer_composite_pass.h"
#include "rendering/onion_skin_pass.h"
#include "rendering/raster_layer_runtime.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace AnimationAPP {

struct CompositionRenderRequest {
    const ProjectDocument* document = nullptr;
    std::uint32_t composition_id = 0u;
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
        const RasterLayerRuntimeLookup& runtime_lookup);
    bool renderWithCache(
        FrameCache* cache,
        const CompositionRenderRequest& request);
    bool renderCompositionPrefixToTarget(
        const ProjectDocument& document,
        std::uint32_t composition_id,
        const RasterLayerRuntimeLookup& runtime_lookup,
        std::size_t layer_end_exclusive,
        Framebuffer& output_target);

    const Framebuffer* currentOutput() const;

private:
    bool renderCompositionToTarget(
        const ProjectDocument& document,
        const Composition& composition,
        const RasterLayerRuntimeLookup& runtime_lookup,
        Framebuffer& output_target,
        std::size_t layer_end_exclusive,
        bool include_onion_skin,
        bool preserve_output_target,
        const Framebuffer** out_final_output);

    LayerCompositePass* m_layer_composite_pass = nullptr;
    OnionSkinPass* m_onion_skin_pass = nullptr;
    EffectPass* m_effect_pass = nullptr;
    Framebuffer m_output;
    Framebuffer m_composite_scratch;
    Framebuffer m_effect_output;
    Framebuffer m_effect_scratch;
    const Framebuffer* m_current_output = nullptr;
};

inline bool buildLayerCompositeStateForPayload(
    const Layer& layer,
    const Composition& composition,
    std::uint32_t payload_index,
    LayerCompositeState* out_state) {
    if (!out_state) {
        return false;
    }
    if (layer.kind != LayerKind::Raster) {
        return false;
    }
    if (payload_index >= composition.raster_layers.size()) {
        return false;
    }

    const RasterLayer& raster = composition.raster_layers[payload_index];
    if (raster.layer_id != layer.id || raster.width == 0u || raster.height == 0u) {
        return false;
    }

    out_state->layer_id = layer.id;
    out_state->opacity = std::clamp(layer.opacity, 0.0f, 1.0f);
    out_state->source_width = raster.width;
    out_state->source_height = raster.height;

    glm::mat3 translation_to_position(1.0f);
    translation_to_position[2][0] = layer.transform.position[0];
    translation_to_position[2][1] = layer.transform.position[1];

    glm::mat3 translation_to_center(1.0f);
    translation_to_center[2][0] =
        (static_cast<float>(composition.width) - static_cast<float>(raster.width)) * 0.5f;
    translation_to_center[2][1] =
        (static_cast<float>(composition.height) - static_cast<float>(raster.height)) * 0.5f;

    glm::mat3 translation_to_anchor(1.0f);
    translation_to_anchor[2][0] = layer.transform.anchor[0];
    translation_to_anchor[2][1] = layer.transform.anchor[1];

    const float c = std::cos(layer.transform.rotation_radians);
    const float s = std::sin(layer.transform.rotation_radians);
    glm::mat3 rotation(1.0f);
    rotation[0][0] = c;
    rotation[1][0] = -s;
    rotation[0][1] = s;
    rotation[1][1] = c;

    glm::mat3 scale(1.0f);
    scale[0][0] = layer.transform.scale[0];
    scale[1][1] = layer.transform.scale[1];

    glm::mat3 translation_from_anchor(1.0f);
    translation_from_anchor[2][0] = -layer.transform.anchor[0];
    translation_from_anchor[2][1] = -layer.transform.anchor[1];

    const glm::mat3 layer_to_composition =
        translation_to_center *
        translation_to_position *
        translation_to_anchor *
        rotation *
        scale *
        translation_from_anchor;

    const float determinant = glm::determinant(layer_to_composition);
    if (std::abs(determinant) <= std::numeric_limits<float>::epsilon()) {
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
        layer.payload_index,
        out_state);
}

} // namespace AnimationAPP
