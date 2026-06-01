#pragma once

#include "project/project_document.h"
#include "rendering/composition/composition_compositor.h"
#include "rendering/composition/composition_layer_source_resolver.h"
#include "rendering/composition/frame_cache.h"
#include "rendering/composition/layer_composite_pass.h"
#include "rendering/composition/raster_layer_source_resolver.h"
#include "rendering/gl/framebuffer.h"
#include "rendering/passes/effect_pass.h"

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
    EffectPass* m_effect_pass = nullptr;
    RasterLayerSourceResolver m_raster_source_resolver;
    CompositionLayerSourceResolver m_composition_source_resolver;
    CompositionCompositor m_compositor;
    Framebuffer m_effect_output;
    Framebuffer m_effect_scratch;
};

} // namespace AnimationAPP
