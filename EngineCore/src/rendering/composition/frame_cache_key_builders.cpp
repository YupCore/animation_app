#include "rendering/composition/frame_cache_key_builders.h"

#include "common/numeric_utils.h"
#include "project/composition.h"
#include "project/layer.h"
#include "project/project_document.h"
#include "rendering/render_target_utils.h"

#include <algorithm>
#include <cstdint>
#include <vector>

namespace AnimationAPP {

namespace {

std::uint64_t hash_layer_mask_slots(
    const ProjectDocument& document,
    const Composition& composition,
    const Layer& layer) {
    std::uint64_t hash = kHashSeed64;
    hash = hash_combine(hash, static_cast<std::uint64_t>(layer.masks.size()));
    for (const LayerMaskSlot& slot : layer.masks) {
        hash = hash_combine(hash, slot.source_layer_id);
        hash = hash_combine(hash, slot.enabled ? 1u : 0u);
        hash = hash_combine(hash, slot.inverted ? 1u : 0u);
        hash = hash_combine(hash, static_cast<std::uint64_t>(slot.mode));
        hash = hash_combine(hash, float_bits(slot.opacity));
        hash = hash_combine(hash, float_bits(slot.feather_radius));
        const Layer* source = find_layer_by_id(composition, slot.source_layer_id);
        if (!source) {
            continue;
        }
        hash = hash_combine(hash, source->render_revision);
        hash = hash_combine(hash, source->transform_revision);
        hash = hash_combine(hash, source->content_revision);
        hash = hash_combine(hash, source->effect_stack.revision);
        if (const CompositionLayerContent* content = composition_content(*source)) {
            hash = hash_combine(hash, content->source_composition_id);
            const Composition* child =
                find_composition_by_id(document, content->source_composition_id);
            if (child) {
                hash = hash_combine(hash, child->render_revision);
            }
        }
    }
    return hash;
}

// Cheap "did anything structural change" signature for the layer_stack_revision.
// Two signatures compare equal if and only if the structural hash is guaranteed
// to be the same, so the cache can be validated without re-walking the keyframe
// / exposure data. Metadata-only structure changes are intentionally excluded
// from render cache keys.
std::uint64_t compute_layer_stack_structural_signature(
    const ProjectDocument& document,
    const Composition& composition) {
    std::uint64_t signature = kHashSeed64;
    signature = hash_combine(signature, composition.render_revision);
    for (const Layer& layer : composition.layers) {
        signature = hash_combine(signature, layer.id);
        signature = hash_combine(signature, static_cast<std::uint64_t>(layer.kind));
        signature = hash_combine(signature, layer.render_revision);
        signature = hash_combine(signature, layer.transform_revision);
        signature = hash_combine(signature, layer.content_revision);
        signature = hash_combine(signature, layer.effect_stack.revision);
        signature = hash_combine(
            signature,
            hash_layer_mask_slots(document, composition, layer));
        if (const CompositionLayerContent* content = composition_content(layer)) {
            signature = hash_combine(signature, content->source_composition_id);
            const Composition* source =
                find_composition_by_id(document, content->source_composition_id);
            if (source) {
                signature = hash_combine(signature, source->render_revision);
            }
        }
        if (const RasterLayer* raster = raster_content(layer)) {
            signature = hash_combine(signature, raster->drawing_token);
            signature = hash_combine(signature, raster->width);
            signature = hash_combine(signature, raster->height);
        }
        signature = hash_combine(
            signature,
            static_cast<std::uint64_t>(layer.source_instance_transforms.size()));
    }
    return signature;
}

std::uint64_t compute_layer_stack_structural_hash(
    const ProjectDocument& document,
    const Composition& composition,
    std::vector<std::uint32_t>& recursion_stack) {
    std::uint64_t hash = kHashSeed64;
    if (std::find(
            recursion_stack.begin(),
            recursion_stack.end(),
            composition.id) != recursion_stack.end()) {
        return hash_combine(hash, 0xffffffffffffffffull);
    }
    recursion_stack.push_back(composition.id);

    hash = hash_combine(hash, static_cast<std::uint64_t>(composition.layers.size()));
    for (const Layer& layer : composition.layers) {
        hash = hash_combine(hash, layer.id);
        hash = hash_combine(hash, static_cast<std::uint64_t>(layer.kind));
        hash = hash_combine(hash, layer.visible ? 1u : 0u);
        hash = hash_combine(
            hash,
            static_cast<std::uint64_t>(layer.blend_mode));
        hash = hash_combine(hash, float_bits(layer.opacity));
        hash = hash_combine(hash, float_bits(layer.transform.position[0]));
        hash = hash_combine(hash, float_bits(layer.transform.position[1]));
        hash = hash_combine(hash, float_bits(layer.transform.scale[0]));
        hash = hash_combine(hash, float_bits(layer.transform.scale[1]));
        hash = hash_combine(hash, float_bits(layer.transform.rotation_radians));
        hash = hash_combine(hash, float_bits(layer.transform.anchor[0]));
        hash = hash_combine(hash, float_bits(layer.transform.anchor[1]));
        hash = hash_combine(hash, static_cast<std::uint64_t>(layer.frame_range.start_frame));
        hash = hash_combine(hash, static_cast<std::uint64_t>(layer.frame_range.end_frame_exclusive));
        hash = hash_combine(hash, layer.render_revision);
        hash = hash_combine(hash, layer.transform_revision);
        hash = hash_combine(hash, layer.content_revision);
        hash = hash_combine(hash, hash_layer_mask_slots(document, composition, layer));
        hash = hash_combine(
            hash,
            static_cast<std::uint64_t>(layer.animation.channels.size()));
        for (const AnimationChannel& channel : layer.animation.channels) {
            hash = hash_combine(hash, static_cast<std::uint64_t>(channel.domain));
            hash = hash_combine(hash, channel.slot_index);
            hash = hash_combine(hash, channel.component_index);
            hash = hash_combine(
                hash,
                static_cast<std::uint64_t>(channel.keyframes.size()));
            for (const AnimationKeyframe& keyframe : channel.keyframes) {
                hash = hash_combine(
                    hash,
                    static_cast<std::uint64_t>(keyframe.frame.to_frame_units()));
                hash = hash_combine(hash, float_bits(keyframe.value));
                hash = hash_combine(
                    hash,
                    static_cast<std::uint64_t>(keyframe.interpolation));
                hash = hash_combine(
                    hash,
                    static_cast<std::uint64_t>(keyframe.in_tangent_mode));
                hash = hash_combine(
                    hash,
                    static_cast<std::uint64_t>(keyframe.out_tangent_mode));
                hash = hash_combine(
                    hash,
                    float_bits(keyframe.in_tangent_slope));
                hash = hash_combine(
                    hash,
                    float_bits(keyframe.out_tangent_slope));
                hash = hash_combine(
                    hash,
                    float_bits(keyframe.in_tangent_frame_delta));
                hash = hash_combine(
                    hash,
                    float_bits(keyframe.out_tangent_frame_delta));
            }
        }
        hash = hash_combine(hash, layer.effect_stack.revision);
        if (const RasterLayer* raster = raster_content(layer)) {
            hash = hash_combine(hash, raster->width);
            hash = hash_combine(hash, raster->height);
            hash = hash_combine(hash, raster->drawing_token);
            hash = hash_combine(hash, static_cast<std::uint64_t>(raster->exposures.size()));
            for (const ExposureSpan& exposure : raster->exposures) {
                hash = hash_combine(hash, static_cast<std::uint64_t>(exposure.start));
                hash = hash_combine(hash, static_cast<std::uint64_t>(exposure.length));
                hash = hash_combine(hash, exposure.drawing_id);
            }
        }
        hash = hash_combine(
            hash,
            static_cast<std::uint64_t>(layer.source_instance_transforms.size()));
        for (const auto& entry : layer.source_instance_transforms) {
            hash = hash_combine(hash, entry.first);
            hash = hash_combine(hash, float_bits(entry.second.position[0]));
            hash = hash_combine(hash, float_bits(entry.second.position[1]));
            hash = hash_combine(hash, float_bits(entry.second.scale[0]));
            hash = hash_combine(hash, float_bits(entry.second.scale[1]));
            hash = hash_combine(
                hash,
                float_bits(entry.second.rotation_radians));
            hash = hash_combine(hash, float_bits(entry.second.anchor[0]));
            hash = hash_combine(hash, float_bits(entry.second.anchor[1]));
        }
        if (const CompositionLayerContent* content = composition_content(layer)) {
            hash = hash_combine(hash, content->source_composition_id);
            const Composition* source =
                find_composition_by_id(document, content->source_composition_id);
            if (source) {
                hash = hash_combine(hash, source->render_revision);
                hash = hash_combine(
                    hash,
                    compute_layer_stack_structural_hash(
                        document,
                        *source,
                        recursion_stack));
            }
        }
    }
    recursion_stack.pop_back();
    return hash;
}

std::uint64_t apply_layer_stack_frame_overlay(
    const ProjectDocument& document,
    const Composition& composition,
    FrameTime frame,
    std::uint64_t structural_hash,
    std::vector<std::uint32_t>& recursion_stack,
    EvaluatedEffectsCache& evaluated_effects_cache) {
    if (structural_hash == 0u) {
        return 0u;
    }
    std::uint64_t hash = structural_hash;
    for (const Layer& layer : composition.layers) {
        if (const CompositionLayerContent* content = composition_content(layer)) {
            hash = hash_combine(hash, content->source_composition_id);
            hash = hash_combine(
                hash,
                static_cast<std::uint64_t>(frame.to_frame_units()));
            const Composition* source =
                find_composition_by_id(document, content->source_composition_id);
            if (source) {
                hash = hash_combine(hash, source->render_revision);
                hash = hash_combine(
                    hash,
                    build_layer_stack_revision(
                        document,
                        *source,
                        frame,
                        recursion_stack,
                        evaluated_effects_cache));
            }
        }
        if (!layer.effect_stack.has_enabled_effects()) {
            continue;
        }
        const std::vector<Effect>& evaluated_effects =
            evaluate_layer_effects_cached(evaluated_effects_cache, layer, frame);
        hash = hash_combine(
            hash,
            static_cast<std::uint64_t>(evaluated_effects.size()));
        for (const Effect& effect : evaluated_effects) {
            hash = hash_combine_string(hash, effect.effect_id);
            hash = hash_combine_string(hash, effect.version);
            hash = hash_combine_string(hash, effect.package_hash);
            hash = hash_combine(hash, effect.enabled ? 1u : 0u);
            hash = hash_combine(hash, effect.time_dependent ? 1u : 0u);
            hash = hash_combine(hash, effect.samples_previous ? 1u : 0u);
            for (const auto& parameter : effect.parameters) {
                hash = hash_combine_string(hash, parameter.first);
                hash = hash_combine(hash, hash_effect_parameter_value(parameter.second));
            }
        }
    }
    return hash;
}

} // namespace

std::uint64_t effect_revision_for_frame(
    const Layer& layer,
    FrameTime frame) {
    std::uint64_t hash = hash_combine(kHashSeed64, layer.effect_stack.revision);
    const std::vector<Effect> effects = evaluate_layer_effects(layer, frame);
    hash = hash_combine(hash, static_cast<std::uint64_t>(effects.size()));
    for (const Effect& effect : effects) {
        hash = hash_combine_string(hash, effect.effect_id);
        hash = hash_combine_string(hash, effect.version);
        hash = hash_combine_string(hash, effect.package_hash);
        hash = hash_combine(hash, effect.enabled ? 1u : 0u);
        hash = hash_combine(hash, effect.time_dependent ? 1u : 0u);
        hash = hash_combine(hash, effect.samples_previous ? 1u : 0u);
        for (const auto& parameter : effect.parameters) {
            hash = hash_combine_string(hash, parameter.first);
            hash = hash_combine(hash, hash_effect_parameter_value(parameter.second));
        }
    }
    return hash;
}

std::uint64_t build_layer_stack_revision(
    const ProjectDocument& document,
    const Composition& composition,
    FrameTime frame,
    std::vector<std::uint32_t>& recursion_stack,
    EvaluatedEffectsCache& evaluated_effects_cache) {
    const std::uint64_t signature = compute_layer_stack_structural_signature(
        document, composition);
    if (composition.cached_layer_stack_structural_valid &&
        composition.cached_layer_stack_structural_signature == signature) {
        return apply_layer_stack_frame_overlay(
            document,
            composition,
            frame,
            composition.cached_layer_stack_structural_hash,
            recursion_stack,
            evaluated_effects_cache);
    }
    std::vector<std::uint32_t> structural_recursion_stack;
    const std::uint64_t structural_hash = compute_layer_stack_structural_hash(
        document, composition, structural_recursion_stack);
    composition.cached_layer_stack_structural_hash = structural_hash;
    composition.cached_layer_stack_structural_signature = signature;
    composition.cached_layer_stack_structural_valid = true;
    return apply_layer_stack_frame_overlay(
        document,
        composition,
        frame,
        structural_hash,
        recursion_stack,
        evaluated_effects_cache);
}

std::uint64_t build_onion_skin_revision(const OnionSkinSettings& settings) {
    std::uint64_t hash = kHashSeed64;
    hash = hash_combine(hash, settings.enabled ? 1u : 0u);
    hash = hash_combine(hash, settings.previous_count);
    hash = hash_combine(hash, settings.next_count);
    hash = hash_combine(hash, static_cast<std::uint64_t>(settings.color_mode));
    hash = hash_combine(hash, settings.opacity_levels_enabled ? 1u : 0u);
    hash = hash_combine(hash, float_bits(settings.opacity_start));
    hash = hash_combine(hash, float_bits(settings.opacity_step));
    hash = hash_combine(hash, float_bits(settings.previous_tint_rgba[0]));
    hash = hash_combine(hash, float_bits(settings.previous_tint_rgba[1]));
    hash = hash_combine(hash, float_bits(settings.previous_tint_rgba[2]));
    hash = hash_combine(hash, float_bits(settings.previous_tint_rgba[3]));
    hash = hash_combine(hash, float_bits(settings.next_tint_rgba[0]));
    hash = hash_combine(hash, float_bits(settings.next_tint_rgba[1]));
    hash = hash_combine(hash, float_bits(settings.next_tint_rgba[2]));
    hash = hash_combine(hash, float_bits(settings.next_tint_rgba[3]));
    hash = hash_combine(hash, static_cast<std::uint64_t>(settings.sampling));
    return hash;
}

std::uint64_t build_composition_settings_revision(const Composition& composition) {
    std::uint64_t hash = kHashSeed64;
    hash = hash_combine(hash, composition.width);
    hash = hash_combine(hash, composition.height);
    hash = hash_combine(hash, composition.fps_num);
    hash = hash_combine(hash, composition.fps_den);
    hash = hash_combine(hash, composition.duration_frames);
    hash = hash_combine(hash, float_bits(composition.bg_rgba[0]));
    hash = hash_combine(hash, float_bits(composition.bg_rgba[1]));
    hash = hash_combine(hash, float_bits(composition.bg_rgba[2]));
    hash = hash_combine(hash, float_bits(composition.bg_rgba[3]));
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
    }
    return key;
}

} // namespace AnimationAPP
