#include "rendering/composition/layer_mask_source_resolver.h"

#include "common/numeric_utils.h"
#include "project/composition.h"
#include "project/layer.h"
#include "rendering/composition/frame_cache.h"
#include "rendering/composition/frame_cache_key_builders.h"
#include "rendering/raster/raster_layer_source_resolver.h"
#include "rendering/raster/tiled_raster_runtime.h"

namespace AnimationAPP {

namespace {

std::uint64_t raster_source_desc_revision(const RasterLayerSourceResult& source) {
    if (!source.runtime_state || !source.runtime_state->tiled_runtime) {
        return source.layer ? source.layer->content_revision : 0u;
    }
    const TiledRasterRuntime& runtime = *source.runtime_state->tiled_runtime;
    std::uint64_t hash = kHashSeed64;
    hash = hash_combine(hash, runtime.instanceId());
    hash = hash_combine(hash, runtime.revision());
    hash = hash_combine(hash, static_cast<std::uint64_t>(runtime.tileCount()));
    hash = hash_combine(hash, runtime.tileCoordHash());
    return hash;
}

LayerCacheKeySource make_raster_key_source(
    const RasterLayerSourceResult& source,
    FrameTime frame,
    std::uint32_t quality_tier) {
    LayerCacheKeySource out;
    out.composition_id = source.identity.composition_id;
    out.layer_id = source.identity.layer_id;
    out.drawing_id = static_cast<std::uint32_t>(source.identity.drawing_id);
    out.frame = frame;
    out.quality_tier = quality_tier;
    out.layer = source.layer;
    out.source_desc_revision = hash_combine(
        raster_source_desc_revision(source),
        source.identity.drawing_id);
    return out;
}

} // namespace

bool layer_is_assigned_mask_source(
    const Composition& composition,
    std::uint32_t source_layer_id) {
    if (source_layer_id == 0u) {
        return false;
    }
    for (const Layer& layer : composition.layers) {
        for (const LayerMaskSlot& slot : layer.masks) {
            if (slot.source_layer_id == source_layer_id) {
                return true;
            }
        }
    }
    return false;
}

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
    std::vector<LayerMaskSourceInput>* out_mask_inputs) {
    if (!out_mask_inputs) {
        return false;
    }
    out_mask_inputs->clear();
    const std::vector<LayerMaskSlot> evaluated_slots =
        evaluate_layer_mask_slots(target_layer, frame);
    out_mask_inputs->reserve(evaluated_slots.size());

    for (const LayerMaskSlot& slot : evaluated_slots) {
        if (slot.source_layer_id == 0u) {
            continue;
        }
        const bool target_is_raster = raster_content(target_layer);
        if (!target_is_raster &&
            composition.active_layer_id != 0u &&
            slot.source_layer_id == composition.active_layer_id) {
            continue;
        }
        const Layer* source_layer =
            find_layer_by_id(composition, slot.source_layer_id);
        if (!source_layer ||
            (!target_is_raster && !source_layer->visible) ||
            !raster_content(*source_layer)) {
            continue;
        }

        RasterLayerSourceResult mask_source;
        if (!source_resolver.resolveLayer(
                composition,
                *source_layer,
                runtime_lookup,
                frame,
                &mask_source)) {
            continue;
        }

        const Framebuffer* resolved_mask_framebuffer = nullptr;
        if (!source_resolver.resolveCurrentFramebuffer(
                render_depth,
                mask_source,
                quality_tier,
                false,
                &resolved_mask_framebuffer)) {
            continue;
        }
        if (!resolved_mask_framebuffer || !resolved_mask_framebuffer->isValid()) {
            continue;
        }

        const Framebuffer* processed_mask_framebuffer = resolved_mask_framebuffer;
        const FrameCacheKey post_effect_key = make_post_effect_key(
            make_raster_key_source(mask_source, frame, quality_tier),
            *resolved_mask_framebuffer);
        if (!post_processor.process(
                LayerPostProcessRequest{
                    mask_source.layer,
                    frame,
                    &mask_source,
                    resolved_mask_framebuffer,
                    nullptr,
                    cache,
                    &post_effect_key,
                    nullptr,
                    nullptr,
                    composition.width,
                    composition.height,
                    composition.fps_num,
                    composition.fps_den,
                },
                &processed_mask_framebuffer,
                nullptr)) {
            continue;
        }
        if (!processed_mask_framebuffer || !processed_mask_framebuffer->isValid()) {
            continue;
        }

        out_mask_inputs->push_back(LayerMaskSourceInput{
            slot,
            processed_mask_framebuffer,
            mask_source.render_transform,
        });
    }
    return true;
}

} // namespace AnimationAPP
