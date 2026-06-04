#pragma once

#include "project/project_document.h"
#include "rendering/composition/composition_compositor.h"
#include "rendering/composition/composition_layer_renderer.h"
#include "rendering/composition/composition_layer_source_resolver.h"
#include "rendering/composition/frame_cache.h"
#include "rendering/composition/layer_post_processor.h"
#include "rendering/composition/layer_composite_pass.h"
#include "rendering/composition/render_plan.h"
#include "rendering/gl/framebuffer.h"
#include "rendering/layer_render_output.h"
#include "rendering/media/media_layer_renderer.h"
#include "rendering/media/media_source_resolver.h"
#include "rendering/overlays/overlay_planner.h"
#include "rendering/raster/raster_layer_renderer.h"
#include "rendering/raster/raster_layer_source_resolver.h"

#include <string>
#include <vector>

namespace AnimationAPP {

struct CompositionRenderRequest {
    const ProjectDocument* document = nullptr;
    std::uint32_t composition_id = 0u;
    FrameTime frame;
    const RasterLayerRuntimeLookup* runtime_lookup = nullptr;
    std::uint32_t quality_tier = 0u;
    // When true, renderWithCache skips the FrameCache key build and writes
    // into a private rolling-slot FBO owned by the renderer. Use this for
    // the preview pump, which always advances frame_index and never re-uses
    // a previous cache hit. Cache invalidators still need to mark the slot
    // dirty so the next render re-runs cleanly.
    bool preview_pump_bypass = false;
};

class CompositionRenderer : public CompositionChildRenderExecutor {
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
    const RenderPlan& lastRenderPlan() const;
    void reloadMediaShaders();

    // Mark the rolling preview slot dirty so the next preview-pump render
    // re-runs cleanly. Called by the cache invalidator chain when a
    // layer/composition edit happens while the preview-pump bypass is
    // active, so the bypass path does not serve stale pixels.
    void invalidateRollingPreviewSlot();
private:
    bool renderChildComposition(
        const CompositionChildRenderRequest& request,
        Framebuffer& output_target,
        const Framebuffer** out_final_output) override;
    bool renderCompositionToTarget(
        const ProjectDocument& document,
        const Composition& composition,
        const RasterLayerRuntimeLookup& runtime_lookup,
        FrameCache* layer_cache,
        std::uint32_t layer_cache_quality_tier,
        FrameTime frame,
        Framebuffer& output_target,
        std::size_t layer_end_exclusive,
        bool include_onion_skin,
        bool preserve_output_target,
        const Framebuffer** out_final_output,
        std::vector<std::uint32_t>& recursion_stack);

    LayerCompositePass* m_layer_composite_pass = nullptr;
    // Cache of evaluate_layer_effects() results, keyed on
    // (layer_id, frame_index, effect_stack_revision). Cleared once per
    // top-level render to bound memory while still covering all per-layer
    // callers inside a single frame. Declared before the renderers that
    // use it so the reference can be wired up at construction time.
    EvaluatedEffectsCache m_evaluated_effects_cache;
    RasterLayerSourceResolver m_raster_source_resolver;
    CompositionLayerSourceResolver m_composition_source_resolver;
    MediaSourceResolver m_media_source_resolver;
    CompositionCompositor m_compositor;
    LayerPostProcessor m_layer_post_processor;
    OverlayPlanner m_overlay_planner;
    RasterLayerRenderer m_raster_layer_renderer;
    CompositionLayerRenderer m_composition_layer_renderer;
    MediaLayerRenderer m_media_layer_renderer;
    RenderPlan m_render_plan;
    // Reusable scratch storage for layer-stack-revision and composition
    // recursion tracking. Hoisted from per-frame locals so the underlying
    // vector capacity survives across frames.
    std::vector<std::uint32_t> m_revision_stack;
    std::vector<std::uint32_t> m_recursion_stack;
    // Rolling preview slot used when the request opts into the
    // preview-pump bypass. Sized once per (width,height) and reused
    // across frames so the preview path never reallocates FBOs.
    Framebuffer m_rolling_preview_slot;
    bool m_rolling_preview_slot_dirty = true;
};

} // namespace AnimationAPP
