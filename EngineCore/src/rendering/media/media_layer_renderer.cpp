#include "rendering/media/media_layer_renderer.h"

#include "core/numeric_utils.h"
#include "platform/log.h"
#include "rendering/composition/frame_cache.h"
#include "rendering/composition/frame_cache_key_builders.h"
#include "rendering/composition/layer_post_processor.h"
#include "rendering/media/media_source_resolver.h"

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

LayerCacheKeySource make_media_key_source(
    const MediaLayerSourceResult& source,
    FrameTime frame,
    std::uint32_t quality_tier) {
    LayerCacheKeySource out;
    out.composition_id = source.composition_id;
    out.layer_id = source.layer ? source.layer->id : 0u;
    out.frame = frame;
    out.quality_tier = quality_tier;
    out.layer = source.layer;
    out.source_desc_revision = media_source_desc_revision(source);
    return out;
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
    m_source_resolver->prefetchPlaybackFrames(
        source,
        *request.composition,
        request.frame);
    if (!resolved_source || !resolved_source->isValid()) {
        return true;
    }

    const Framebuffer* source_for_layer = resolved_source;
    const bool source_from_cache = false;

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
        make_media_key_source(source, frame, quality_tier),
        source_framebuffer);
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
