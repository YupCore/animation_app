#pragma once

#include "project/composition.h"
#include "project/layer.h"
#include "project/project_document.h"
#include "rendering/composition/frame_cache.h"
#include "gpu/framebuffer.h"
#include "rendering/render_target_desc.h"

#include <cstdint>
#include <vector>

namespace AnimationAPP {

// Per-layer effect revision used by all source cache keys. Pure function of
// the layer effect stack and the frame-evaluated effects; identical inputs
// produce identical hashes across raster / composition / media paths.
std::uint64_t effect_revision_for_frame(
    const Layer& layer,
    FrameTime frame);

// Per-composition revisions used by the FrameCache key build. The renderer
// composes the layer-stack revision with the settings and onion-skin
// revisions into a single FrameCacheKey.
std::uint64_t build_layer_stack_revision(
    const ProjectDocument& document,
    const Composition& composition,
    FrameTime frame,
    std::vector<std::uint32_t>& recursion_stack,
    EvaluatedEffectsCache& evaluated_effects_cache);

std::uint64_t build_onion_skin_revision(const OnionSkinSettings& settings);

std::uint64_t build_composition_settings_revision(const Composition& composition);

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

FrameCacheKey make_post_effect_key(
    const LayerCacheKeySource& source,
    const Framebuffer& source_framebuffer);

} // namespace AnimationAPP
