#include "rendering/media/media_layer_renderer.h"

#include "common/numeric_utils.h"
#include "common/log.h"
#include "project/composition.h"
#include "rendering/composition/frame_cache.h"
#include "rendering/composition/frame_cache_key_builders.h"
#include "rendering/composition/layer_mask_source_resolver.h"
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
    RasterLayerSourceResolver* raster_source_resolver,
    LayerPostProcessor* post_processor)
    : m_source_resolver(source_resolver),
      m_raster_source_resolver(raster_source_resolver),
      m_post_processor(post_processor) {}

bool MediaLayerRenderer::renderLayer(
    const Request& request,
    std::vector<LayerStepResult>* out_items) {
    if (!request.composition ||
        !request.layer ||
        !request.runtime_lookup ||
        !out_items ||
        !m_source_resolver ||
        !m_raster_source_resolver ||
        !m_post_processor) {
        ENGINE_LOG_ERROR(
            "MediaLayerRenderer::renderLayer - invalid request or renderer dependencies");
        return false;
    }

    out_items->clear();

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
    const FrameCacheKey post_effect_key = make_post_effect_key(
        make_media_key_source(source, request.frame, request.quality_tier),
        *source_for_layer);
    std::vector<LayerMaskSourceInput> mask_source_inputs;
    if (!resolve_layer_mask_source_inputs(
            *request.composition,
            *source.layer,
            *request.runtime_lookup,
            request.frame,
            request.render_depth,
            request.cache,
            request.quality_tier,
            *m_raster_source_resolver,
            *m_post_processor,
            &mask_source_inputs)) {
        return false;
    }
    if (!m_post_processor->buildLayerContent(
            LayerPostProcessRequest{
                source.layer,
                request.frame,
                nullptr,
                source_for_layer,
                nullptr,
                request.cache,
                &post_effect_key,
                mask_source_inputs.empty() ? nullptr : &mask_source_inputs,
                nullptr,
                request.composition ? request.composition->width : 0u,
                request.composition ? request.composition->height : 0u,
                request.composition ? request.composition->fps_num : 0u,
                request.composition ? request.composition->fps_den : 0u,
            },
            source.render_transform,
            out_items)) {
        ENGINE_LOG_ERROR(
            "MediaLayerRenderer::renderLayer - post-process failed for layer %u",
            source.layer ? source.layer->id : 0u);
        return false;
    }
    return true;
}

} // namespace AnimationAPP
