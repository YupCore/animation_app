#pragma once

#include "rendering/composition/disk_frame_cache.h"
#include "project/layer.h"
#include "rendering/composition/frame_cache.h"
#include "rendering/gl/framebuffer.h"
#include "rendering/layer_render_output.h"
#include "rendering/passes/effect_pass.h"
#include "rendering/raster/raster_layer_source_resolver.h"

#include <vector>

namespace AnimationAPP {

struct MediaLayerSourceResult;

struct LayerPostProcessRequest {
    const Layer* layer = nullptr;
    FrameTime frame;
    const RasterLayerSourceResult* raster_source = nullptr;
    const Framebuffer* source_framebuffer = nullptr;
    FrameCache* cache = nullptr;
    const FrameCacheKey* cache_key = nullptr;
    const MediaLayerSourceResult* media_source = nullptr;
};

struct LayerPostProcessStageResult {
    LayerStepKind kind = LayerStepKind::RenderLayer;
    const Framebuffer* input_framebuffer = nullptr;
    const Framebuffer* output_framebuffer = nullptr;
    bool from_cache = false;
    bool executed = false;
};

class LayerPostProcessor {
public:
    LayerPostProcessor(
        EffectPass* effect_pass = nullptr,
        EvaluatedEffectsCache* evaluated_effects_cache = nullptr);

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
    bool executeMaskStage(
        const LayerPostProcessRequest& request,
        const Framebuffer* input_framebuffer,
        LayerPostProcessStageResult* out_stage) const;
    bool executeEffectStage(
        const LayerPostProcessRequest& request,
        const Framebuffer* input_framebuffer,
        LayerPostProcessStageResult* out_stage);
    bool executeAdjustmentStage(
        const LayerPostProcessRequest& request,
        const Framebuffer* input_framebuffer,
        LayerPostProcessStageResult* out_stage) const;
    bool ensureEffectChainTargets(int width, int height);
    bool executeEffectChain(
        const Layer& layer,
        FrameTime frame,
        const Framebuffer& layer_source,
        bool* out_applied_effect,
        const Framebuffer** out_effect_result);

public:
    // B12 wiring: FrameCacheInvalidator needs a handle to the disk
    // cache so the invalidate path can drive budget cleanup in lock
    // step with the RAM cache. The disk cache is still owned here
    // (LayerPostProcessor is the sole production writer); this is a
    // non-owning accessor.
    DiskFrameCache& diskCache() { return m_disk_cache; }
    const DiskFrameCache& diskCache() const { return m_disk_cache; }

private:
    EffectPass* m_effect_pass = nullptr;
    DiskFrameCache m_disk_cache;
    Framebuffer m_effect_output;
    Framebuffer m_effect_scratch;
    // Non-owning. When set, evaluate_layer_effects() lookups inside
    // executeEffectChain() are routed through this cache instead of
    // allocating a fresh vector per layer per frame.
    EvaluatedEffectsCache* m_evaluated_effects_cache = nullptr;
};

} // namespace AnimationAPP
