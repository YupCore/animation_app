#pragma once

#include "project/layer.h"
#include "rendering/composition/frame_cache.h"
#include "rendering/gl/framebuffer.h"
#include "rendering/render_target_desc.h"

namespace AnimationAPP {

// Per-layer effect revision used by all source cache keys. Pure function of
// the layer effect stack and the frame-evaluated effects; identical inputs
// produce identical hashes across raster / composition / media paths.
std::uint64_t effect_revision_for_frame(
    const Layer& layer,
    FrameTime frame);

// Common subset of identity fields that every LayerSource / PostEffectLayer
// key needs. Each layer type fills in the fields it knows about and leaves
// the rest zero.
struct LayerCacheKeySource {
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    std::uint32_t child_composition_id = 0u;
    std::uint32_t drawing_id = 0u;
    FrameTime frame;
    std::uint32_t quality_tier = 0u;
    const Layer* layer = nullptr;
    std::uint64_t source_desc_revision = 0u;
    std::uint64_t child_composition_revision = 0u;
};

FrameCacheKey make_layer_source_key(
    const LayerCacheKeySource& source,
    const Framebuffer& source_framebuffer);

inline FrameCacheKey make_post_effect_key(
    const LayerCacheKeySource& source,
    const Framebuffer& source_framebuffer) {
    FrameCacheKey key = make_layer_source_key(source, source_framebuffer);
    key.tier = FrameCacheTier::PostEffectLayer;
    return key;
}

} // namespace AnimationAPP
