#include "rendering/composition/layer_post_processor.h"

#include "gpu/gl_helpers.h"
#include "rendering/render_debug.h"
#include "rendering/render_target_desc.h"
#include "rendering/render_target_utils.h"

#include <glm.hpp>

namespace AnimationAPP {

namespace {

void append_stage_step(
    std::vector<LayerStepResult>* steps,
    const LayerPostProcessStageResult& stage) {
    if (!steps || !stage.executed) {
        return;
    }
    steps->push_back(LayerStepResult{
        stage.kind,
        LayerRenderOutputPlacement::LayerContent,
        stage.input_framebuffer,
        stage.output_framebuffer,
        stage.from_cache,
        LayerRenderTransform{},
        BlendMode::Normal,
    });
}

bool has_effect_stage(const LayerPostProcessRequest& request) {
    return request.layer &&
           request.layer->effect_stack.has_enabled_effects();
}

bool has_mask_stage(const LayerPostProcessRequest& request) {
    if (!request.mask_sources) {
        return false;
    }
    for (const LayerMaskSourceInput& mask_source : *request.mask_sources) {
        if (mask_source.slot.source_layer_id != 0u &&
            mask_source.slot.enabled &&
            mask_source.slot.mode != LayerMaskMode::None) {
            return true;
        }
    }
    return false;
}

// Returns true when the raster source's paint workspace is currently
// mid-stroke. Only raster layers have a paint workspace; media and
// composition layers return false. Used to skip the disk cache store
// while the user is actively painting, so we don't persist a
// per-stroke effect result that the next frame will invalidate.
bool raster_source_is_being_drawn(const LayerPostProcessRequest& request) {
    if (!request.raster_source) {
        return false;
    }
    const RasterLayerRuntimeState* runtime = request.raster_source->runtime_state;
    if (!runtime || !runtime->paint_workspace) {
        return false;
    }
    return runtime->paint_workspace->isDrawing();
}

} // namespace

LayerPostProcessor::LayerPostProcessor(
    EffectPass* effect_pass,
    EvaluatedEffectsCache* evaluated_effects_cache)
    : m_effect_pass(effect_pass),
      m_disk_cache(),
      m_evaluated_effects_cache(evaluated_effects_cache) {}

bool LayerPostProcessor::buildLayerContent(
    const LayerPostProcessRequest& request,
    const LayerRenderTransform& render_transform,
    std::vector<LayerStepResult>* out_steps) {
    if (!out_steps ||
        !request.source_framebuffer ||
        !request.source_framebuffer->isValid()) {
        return false;
    }

    out_steps->push_back(LayerStepResult{
        LayerStepKind::RenderLayer,
        LayerRenderOutputPlacement::LayerContent,
        nullptr,
        request.source_framebuffer,
        false,
        LayerRenderTransform{},
        BlendMode::Normal,
    });

    LayerPostProcessRequest process_request = request;
    process_request.render_transform = &render_transform;
    const Framebuffer* processed_source = nullptr;
    if (!process(process_request, &processed_source, out_steps)) {
        return false;
    }
    if (!processed_source || !processed_source->isValid()) {
        return false;
    }

    out_steps->push_back(LayerStepResult{
        LayerStepKind::CompositeItem,
        LayerRenderOutputPlacement::LayerContent,
        nullptr,
        processed_source,
        false,
        render_transform_for_source_framebuffer(
            render_transform,
            *processed_source),
        request.layer->blend_mode,
    });
    return true;
}

bool LayerPostProcessor::process(
    const LayerPostProcessRequest& request,
    const Framebuffer** out_result_framebuffer,
    std::vector<LayerStepResult>* out_steps) {
    if (!out_result_framebuffer) {
        return false;
    }
    *out_result_framebuffer = nullptr;

    if (!request.layer ||
        !request.source_framebuffer ||
        !request.source_framebuffer->isValid()) {
        return false;
    }

    const Framebuffer* current_source = request.source_framebuffer;
    LayerPostProcessStageResult stage;
    if (!executeEffectStage(request, current_source, &stage)) {
        return false;
    }
    append_stage_step(out_steps, stage);
    if (stage.executed) {
        current_source = stage.output_framebuffer;
    }

    if (!executeMaskStage(request, current_source, &stage)) {
        return false;
    }
    append_stage_step(out_steps, stage);
    if (stage.executed) {
        current_source = stage.output_framebuffer;
    }

    *out_result_framebuffer = current_source;
    return true;
}

void LayerPostProcessor::shutdown() {
    m_disk_cache.shutdown();
    m_effect_output.destroy();
    m_effect_scratch.destroy();
    m_mask_output.destroy();
    m_mask_scratch.destroy();
    m_mask_pass.shutdown();
}

// Tries to load the post-effect framebuffer for the request's cache key
// from the on-disk cache.
//
// Contract for the returned framebuffer:
//   - When `cache_write_target` is non-null, the disk payload is decoded
//     into that target. That target is owned by the FrameCache and is
//     subject to the cache's LRU/eviction policy; the caller must finish
//     using it before the next render tick can replace it.
//   - When `cache_write_target` is null, the payload is decoded into
//     `m_effect_output`, which is owned by this LayerPostProcessor for
//     the post-processor's lifetime and is NOT subject to cache eviction.
//
// `markFilled` is called on the FrameCache (when both a cache and a key
// are present) so the cache LRU reflects that the entry was just used,
// preventing it from being evicted between this render and the next.
bool LayerPostProcessor::tryLoadEffectResultFromDiskCacheOrLocal(
    const LayerPostProcessRequest& request,
    const Framebuffer* input_framebuffer,
    Framebuffer* cache_write_target,
    LayerPostProcessStageResult* out_stage) {
    if (!request.cache_key ||
        !out_stage ||
        !input_framebuffer ||
        !input_framebuffer->isValid()) {
        return false;
    }

    Framebuffer* disk_target = cache_write_target;
    if (!disk_target) {
        if (!ensureEffectChainTargets(
                input_framebuffer->getWidth(),
                input_framebuffer->getHeight())) {
            return false;
        }
        disk_target = &m_effect_output;
    }

    if (!m_disk_cache.loadInto(*request.cache_key, *disk_target)) {
        return false;
    }
    if (request.cache) {
        request.cache->markFilled(*request.cache_key);
    }
    out_stage->output_framebuffer = disk_target;
    out_stage->from_cache = true;
    return true;
}

bool LayerPostProcessor::executeEffectStage(
    const LayerPostProcessRequest& request,
    const Framebuffer* input_framebuffer,
    LayerPostProcessStageResult* out_stage) {
    if (!out_stage || !input_framebuffer || !input_framebuffer->isValid()) {
        return false;
    }
    *out_stage = {};
    if (!has_effect_stage(request)) {
        return true;
    }

    out_stage->kind = LayerStepKind::ApplyEffects;
    out_stage->input_framebuffer = input_framebuffer;
    out_stage->executed = true;

    const bool force_full_render = debug_force_render_enabled();
    Framebuffer* cache_write_target = nullptr;
    if (!force_full_render && request.cache && request.cache_key) {
        if (Framebuffer* cached = request.cache->find(*request.cache_key)) {
            out_stage->output_framebuffer = cached;
            out_stage->from_cache = true;
            return true;
        }
        cache_write_target = request.cache->acquireWriteTarget(
            *request.cache_key,
            input_framebuffer->getWidth(),
            input_framebuffer->getHeight());
    }
    if (!force_full_render &&
        tryLoadEffectResultFromDiskCacheOrLocal(
            request,
            input_framebuffer,
            cache_write_target,
            out_stage)) {
        return true;
    }

    const Framebuffer* effect_result = nullptr;
    bool applied_effect = false;
    if (!executeEffectChain(
            *request.layer,
            request.frame,
            *input_framebuffer,
            &applied_effect,
            &effect_result)) {
        return false;
    }
    if (!effect_result || !effect_result->isValid()) {
        return false;
    }

    const Framebuffer* stage_output = effect_result;
    if (!force_full_render && request.cache_key && cache_write_target) {
        if (GlHelpers::copyFramebufferColor(*effect_result, *cache_write_target)) {
            request.cache->markFilled(*request.cache_key);
            stage_output = cache_write_target;
            // C7: telemetry reports the cache as effective for any render
            // that just populated it, not only for RAM/disk hits.
            out_stage->from_cache = true;
        }
    }
    // C2: skip the disk store while the user is mid-stroke. The in-RAM
    // cache key changes every paint frame, so persisting it just
    // guarantees the next render will throw the disk entry away.
    if (!force_full_render &&
        applied_effect &&
        request.cache &&
        request.cache_key &&
        !raster_source_is_being_drawn(request)) {
        m_disk_cache.store(*request.cache_key, *stage_output);
    }

    out_stage->output_framebuffer = stage_output;
    return true;
}

bool LayerPostProcessor::executeMaskStage(
    const LayerPostProcessRequest& request,
    const Framebuffer* input_framebuffer,
    LayerPostProcessStageResult* out_stage) {
    if (!out_stage || !input_framebuffer || !input_framebuffer->isValid()) {
        return false;
    }
    *out_stage = {};
    if (!has_mask_stage(request)) {
        return true;
    }
    if (!request.render_transform ||
        !request.mask_sources ||
        !ensureMaskTarget(
            input_framebuffer->getWidth(),
            input_framebuffer->getHeight())) {
        return false;
    }

    out_stage->kind = LayerStepKind::ApplyMask;
    out_stage->input_framebuffer = input_framebuffer;
    const LayerMaskSourceInput* first_active_mask = nullptr;
    for (const LayerMaskSourceInput& mask_source : *request.mask_sources) {
        if (mask_source.slot.source_layer_id != 0u &&
            mask_source.slot.enabled &&
            mask_source.slot.mode != LayerMaskMode::None) {
            first_active_mask = &mask_source;
            break;
        }
    }
    if (!first_active_mask) {
        return true;
    }

    const float initial_coverage =
        first_active_mask->slot.mode == LayerMaskMode::Subtract ||
                first_active_mask->slot.mode == LayerMaskMode::Intersect ||
                first_active_mask->slot.mode == LayerMaskMode::Darken
            ? 1.0f
            : 0.0f;
    GlHelpers::clearFramebuffer(
        m_mask_output,
        initial_coverage,
        initial_coverage,
        initial_coverage,
        initial_coverage);

    const Framebuffer* current_coverage = &m_mask_output;
    Framebuffer* current_output = &m_mask_scratch;
    bool applied_any = false;
    for (const LayerMaskSourceInput& mask_source : *request.mask_sources) {
        if (mask_source.slot.source_layer_id == 0u ||
            !mask_source.slot.enabled ||
            mask_source.slot.mode == LayerMaskMode::None) {
            continue;
        }
        if (!m_mask_pass.combineCoverage(LayerMaskPassRequest{
                request.render_transform,
                current_coverage,
                &mask_source.slot,
                mask_source.source_framebuffer
                    ? &mask_source.render_transform
                    : nullptr,
                mask_source.source_framebuffer,
                current_output,
            })) {
            return false;
        }
        applied_any = true;
        current_coverage = current_output;
        current_output =
            current_output == &m_mask_output ? &m_mask_scratch : &m_mask_output;
    }
    out_stage->executed = applied_any;
    if (!applied_any) {
        out_stage->output_framebuffer = input_framebuffer;
        return true;
    }
    if (!m_mask_pass.applyCoverage(LayerMaskCoverageApplyRequest{
            input_framebuffer,
            current_coverage,
            current_output,
        })) {
        return false;
    }
    out_stage->output_framebuffer = current_output;
    return true;
}

bool LayerPostProcessor::ensureEffectChainTargets(int width, int height) {
    if (width <= 0 || height <= 0) {
        return false;
    }

    const FramebufferDesc desc = make_composition_output_desc(width, height);
    return ensure_framebuffer_target(m_effect_output, "LayerEffectOutput", desc) &&
           ensure_framebuffer_target(m_effect_scratch, "LayerEffectScratch", desc);
}

bool LayerPostProcessor::ensureMaskTarget(int width, int height) {
    if (width <= 0 || height <= 0) {
        return false;
    }
    if (!m_mask_pass.isInitialized() && !m_mask_pass.initialize()) {
        return false;
    }

    const FramebufferDesc desc = make_composition_output_desc(width, height);
    return ensure_framebuffer_target(m_mask_output, "LayerMaskOutput", desc) &&
           ensure_framebuffer_target(m_mask_scratch, "LayerMaskScratch", desc);
}

bool LayerPostProcessor::executeEffectChain(
    const Layer& layer,
    FrameTime frame,
    const Framebuffer& layer_source,
    bool* out_applied_effect,
    const Framebuffer** out_effect_result) {
    if (!out_effect_result) {
        return false;
    }
    if (out_applied_effect) {
        *out_applied_effect = false;
    }
    if (!layer_source.isValid()) {
        return false;
    }
    if (!layer.effect_stack.has_enabled_effects()) {
        *out_effect_result = &layer_source;
        return true;
    }
    if (!m_effect_pass) {
        return false;
    }

    if (!ensureEffectChainTargets(layer_source.getWidth(), layer_source.getHeight())) {
        return false;
    }

    // C5: the chain is the sole caller of EffectPass for this layer, and
    // we never carry a non-identity UV transform through to it. The pass
    // API still takes the matrix, so we pass identity inline.
    constexpr glm::mat4 kIdentityUvTransform(1.0f);
    const Framebuffer* current_src = &layer_source;
    Framebuffer* current_dst = &m_effect_output;
    bool applied_effect = false;

    const std::vector<Effect>& evaluated_effects =
        m_evaluated_effects_cache
            ? evaluate_layer_effects_cached(
                  *m_evaluated_effects_cache, layer, frame)
            : evaluate_layer_effects(layer, frame);
    for (const Effect& effect : evaluated_effects) {
        if (!effect.enabled) {
            continue;
        }
        if (effect.type == EffectType::kColorMultiply) {
            if (!m_effect_pass->applyColorMultiply(
                    *current_src,
                    *current_dst,
                    effect,
                    kIdentityUvTransform)) {
                return false;
            }
        } else if (effect.type == EffectType::kFastBlur) {
            Framebuffer* scratch_target =
                (current_dst == &m_effect_output) ? &m_effect_scratch : &m_effect_output;
            if (!m_effect_pass->applyFastBlur(
                    *current_src,
                    *current_dst,
                    *scratch_target,
                    effect,
                    kIdentityUvTransform)) {
                return false;
            }
        } else {
            return false;
        }
        applied_effect = true;
        current_src = current_dst;
        current_dst =
            (current_dst == &m_effect_output) ? &m_effect_scratch : &m_effect_output;
    }

    if (!applied_effect) {
        *out_effect_result = &layer_source;
        return true;
    }

    if (out_applied_effect) {
        *out_applied_effect = true;
    }
    *out_effect_result = current_src;
    return true;
}

} // namespace AnimationAPP
