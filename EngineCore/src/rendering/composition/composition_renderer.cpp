#include "rendering/composition/composition_renderer.h"

#include "common/numeric_utils.h"
#include "common/log.h"
#include "rendering/color_space.h"
#include "rendering/frame_node_metadata.h"
#include "rendering/render_debug.h"
#include "rendering/render_target_desc.h"
#include "rendering/render_target_utils.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

namespace AnimationAPP {

namespace {

class RecursionStackScope {
public:
    RecursionStackScope(
        std::vector<std::uint32_t>& stack,
        std::uint32_t composition_id)
        : m_stack(stack) {
        if (std::find(m_stack.begin(), m_stack.end(), composition_id) != m_stack.end()) {
            return;
        }
        m_stack.push_back(composition_id);
        m_pushed = true;
    }

    ~RecursionStackScope() {
        if (m_pushed) {
            m_stack.pop_back();
        }
    }

    bool pushed() const {
        return m_pushed;
    }

private:
    std::vector<std::uint32_t>& m_stack;
    bool m_pushed = false;
};

std::size_t count_raster_layers(const Composition& composition) {
    return static_cast<std::size_t>(std::count_if(
        composition.layers.begin(),
        composition.layers.end(),
        [](const Layer& layer) {
            return raster_content(layer) != nullptr;
        }));
}

bool is_renderable_layer(const Layer& layer, FrameTime frame) {
    const EvaluatedLayerProperties properties =
        evaluate_layer_properties(layer, frame);
    return layer.visible &&
           properties.opacity > 0.0f &&
           (layer.kind == LayerKind::Raster ||
            layer.kind == LayerKind::Media ||
            layer.kind == LayerKind::Composition);
}

bool take_next_output_with_placement(
    std::vector<LayerRenderOutput>& outputs,
    std::size_t* cursor,
    LayerRenderOutputPlacement placement,
    const LayerRenderOutput** out_output) {
    if (!cursor || !out_output) {
        return false;
    }
    for (std::size_t i = *cursor; i < outputs.size(); ++i) {
        if (outputs[i].placement != placement) {
            continue;
        }
        *cursor = i + 1u;
        *out_output = &outputs[i];
        return true;
    }
    *out_output = nullptr;
    return true;
}

std::uint64_t build_layer_stack_revision(
    const ProjectDocument& document,
    const Composition& composition,
    FrameTime frame,
    std::vector<std::uint32_t>& recursion_stack,
    EvaluatedEffectsCache& evaluated_effects_cache);

namespace {

// Aggregates a cheap "did anything structural change" signature for the
// layer_stack_revision. Two signatures compare equal if and only if the
// structural hash is guaranteed to be the same, so the cache can be
// validated without re-walking the keyframe / exposure data. Metadata-only
// structure changes are intentionally excluded from render cache keys.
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
        signature = hash_combine(signature, layer.mask_stack_revision);
        signature = hash_combine(signature, layer.effect_stack.revision);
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
            static_cast<std::uint64_t>(layer.source_transform_overrides.size()));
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
        hash = hash_combine(hash, layer.mask_stack_revision);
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
            static_cast<std::uint64_t>(layer.source_transform_overrides.size()));
        for (const LayerSourceTransformOverride& entry :
             layer.source_transform_overrides) {
                hash = hash_combine(hash, entry.source_instance_id);
                hash = hash_combine(hash, float_bits(entry.transform.position[0]));
                hash = hash_combine(hash, float_bits(entry.transform.position[1]));
                hash = hash_combine(hash, float_bits(entry.transform.scale[0]));
                hash = hash_combine(hash, float_bits(entry.transform.scale[1]));
                hash = hash_combine(
                    hash,
                    float_bits(entry.transform.rotation_radians));
                hash = hash_combine(hash, float_bits(entry.transform.anchor[0]));
                hash = hash_combine(hash, float_bits(entry.transform.anchor[1]));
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
            hash = hash_combine(hash, static_cast<std::uint64_t>(effect.type));
            hash = hash_combine(hash, effect.enabled ? 1u : 0u);
            hash = hash_combine(hash, float_bits(effect.param0));
            hash = hash_combine(hash, float_bits(effect.param1));
            hash = hash_combine(hash, float_bits(effect.param2));
            hash = hash_combine(hash, float_bits(effect.param3));
        }
    }
    return hash;
}

} // namespace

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

RenderNodeKind render_node_kind_from_step(LayerStepKind kind) {
    switch (kind) {
    case LayerStepKind::RenderLayer:
        return RenderNodeKind::RenderLayer;
    case LayerStepKind::ApplyMask:
        return RenderNodeKind::ApplyMask;
    case LayerStepKind::ApplyEffects:
        return RenderNodeKind::ApplyEffects;
    case LayerStepKind::ApplyAdjustments:
        return RenderNodeKind::ApplyAdjustments;
    case LayerStepKind::CompositeItem:
        return RenderNodeKind::CompositeItem;
    }
    return RenderNodeKind::RenderLayer;
}

struct LayerExecutionState {
    std::vector<LayerRenderOutput> outputs;
    std::vector<LayerStepResult> steps;
    std::size_t output_cursor = 0u;
    std::size_t step_cursor = 0u;
};

struct RenderPlanExecutionContext {
    RenderPlanExecutionContext(
        const Composition& composition,
        FrameCache* cache,
        std::uint32_t quality_tier,
        FrameTime frame,
        const Framebuffer& output_target,
        std::size_t layer_count)
        : layer_cache(cache),
          layer_cache_quality_tier(quality_tier),
          layers(layer_count) {
        frame_plan.clear(RenderPlanInfo{
            composition.id,
            frame.frame_index,
            static_cast<std::uint32_t>(output_target.getWidth()),
            static_cast<std::uint32_t>(output_target.getHeight()),
        });
    }

    RenderPlan frame_plan;
    CompositionCompositor::Session composite_session;
    FrameCache* layer_cache = nullptr;
    std::uint32_t layer_cache_quality_tier = 0u;
    std::vector<LayerExecutionState> layers;
    const Framebuffer* final_output = nullptr;
};

} // namespace

CompositionRenderer::CompositionRenderer(
    LayerCompositePass* layer_composite_pass,
    EffectPass* effect_pass)
    : m_layer_composite_pass(layer_composite_pass),
      m_raster_source_resolver(layer_composite_pass),
      m_media_source_resolver(),
      m_compositor(layer_composite_pass),
      m_layer_post_processor(effect_pass, &m_evaluated_effects_cache),
      m_raster_layer_renderer(
          &m_raster_source_resolver,
          &m_layer_post_processor,
          &m_overlay_planner),
      m_composition_layer_renderer(
          &m_composition_source_resolver,
          &m_layer_post_processor),
      m_media_layer_renderer(
          &m_media_source_resolver,
          &m_layer_post_processor) {}

bool CompositionRenderer::initialize() {
    if (!m_layer_composite_pass) {
        ENGINE_LOG_ERROR("CompositionRenderer::initialize - layer composite pass missing");
        return false;
    }
    return m_compositor.initialize();
}

void CompositionRenderer::shutdown() {
    m_compositor.shutdown();
    m_layer_post_processor.shutdown();
    m_raster_source_resolver.shutdown();
    m_composition_source_resolver.shutdown();
    m_media_source_resolver.shutdown();
    m_rolling_preview_slot.destroy();
}

bool CompositionRenderer::ensureOutputSize(int width, int height) {
    return m_compositor.ensureOutputSize(width, height);
}

bool CompositionRenderer::renderComposition(
    const ProjectDocument& document,
    std::uint32_t composition_id,
    FrameTime frame,
    const RasterLayerRuntimeLookup& runtime_lookup) {
    CompositionRenderRequest request;
    request.document = &document;
    request.composition_id = composition_id;
    request.frame = frame;
    request.runtime_lookup = &runtime_lookup;
    request.quality_tier = 0u;
    request.cache_tier = FrameCacheTier::CompositionPreview;
    request.include_onion_skin = true;
    return renderDirect(request);
}

bool CompositionRenderer::renderDirect(
    const CompositionRenderRequest& request)
{
    if (!request.document || !request.runtime_lookup) {
        return false;
    }

    const Composition* composition = find_composition_by_id(
        *request.document,
        request.composition_id);
    if (!composition) {
        ENGINE_LOG_ERROR(
            "CompositionRenderer::renderComposition - composition %u not found",
            request.composition_id);
        return false;
    }
    if (!ensureOutputSize(
            static_cast<int>(composition->width),
            static_cast<int>(composition->height))) {
        ENGINE_LOG_ERROR("CompositionRenderer::renderComposition - failed to ensure output size");
        return false;
    }
    Framebuffer* output_target = m_compositor.outputTarget();
    if (!output_target) {
        ENGINE_LOG_ERROR("CompositionRenderer::renderComposition - compositor output target unavailable");
        return false;
    }
    const std::size_t scratch_depth_count =
        request.document->compositions.size() + 1u;
    m_compositor.reserveDepth(scratch_depth_count);
    m_composition_source_resolver.reserveDepth(scratch_depth_count);
    m_recursion_stack.clear();
    m_recursion_stack.reserve(scratch_depth_count);
    m_evaluated_effects_cache.clear();
    m_media_source_resolver.beginFrameResolve();
    if (!renderCompositionToTarget(
            *request.document,
            *composition,
            *request.runtime_lookup,
            nullptr,
            request.quality_tier,
            request.frame,
            *output_target,
            composition->layers.size(),
            request.include_onion_skin,
            false,
            glm::mat3(1.0f),
            nullptr,
            m_recursion_stack)) {
        return false;
    }
    return true;
}

bool CompositionRenderer::renderWithCache(
    FrameCache* cache,
    const CompositionRenderRequest& request) {
    if (!request.document || !request.runtime_lookup) {
        return false;
    }
    if (!cache || debug_force_render_enabled()) {
        return renderDirect(request);
    }

    const Composition* composition =
        find_composition_by_id(*request.document, request.composition_id);
    if (!composition) {
        ENGINE_LOG_ERROR(
            "CompositionRenderer::renderWithCache - composition %u not found",
            request.composition_id);
        return false;
    }
    if (composition->width == 0u || composition->height == 0u) {
        return false;
    }

    // Preview-pump fast path. The preview always advances frame_index, so
    // it cannot benefit from a per-frame cache hit; the cache key build
    // (structural signature, layer-stack revision, onion-skin hash) and
    // the find()/acquireWriteTarget() scans are pure overhead. Render
    // straight into a reusable rolling FBO and remember it as the current
    // output.
    if (request.preview_pump_bypass) {
        int slot_w = static_cast<int>(composition->width);
        int slot_h = static_cast<int>(composition->height);
        glm::mat3 target_to_composition(1.0f);
        if (request.responsive_preview &&
            request.preview_target_width > 0u &&
            request.preview_target_height > 0u &&
            request.preview_target_width <= composition->width &&
            request.preview_target_height <= composition->height) {
            slot_w = static_cast<int>(request.preview_target_width);
            slot_h = static_cast<int>(request.preview_target_height);
            target_to_composition[0][0] =
                static_cast<float>(composition->width) /
                static_cast<float>(slot_w);
            target_to_composition[1][1] =
                static_cast<float>(composition->height) /
                static_cast<float>(slot_h);
            if (playback_trace_enabled()) {
                ENGINE_LOG(
                    "[playback.trace] responsive_preview comp=%u frame=%lld target=%dx%d full=%ux%u scale=%.4f",
                    composition->id,
                    static_cast<long long>(request.frame.frame_index),
                    slot_w,
                    slot_h,
                    composition->width,
                    composition->height,
                    static_cast<double>(slot_w) /
                        static_cast<double>(composition->width));
            }
        } else if (request.responsive_preview && playback_trace_enabled()) {
            ENGINE_LOG(
                "[playback.trace] responsive_preview fallback=full_res reason=invalid_request comp=%u frame=%lld requested=%ux%u full=%ux%u",
                composition->id,
                static_cast<long long>(request.frame.frame_index),
                request.preview_target_width,
                request.preview_target_height,
                composition->width,
                composition->height);
        }
        if (!m_rolling_preview_slot.isValid() ||
            m_rolling_preview_slot.getWidth() != slot_w ||
            m_rolling_preview_slot.getHeight() != slot_h) {
            if (!ensure_framebuffer_target(
                    m_rolling_preview_slot,
                    "RollingPreviewSlot",
                    make_composition_output_desc(slot_w, slot_h))) {
                ENGINE_LOG_ERROR(
                    "CompositionRenderer::renderWithCache - failed to allocate rolling preview slot");
                return false;
            }
        }
        const std::size_t scratch_depth_count =
            request.document->compositions.size() + 1u;
        m_compositor.reserveDepth(scratch_depth_count);
        m_composition_source_resolver.reserveDepth(scratch_depth_count);
        m_recursion_stack.clear();
        m_recursion_stack.reserve(scratch_depth_count);
        m_revision_stack.clear();
        m_evaluated_effects_cache.clear();
        m_media_source_resolver.beginFrameResolve();
        if (!renderCompositionToTarget(
                *request.document,
                *composition,
                *request.runtime_lookup,
                nullptr,
                0u,
                request.frame,
                m_rolling_preview_slot,
                composition->layers.size(),
                true,
                true,
                target_to_composition,
                nullptr,
                m_recursion_stack)) {
            return false;
        }
        m_compositor.setCurrentOutput(&m_rolling_preview_slot);
        return true;
    }

    FrameCacheKey key;
    key.tier = request.cache_tier;
    key.composition_id = composition->id;
    key.frame_index = request.frame.to_frame_units();
    key.output_width = composition->width;
    key.output_height = composition->height;
    key.quality_tier = request.quality_tier;
    key.composition_revision = composition->render_revision;
    key.settings_revision = build_composition_settings_revision(*composition);
    m_revision_stack.clear();
    m_evaluated_effects_cache.clear();
    key.layer_stack_revision = build_layer_stack_revision(
        *request.document,
        *composition,
        request.frame,
        m_revision_stack,
        m_evaluated_effects_cache);
    key.onion_skin_revision = build_onion_skin_revision(composition->onion_skin);

    m_media_source_resolver.beginFrameResolve();
    Framebuffer* cached = cache->find(key);
    if (cached) {
        if (render_debug_enabled()) {
            const FrameCacheStats& stats = cache->stats();
            ENGINE_LOG(
                "[render.debug] CompositionRenderer::renderWithCache hit comp=%u frame=%lld hits=%llu misses=%llu stores=%llu invalidations=%llu current_bytes=%llu peak_bytes=%llu evicted_bytes=%llu",
                key.composition_id,
                static_cast<long long>(key.frame_index),
                static_cast<unsigned long long>(stats.hits),
                static_cast<unsigned long long>(stats.misses),
                static_cast<unsigned long long>(stats.stores),
                static_cast<unsigned long long>(stats.invalidations),
                static_cast<unsigned long long>(stats.current_bytes),
                static_cast<unsigned long long>(stats.peak_bytes),
                static_cast<unsigned long long>(stats.evicted_bytes));
        }
        m_compositor.setCurrentOutput(cached);
        return true;
    }

    if (render_debug_enabled()) {
        const FrameCacheStats& stats = cache->stats();
        ENGINE_LOG(
            "[render.debug] CompositionRenderer::renderWithCache miss comp=%u frame=%lld hits=%llu misses=%llu stores=%llu invalidations=%llu current_bytes=%llu peak_bytes=%llu evicted_bytes=%llu",
            key.composition_id,
            static_cast<long long>(key.frame_index),
            static_cast<unsigned long long>(stats.hits),
            static_cast<unsigned long long>(stats.misses),
            static_cast<unsigned long long>(stats.stores),
            static_cast<unsigned long long>(stats.invalidations),
            static_cast<unsigned long long>(stats.current_bytes),
            static_cast<unsigned long long>(stats.peak_bytes),
            static_cast<unsigned long long>(stats.evicted_bytes));
    }

    Framebuffer* write_target = cache->acquireWriteTarget(
        key,
        static_cast<int>(composition->width),
        static_cast<int>(composition->height));
    if (!write_target) {
        return renderDirect(request);
    }

    const std::size_t scratch_depth_count = request.document->compositions.size() + 1u;
    m_compositor.reserveDepth(scratch_depth_count);
    m_composition_source_resolver.reserveDepth(scratch_depth_count);
    m_revision_stack.clear();
    m_revision_stack.reserve(composition->layers.size() + scratch_depth_count);
    m_recursion_stack.clear();
    m_recursion_stack.reserve(scratch_depth_count);
    m_media_source_resolver.beginFrameResolve();
    if (!renderCompositionToTarget(
            *request.document,
            *composition,
            *request.runtime_lookup,
            cache,
            request.quality_tier,
            request.frame,
            *write_target,
            composition->layers.size(),
            request.include_onion_skin,
            true,
            glm::mat3(1.0f),
            nullptr,
            m_recursion_stack)) {
        return false;
    }
    cache->markFilled(key);
    return true;
}

bool CompositionRenderer::renderCompositionPrefixToTarget(
    const ProjectDocument& document,
    std::uint32_t composition_id,
    const RasterLayerRuntimeLookup& runtime_lookup,
    FrameTime frame,
    std::size_t layer_end_exclusive,
    Framebuffer& output_target) {
    const Composition* composition = find_composition_by_id(document, composition_id);
    if (!composition) {
        ENGINE_LOG_ERROR(
            "CompositionRenderer::renderCompositionPrefixToTarget - composition %u not found",
            composition_id);
        return false;
    }
    const std::size_t scratch_depth_count = document.compositions.size() + 1u;
    m_compositor.reserveDepth(scratch_depth_count);
    m_composition_source_resolver.reserveDepth(scratch_depth_count);
    m_recursion_stack.clear();
    m_recursion_stack.reserve(scratch_depth_count);
    m_media_source_resolver.beginFrameResolve();
    return renderCompositionToTarget(
        document,
        *composition,
        runtime_lookup,
        nullptr,
        0u,
        frame,
        output_target,
        std::min(layer_end_exclusive, composition->layers.size()),
        false,
        true,
        glm::mat3(1.0f),
        nullptr,
        m_recursion_stack);
}

bool CompositionRenderer::renderChildComposition(
    const CompositionChildRenderRequest& request,
    Framebuffer& output_target,
    const Framebuffer** out_final_output) {
    if (!request.document ||
        !request.composition ||
        !request.runtime_lookup ||
        !request.recursion_stack) {
        return false;
    }
    return renderCompositionToTarget(
        *request.document,
        *request.composition,
        *request.runtime_lookup,
        request.cache,
        request.quality_tier,
        request.frame,
        output_target,
        request.layer_end_exclusive,
        request.include_onion_skin,
        request.preserve_output_target,
        glm::mat3(1.0f),
        out_final_output,
        *request.recursion_stack);
}

bool CompositionRenderer::renderCompositionToTarget(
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
    const glm::mat3& target_to_composition,
    const Framebuffer** out_final_output,
    std::vector<std::uint32_t>& recursion_stack) {
    if (!m_layer_composite_pass) {
        return false;
    }
    if (!output_target.isValid()) {
        return false;
    }
    if (composition.duration_frames == 0u ||
        frame.frame_index < 0 ||
        frame.frame_index >= static_cast<std::int64_t>(composition.duration_frames)) {
        return false;
    }
    RecursionStackScope recursion_scope(recursion_stack, composition.id);
    if (!recursion_scope.pushed()) {
        ENGINE_LOG_ERROR(
            "CompositionRenderer::renderComposition - recursive composition reference at %u",
            composition.id);
        return false;
    }
    const std::size_t render_depth = recursion_stack.size() - 1u;

    const auto& bg = composition.bg_rgba;
    const glm::vec4 background =
        color_space::srgb_to_linear_rgba(glm::vec4(bg[0], bg[1], bg[2], bg[3]));
    if (render_debug_enabled()) {
        ENGINE_LOG(
            "[render.debug] CompositionRenderer::render composition=%u size=%ux%u layers=%zu raster_payloads=%zu output_fbo=%u output_size=%dx%d bg=(%.3f,%.3f,%.3f,%.3f)",
            composition.id,
            composition.width,
            composition.height,
            std::min(layer_end_exclusive, composition.layers.size()),
            count_raster_layers(composition),
            output_target.getID(),
            output_target.getWidth(),
            output_target.getHeight(),
            bg[0],
            bg[1],
            bg[2],
            bg[3]);
    }
    const std::size_t layer_count =
        std::min(layer_end_exclusive, composition.layers.size());
    RenderPlanExecutionContext execution(
        composition,
        layer_cache,
        layer_cache_quality_tier,
        frame,
        output_target,
        layer_count);
    if (!m_compositor.begin(
            output_target,
            background,
            render_depth,
            target_to_composition,
            &execution.composite_session)) {
        return false;
    }

    for (std::size_t layer_index = 0u; layer_index < layer_count; ++layer_index) {
        const Layer& layer = composition.layers[layer_index];
        if (!is_renderable_layer(layer, frame)) {
            continue;
        }

        LayerExecutionState& layer_state = execution.layers[layer_index];
        layer_state.outputs.clear();
        layer_state.steps.clear();
        layer_state.output_cursor = 0u;
        layer_state.step_cursor = 0u;

        if (layer.kind == LayerKind::Composition) {
            LayerRenderOutput composition_output;
            if (!m_composition_layer_renderer.renderLayer(
                    CompositionLayerRenderer::Request{
                        &document,
                        &composition,
                        &layer,
                        frame,
                        recursion_stack.size(),
                        &runtime_lookup,
                        execution.layer_cache,
                        execution.layer_cache_quality_tier,
                        &recursion_stack,
                        this,
                    },
                    &composition_output,
                    &layer_state.steps)) {
                return false;
            }
            if (composition_output.source_framebuffer) {
                layer_state.outputs.push_back(composition_output);
            }
        } else if (layer.kind == LayerKind::Media) {
            LayerRenderOutput media_output;
            if (!m_media_layer_renderer.renderLayer(
                    MediaLayerRenderer::Request{
                        &composition,
                        &layer,
                        frame,
                        execution.layer_cache,
                        execution.layer_cache_quality_tier,
                    },
                    &media_output,
                    &layer_state.steps)) {
                return false;
            }
            if (media_output.source_framebuffer) {
                layer_state.outputs.push_back(media_output);
            }
        } else if (layer.kind == LayerKind::Raster) {
            if (!m_raster_layer_renderer.renderLayer(
                    RasterLayerRenderer::Request{
                        &composition,
                        &layer,
                        &runtime_lookup,
                        frame,
                        render_depth,
                        include_onion_skin,
                        execution.layer_cache,
                        execution.layer_cache_quality_tier,
                    },
                    &layer_state.outputs,
                    &layer_state.steps)) {
                return false;
            }
        }

        for (; layer_state.step_cursor < layer_state.steps.size(); ++layer_state.step_cursor) {
            const LayerStepResult& step = layer_state.steps[layer_state.step_cursor];
            RenderNode& node = execution.frame_plan.append(
                render_node_kind_from_step(step.kind));
            node.layer_index = layer_index;
            node.composition_id = composition.id;
            node.layer_id = layer.id;
            node.layer_kind = layer.kind;
            node.output_placement = step.output_placement;
            node.from_cache = step.from_cache;

            writeSourceMetadata(step.input_framebuffer, &node.fb_metadata);

            if (step.kind != LayerStepKind::CompositeItem) {
                writeTargetMetadata(step.output_framebuffer, &node.fb_metadata);
                continue;
            }

            const LayerRenderOutput* output = nullptr;
            if (!take_next_output_with_placement(
                    layer_state.outputs,
                    &layer_state.output_cursor,
                    step.output_placement,
                    &output)) {
                return false;
            }
            if (!output) {
                continue;
            }
            if (!output->source_framebuffer || !output->source_framebuffer->isValid()) {
                ENGINE_LOG_ERROR(
                    "CompositionRenderer::renderComposition - invalid layer output for layer %u",
                    layer.id);
                return false;
            }
            const Texture* source_texture = output->source_framebuffer->getColorTexture();
            const GLuint layer_texture = source_texture ? source_texture->getID() : 0u;
            if (layer_texture == 0u) {
                ENGINE_LOG_ERROR(
                    "CompositionRenderer::renderComposition - missing layer texture for layer %u",
                    layer.id);
                return false;
            }

            writeSourceMetadata(output->source_framebuffer, &node.fb_metadata);
            writeTargetMetadata(execution.composite_session.current_target, &node.fb_metadata);

            if (!m_compositor.compositeTexture(
                    output->render_transform,
                    layer_texture,
                    output->tint_mode,
                    output->tint,
                    &execution.composite_session)) {
                ENGINE_LOG_ERROR(
                    "CompositionRenderer::renderComposition - composite failed for layer %u",
                    layer.id);
                return false;
            }
        }
    }

    m_compositor.finalize(
        preserve_output_target,
        output_target,
        &execution.composite_session,
        &execution.final_output);
    if (out_final_output) {
        *out_final_output = execution.final_output;
    }

    if (render_debug_enabled()) {
        const std::string executed_plan_dump = execution.frame_plan.debugDump();
        ENGINE_LOG("[render.debug] executed %s", executed_plan_dump.c_str());
    }

    if (render_depth == 0u) {
        m_render_plan = std::move(execution.frame_plan);
    }

    render_debug_log_gl_errors("CompositionRenderer::renderComposition");
    return true;
}

const Framebuffer* CompositionRenderer::currentOutput() const {
    return m_compositor.currentOutput();
}

const RenderPlan& CompositionRenderer::lastRenderPlan() const {
    return m_render_plan;
}

void CompositionRenderer::reloadMediaShaders() {
    ENGINE_LOG("CompositionRenderer::reloadMediaShaders - reloading media shaders");
    m_media_source_resolver.reloadShaders();
}

void CompositionRenderer::setPreviewFrameDropPolicy(bool allow_frame_drop) {
    m_media_source_resolver.setPreviewFrameDropPolicy(allow_frame_drop);
}

void CompositionRenderer::setPreviewPlaybackActive(bool active) {
    m_media_source_resolver.setPreviewPlaybackActive(active);
}

bool CompositionRenderer::hasPendingMediaDecodeWork() const {
    return m_media_source_resolver.hasPendingDecodeWork();
}

} // namespace AnimationAPP
