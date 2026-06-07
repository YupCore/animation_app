#include "rendering/composition/frame_cache_key_builders.h"

#include "common/numeric_utils.h"
#include "project/layer.h"
#include "rendering/render_target_utils.h"

namespace AnimationAPP {

std::uint64_t effect_revision_for_frame(
    const Layer& layer,
    FrameTime frame) {
    std::uint64_t hash = hash_combine(kHashSeed64, layer.effect_stack.revision);
    const std::vector<Effect> effects = evaluate_layer_effects(layer, frame);
    hash = hash_combine(hash, static_cast<std::uint64_t>(effects.size()));
    for (const Effect& effect : effects) {
        hash = hash_combine(hash, static_cast<std::uint64_t>(effect.type));
        hash = hash_combine(hash, effect.enabled ? 1u : 0u);
        hash = hash_combine(hash, float_bits(effect.param0));
        hash = hash_combine(hash, float_bits(effect.param1));
        hash = hash_combine(hash, float_bits(effect.param2));
        hash = hash_combine(hash, float_bits(effect.param3));
    }
    return hash;
}

FrameCacheKey make_post_effect_key(
    const LayerCacheKeySource& source,
    const Framebuffer& source_framebuffer) {
    FrameCacheKey key;
    key.tier = FrameCacheTier::PostEffectLayer;
    key.composition_id = source.composition_id;
    key.layer_id = source.layer_id;
    key.drawing_id = source.drawing_id;
    key.child_composition_id = source.child_composition_id;
    key.frame_index = source.frame.to_frame_units();
    key.output_width = static_cast<std::uint32_t>(source_framebuffer.getWidth());
    key.output_height = static_cast<std::uint32_t>(source_framebuffer.getHeight());
    key.quality_tier = source.quality_tier;
    key.source_desc_revision = source.source_desc_revision;
    key.target_desc_revision = framebuffer_desc_revision(source_framebuffer);
    key.child_composition_revision = source.child_composition_revision;
    if (source.layer) {
        key.content_revision = source.layer->content_revision;
        key.effect_revision = effect_revision_for_frame(*source.layer, source.frame);
        key.mask_revision = source.layer->mask_stack_revision;
    }
    return key;
}

} // namespace AnimationAPP
