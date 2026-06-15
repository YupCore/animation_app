#pragma once

#include "rendering/composition/disk_frame_cache.h"
#include "rendering/composition/layer_mask_pass.h"
#include "project/layer.h"
#include "rendering/composition/frame_cache.h"
#include "gpu/framebuffer.h"
#include "rendering/layer_render_output.h"
#include "rendering/passes/effect_pass.h"
#include "rendering/raster/raster_layer_source_resolver.h"

#include <vector>

namespace AnimationAPP {

struct LayerMaskSourceInput {
    LayerMaskSlot slot;
    const Framebuffer* source_framebuffer = nullptr;
    LayerRenderTransform render_transform;
};

struct LayerPostProcessRequest {
    const Layer* layer = nullptr;
    FrameTime frame;
    const RasterLayerSourceResult* raster_source = nullptr;
    const Framebuffer* source_framebuffer = nullptr;
    FrameCache* cache = nullptr;
    const FrameCacheKey* cache_key = nullptr;
    const std::vector<LayerMaskSourceInput>* mask_sources = nullptr;
    const LayerRenderTransform* render_transform = nullptr;
};

struct LayerPostProcessStageResult {
    LayerStepKind kind = LayerStepKind::RenderLayer;
    const Framebuffer* input_framebuffer = nullptr;
    const Framebuffer* output_framebuffer = nullptr;
    bool from_cache = false;
    bool executed = false;
};

// MASK SYSTEM SEAM — render owner for the mask-apply stage.
// Phase 6 adds a focused mask-apply pass adjacent to this class (or as a
// private helper) that consumes the post-process output framebuffer and the
// resolved raster mask source coverage, then yields the masked layer
// framebuffer for `m_compositor.compositeTexture`. Phase 9 lifts to an
// ordered raster mask stack. The mask apply happens at the layer boundary
// before the parent composition composite — it must NOT be encoded as a
// parent-composite blend mode. See docs/mask_system_phase1_seams.md.
class LayerPostProcessor {
public:
    LayerPostProcessor(
        EffectPass* effect_pass = nullptr,
        EvaluatedEffectsCache* evaluated_effects_cache = nullptr);

    bool buildLayerContent(
        const LayerPostProcessRequest& request,
        const LayerRenderTransform& render_transform,
        std::vector<LayerStepResult>* out_steps);
    bool process(
        const LayerPostProcessRequest& request,
        const Framebuffer** out_result_framebuffer,
        std::vector<LayerStepResult>* out_steps);
    void shutdown();

private:
    bool tryLoadEffectResultFromDiskCacheOrLocal(
        const LayerPostProcessRequest& request,
        const Framebuffer* input_framebuffer,
        Framebuffer* cache_write_target,
        LayerPostProcessStageResult* out_stage);
    bool executeEffectStage(
        const LayerPostProcessRequest& request,
        const Framebuffer* input_framebuffer,
        LayerPostProcessStageResult* out_stage);
    bool executeMaskStage(
        const LayerPostProcessRequest& request,
        const Framebuffer* input_framebuffer,
        LayerPostProcessStageResult* out_stage);
    bool ensureEffectChainTargets(int width, int height);
    bool ensureMaskTarget(int width, int height);
    bool executeEffectChain(
        const Layer& layer,
        FrameTime frame,
        const Framebuffer& layer_source,
        bool* out_applied_effect,
        const Framebuffer** out_effect_result);

public:
    DiskFrameCache& diskCache() { return m_disk_cache; }
    const DiskFrameCache& diskCache() const { return m_disk_cache; }

private:
    EffectPass* m_effect_pass = nullptr;
    DiskFrameCache m_disk_cache;
    Framebuffer m_effect_output;
    Framebuffer m_effect_scratch;
    LayerMaskPass m_mask_pass;
    Framebuffer m_mask_output;
    Framebuffer m_mask_scratch;
    // Non-owning. When set, evaluate_layer_effects() lookups inside
    // executeEffectChain() are routed through this cache instead of
    // allocating a fresh vector per layer per frame.
    EvaluatedEffectsCache* m_evaluated_effects_cache = nullptr;
};

} // namespace AnimationAPP
