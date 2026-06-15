#pragma once

#include "project/frame_time.h"
#include "rendering/composition/layer_post_processor.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace AnimationAPP {

struct Composition;
struct Layer;
struct RasterLayerRuntimeLookup;
class FrameCache;
class LayerPostProcessor;
class RasterLayerSourceResolver;

bool layer_is_assigned_mask_source(
    const Composition& composition,
    std::uint32_t source_layer_id);

bool resolve_layer_mask_source_inputs(
    const Composition& composition,
    const Layer& target_layer,
    const RasterLayerRuntimeLookup& runtime_lookup,
    FrameTime frame,
    std::size_t render_depth,
    FrameCache* cache,
    std::uint32_t quality_tier,
    RasterLayerSourceResolver& source_resolver,
    LayerPostProcessor& post_processor,
    std::vector<LayerMaskSourceInput>* out_mask_inputs);

} // namespace AnimationAPP
