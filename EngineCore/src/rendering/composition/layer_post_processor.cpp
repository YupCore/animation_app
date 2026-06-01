#include "rendering/composition/layer_post_processor.h"

#include "rendering/render_target_desc.h"
#include "rendering/render_target_utils.h"

#include <cstdint>
#include <glm.hpp>

namespace AnimationAPP {

namespace {

bool copy_framebuffer_color(
    const Framebuffer& source,
    Framebuffer& destination) {
    if (!source.isValid() || !destination.isValid()) {
        return false;
    }
    if (source.getWidth() != destination.getWidth() ||
        source.getHeight() != destination.getHeight()) {
        return false;
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, source.getID());
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, destination.getID());
    glBlitFramebuffer(
        0,
        0,
        source.getWidth(),
        source.getHeight(),
        0,
        0,
        destination.getWidth(),
        destination.getHeight(),
        GL_COLOR_BUFFER_BIT,
        GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0u);
    return true;
}

} // namespace

LayerPostProcessor::LayerPostProcessor(EffectPass* effect_pass)
    : m_effect_pass(effect_pass) {}

bool LayerPostProcessor::process(
    const LayerPostProcessRequest& request,
    const Framebuffer** out_result_framebuffer) {
    if (!out_result_framebuffer) {
        return false;
    }
    *out_result_framebuffer = nullptr;

    if (!request.layer ||
        !request.source_framebuffer ||
        !request.source_framebuffer->isValid()) {
        return false;
    }

    const bool can_use_post_effect_cache =
        request.cache &&
        request.cache_key &&
        request.layer->effect_stack.has_enabled_effects();
    if (can_use_post_effect_cache) {
        Framebuffer* cached = request.cache->find(*request.cache_key);
        if (cached) {
            *out_result_framebuffer = cached;
            return true;
        }
    }

    const Framebuffer* current_source = request.source_framebuffer;
    if (request.raster_source) {
        if (!applyMaskHook(*request.raster_source, &current_source)) {
            return false;
        }
    }

    const Framebuffer* effect_result = nullptr;
    if (!executeEffectChain(
            *request.layer,
            *current_source,
            &effect_result)) {
        return false;
    }
    if (!effect_result || !effect_result->isValid()) {
        return false;
    }

    if (request.raster_source &&
        !applyAdjustmentHook(*request.raster_source, *effect_result)) {
        return false;
    }

    if (can_use_post_effect_cache) {
        Framebuffer* write_target = request.cache->acquireWriteTarget(
            *request.cache_key,
            effect_result->getWidth(),
            effect_result->getHeight());
        if (write_target &&
            copy_framebuffer_color(*effect_result, *write_target)) {
            request.cache->markFilled(*request.cache_key);
            *out_result_framebuffer = write_target;
            return true;
        }
    }

    *out_result_framebuffer = effect_result;
    return true;
}

void LayerPostProcessor::shutdown() {
    m_effect_output.destroy();
    m_effect_scratch.destroy();
}

bool LayerPostProcessor::applyMaskHook(
    const RasterLayerSourceResult& source,
    const Framebuffer** in_out_framebuffer) const {
    if (!in_out_framebuffer || !*in_out_framebuffer || !(*in_out_framebuffer)->isValid()) {
        return false;
    }
    (void)source;
    // Phase 04 seam only. Real mask pass wiring deferred.
    return true;
}

bool LayerPostProcessor::applyAdjustmentHook(
    const RasterLayerSourceResult& source,
    const Framebuffer& source_framebuffer) const {
    if (!source_framebuffer.isValid()) {
        return false;
    }
    (void)source;
    // Phase 04 seam only. Adjustment layer behavior deferred.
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
    const Framebuffer& layer_source,
    const Framebuffer** out_effect_result) {
    if (!out_effect_result) {
        return false;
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

    for (const Effect& effect : layer.effect_stack.effects) {
        if (!effect.enabled) {
            continue;
        }
        if (effect.type != EffectType::kColorMultiply) {
            return false;
        }
        if (!m_effect_pass->applyColorMultiply(
                *current_src,
                *current_dst,
                effect,
                uv_transform)) {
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

    *out_effect_result = current_src;
    return true;
}

} // namespace AnimationAPP
