#include "rendering/media/media_layer_renderer.h"

#include "core/numeric_utils.h"
#include "platform/log.h"
#include "rendering/composition/frame_cache.h"
#include "rendering/composition/layer_post_processor.h"
#include "rendering/media/media_source_resolver.h"
#include "rendering/render_target_utils.h"

namespace AnimationAPP {

namespace {

std::uint64_t media_source_desc_revision(const MediaLayerSourceResult& source) {
    std::uint64_t hash = kHashSeed64;
    hash = hash_combine(hash, source.source_revision);
    hash = hash_combine(hash, source.sample_source_revision);
    hash = hash_combine(
        hash,
        static_cast<std::uint64_t>(source.frame_request.sampling_mode));
    hash = hash_combine(
        hash,
        static_cast<std::uint64_t>(source.frame_request.source_frame_index));
    hash = hash_combine(
        hash,
        static_cast<std::uint64_t>(source.frame_request.cache_time_units));
    return hash;
}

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

FrameCacheKey make_layer_source_key(
    const MediaLayerSourceResult& source,
    FrameTime frame,
    const Framebuffer& source_framebuffer,
    std::uint32_t quality_tier) {
    FrameCacheKey key;
    key.tier = FrameCacheTier::LayerSource;
    key.composition_id = source.composition_id;
    key.layer_id = source.layer ? source.layer->id : 0u;
    key.frame_index = frame.frame_index;
    key.output_width = static_cast<std::uint32_t>(source_framebuffer.getWidth());
    key.output_height = static_cast<std::uint32_t>(source_framebuffer.getHeight());
    key.quality_tier = quality_tier;
    key.source_desc_revision = media_source_desc_revision(source);
    key.target_desc_revision = framebuffer_desc_revision(source_framebuffer);
    if (source.layer) {
        key.content_revision = source.layer->content_revision;
        key.effect_revision = effect_revision_for_frame(*source.layer, frame);
        key.mask_revision = source.layer->mask_stack_revision;
    }
    return key;
}

FrameCacheKey make_post_effect_key(
    const MediaLayerSourceResult& source,
    FrameTime frame,
    const Framebuffer& source_framebuffer,
    std::uint32_t quality_tier) {
    FrameCacheKey key = make_layer_source_key(
        source,
        frame,
        source_framebuffer,
        quality_tier);
    key.tier = FrameCacheTier::PostEffectLayer;
    return key;
}

} // namespace

MediaLayerRenderer::MediaLayerRenderer(
    MediaSourceResolver* source_resolver,
    LayerPostProcessor* post_processor)
    : m_source_resolver(source_resolver),
      m_post_processor(post_processor) {}

bool MediaLayerRenderer::renderLayer(
    const Request& request,
    LayerRenderOutput* out_output,
    std::vector<LayerStepResult>* out_steps) {
    if (!request.composition ||
        !request.layer ||
        !out_output ||
        !m_source_resolver ||
        !m_post_processor) {
        ENGINE_LOG_ERROR(
            "MediaLayerRenderer::renderLayer - invalid request or renderer dependencies");
        return false;
    }

    *out_output = {};
    if (out_steps) {
        out_steps->clear();
    }

    MediaLayerSourceResult source;
    if (!m_source_resolver->resolveLayer(
            *request.composition,
            *request.layer,
            request.frame,
            &source)) {
        ENGINE_LOG_ERROR(
            "MediaLayerRenderer::renderLayer - failed to resolve layer %u frame=%lld",
            request.layer->id,
            static_cast<long long>(request.frame.frame_index));
        return false;
    }
    if (!source.layer || source.status != MediaLayerRuntimeStatus::Ready) {
        return true;
    }

    const Framebuffer* resolved_source = nullptr;
    if (!m_source_resolver->resolveCurrentFramebuffer(
            source,
            request.quality_tier,
            &resolved_source)) {
        ENGINE_LOG_WARN(
            "MediaLayerRenderer::renderLayer - decode/upload failed for layer %u source=%s",
            request.layer->id,
            source.sample_source_id.c_str());
        return true;
    }
    if (!resolved_source || !resolved_source->isValid()) {
        return true;
    }

    const Framebuffer* source_for_layer = resolved_source;
    bool source_from_cache = false;
    if (request.cache) {
        const FrameCacheKey layer_source_key = make_layer_source_key(
            source,
            request.frame,
            *resolved_source,
            request.quality_tier);
        if (Framebuffer* source_cached = request.cache->find(layer_source_key)) {
            source_for_layer = source_cached;
            source_from_cache = true;
        } else {
            Framebuffer* source_write_target = request.cache->acquireWriteTarget(
                layer_source_key,
                resolved_source->getWidth(),
                resolved_source->getHeight());
            if (source_write_target &&
                GlHelpers::copyFramebufferColor(*resolved_source, *source_write_target)) {
                request.cache->markFilled(layer_source_key);
                source_for_layer = source_write_target;
            }
        }
    }

    if (out_steps) {
        out_steps->push_back(LayerStepResult{
            LayerStepKind::RenderLayer,
            LayerRenderOutputPlacement::LayerContent,
            nullptr,
            source_for_layer,
            source_from_cache,
        });
    }

    return buildLayerOutput(
        source,
        *source_for_layer,
        request.frame,
        request.cache,
        request.quality_tier,
        out_output,
        out_steps);
}

bool MediaLayerRenderer::buildLayerOutput(
    const MediaLayerSourceResult& source,
    const Framebuffer& source_framebuffer,
    FrameTime frame,
    FrameCache* cache,
    std::uint32_t quality_tier,
    LayerRenderOutput* out_output,
    std::vector<LayerStepResult>* out_steps) const {
    if (!out_output || !m_post_processor) {
        return false;
    }

    const FrameCacheKey post_effect_key = make_post_effect_key(
        source,
        frame,
        source_framebuffer,
        quality_tier);
    const Framebuffer* processed_source = nullptr;
    if (!m_post_processor->process(
            LayerPostProcessRequest{
                source.layer,
                frame,
                nullptr,
                &source_framebuffer,
                cache,
                &post_effect_key,
                &source,
            },
            &processed_source,
            out_steps)) {
        ENGINE_LOG_ERROR(
            "MediaLayerRenderer::buildLayerOutput - post-process failed for layer %u",
            source.layer ? source.layer->id : 0u);
        return false;
    }
    if (!processed_source || !processed_source->isValid()) {
        ENGINE_LOG_ERROR(
            "MediaLayerRenderer::buildLayerOutput - missing source for layer %u",
            source.layer ? source.layer->id : 0u);
        return false;
    }

    out_output->source_framebuffer = processed_source;
    out_output->composite_state =
        MediaSourceResolver::compositeStateForFramebuffer(
            source.composite_state,
            *processed_source);
    out_output->kind = LayerRenderOutputKind::LayerContent;
    out_output->placement = LayerRenderOutputPlacement::LayerContent;
    if (out_steps) {
        out_steps->push_back(LayerStepResult{
            LayerStepKind::CompositeItem,
            LayerRenderOutputPlacement::LayerContent,
            processed_source,
            nullptr,
            false,
        });
    }
    return true;
}

} // namespace AnimationAPP
