#include "rendering/composition/layer_post_processor.h"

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
    });
}

bool has_mask_stage(const LayerPostProcessRequest& request) {
    return request.layer &&
           request.raster_source &&
           request.layer->mask_stack_revision != 0u;
}

bool has_effect_stage(const LayerPostProcessRequest& request) {
    return request.layer &&
           request.layer->effect_stack.has_enabled_effects();
}

bool has_adjustment_stage(const LayerPostProcessRequest& request) {
    (void)request;
    return false;
}

} // namespace

LayerPostProcessor::LayerPostProcessor(EffectPass* effect_pass)
    : m_effect_pass(effect_pass),
      m_disk_cache() {}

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
    if (!executeMaskStage(request, current_source, &stage)) {
        return false;
    }
    append_stage_step(out_steps, stage);
    if (stage.executed) {
        current_source = stage.output_framebuffer;
    }

    stage = {};
    if (!executeEffectStage(request, current_source, &stage)) {
        return false;
    }
    append_stage_step(out_steps, stage);
    if (stage.executed) {
        current_source = stage.output_framebuffer;
    }

    stage = {};
    if (!executeAdjustmentStage(request, current_source, &stage)) {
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
}

bool LayerPostProcessor::executeMaskStage(
    const LayerPostProcessRequest& request,
    const Framebuffer* input_framebuffer,
    LayerPostProcessStageResult* out_stage) const {
    if (!out_stage || !input_framebuffer || !input_framebuffer->isValid()) {
        return false;
    }
    *out_stage = {};
    if (!has_mask_stage(request)) {
        return true;
    }

    out_stage->kind = LayerStepKind::ApplyMask;
    out_stage->input_framebuffer = input_framebuffer;
    out_stage->output_framebuffer = input_framebuffer;
    out_stage->executed = true;

    (void)request;
    // Phase 04 seam only. Real mask pass wiring deferred.
    return true;
}

bool LayerPostProcessor::loadEffectResultFromDiskCache(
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
    if (request.cache && cache_write_target) {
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

    Framebuffer* cache_write_target = nullptr;
    if (request.cache && request.cache_key) {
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
    if (loadEffectResultFromDiskCache(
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
    if (request.cache_key && cache_write_target) {
        if (GlHelpers::copyFramebufferColor(*effect_result, *cache_write_target)) {
            request.cache->markFilled(*request.cache_key);
            stage_output = cache_write_target;
        }
    }
    if (applied_effect && request.cache && request.cache_key) {
        m_disk_cache.store(*request.cache_key, *stage_output);
    }

    out_stage->output_framebuffer = stage_output;
    return true;
}

bool LayerPostProcessor::executeAdjustmentStage(
    const LayerPostProcessRequest& request,
    const Framebuffer* input_framebuffer,
    LayerPostProcessStageResult* out_stage) const {
    if (!out_stage || !input_framebuffer || !input_framebuffer->isValid()) {
        return false;
    }
    *out_stage = {};
    if (!has_adjustment_stage(request)) {
        return true;
    }

    out_stage->kind = LayerStepKind::ApplyAdjustments;
    out_stage->input_framebuffer = input_framebuffer;
    out_stage->output_framebuffer = input_framebuffer;
    out_stage->executed = true;

    (void)request;
    // Adjustment-stage owner reserved until a concrete adjustment layer path exists.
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

    const glm::mat4 uv_transform(1.0f);
    const Framebuffer* current_src = &layer_source;
    Framebuffer* current_dst = &m_effect_output;
    bool applied_effect = false;

    const std::vector<Effect> evaluated_effects =
        evaluate_layer_effects(layer, frame);
    for (const Effect& effect : evaluated_effects) {
        if (!effect.enabled) {
            continue;
        }
        if (effect.type == EffectType::kColorMultiply) {
            if (!m_effect_pass->applyColorMultiply(
                    *current_src,
                    *current_dst,
                    effect,
                    uv_transform)) {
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
                    uv_transform)) {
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
