#pragma once

#include "project/layer.h"
#include "rendering/composition/frame_cache.h"
#include "rendering/gl/framebuffer.h"
#include "rendering/passes/effect_pass.h"
#include "rendering/raster/raster_layer_source_resolver.h"

namespace AnimationAPP {

struct LayerPostProcessRequest {
    const Layer* layer = nullptr;
    const RasterLayerSourceResult* raster_source = nullptr;
    const Framebuffer* source_framebuffer = nullptr;
    FrameCache* cache = nullptr;
    const FrameCacheKey* cache_key = nullptr;
};

class LayerPostProcessor {
public:
    explicit LayerPostProcessor(EffectPass* effect_pass = nullptr);

    bool process(
        const LayerPostProcessRequest& request,
        const Framebuffer** out_result_framebuffer);
    void shutdown();

private:
    bool applyMaskHook(
        const RasterLayerSourceResult& source,
        const Framebuffer** in_out_framebuffer) const;
    bool applyAdjustmentHook(
        const RasterLayerSourceResult& source,
        const Framebuffer& source_framebuffer) const;
    bool ensureEffectChainTargets(int width, int height);
    bool executeEffectChain(
        const Layer& layer,
        const Framebuffer& layer_source,
        const Framebuffer** out_effect_result);

    EffectPass* m_effect_pass = nullptr;
    Framebuffer m_effect_output;
    Framebuffer m_effect_scratch;
};

} // namespace AnimationAPP
