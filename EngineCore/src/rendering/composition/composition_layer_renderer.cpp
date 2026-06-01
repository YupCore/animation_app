#include "rendering/composition/composition_layer_renderer.h"

#include "core/hash_utils.h"
#include "platform/log.h"
#include "rendering/composition/frame_cache.h"
#include "rendering/composition/composition_layer_source_resolver.h"
#include "rendering/composition/layer_post_processor.h"
#include "rendering/layer_render_output.h"

namespace AnimationAPP {

namespace {

std::uint64_t framebuffer_desc_revision(const Framebuffer& framebuffer) {
    const FramebufferDesc& desc = framebuffer.getDesc();
    std::uint64_t hash = 1469598103934665603ull;
    hash = hash_combine(hash, static_cast<std::uint64_t>(desc.color.width));
    hash = hash_combine(hash, static_cast<std::uint64_t>(desc.color.height));
    hash = hash_combine(hash, static_cast<std::uint64_t>(desc.color.internal_format));
    hash = hash_combine(hash, static_cast<std::uint64_t>(desc.color.format));
    hash = hash_combine(hash, static_cast<std::uint64_t>(desc.color.type));
    hash = hash_combine(hash, static_cast<std::uint64_t>(desc.with_depth ? 1u : 0u));
    return hash;
}

FrameCacheKey make_layer_source_key(
    const CompositionLayerSourceResult& source,
    FrameTime frame,
    const Framebuffer& source_framebuffer,
    std::uint32_t quality_tier) {
    FrameCacheKey key;
    key.tier = FrameCacheTier::LayerSource;
    key.composition_id = source.parent_composition_id;
    key.layer_id = source.layer ? source.layer->id : 0u;
    key.child_composition_id =
        source.source_composition ? source.source_composition->id : 0u;
    key.frame_index = frame.frame_index;
    key.output_width = static_cast<std::uint32_t>(source_framebuffer.getWidth());
    key.output_height = static_cast<std::uint32_t>(source_framebuffer.getHeight());
    key.quality_tier = quality_tier;
    key.source_desc_revision = source.source_composition
        ? hash_combine(
              source.source_composition->render_revision,
              hash_combine(
                  source.source_composition->id,
                  static_cast<std::uint64_t>(frame.frame_index)))
        : 0u;
    key.target_desc_revision = framebuffer_desc_revision(source_framebuffer);
    key.child_composition_revision = source.source_composition
        ? source.source_composition->render_revision
        : 0u;
    if (source.layer) {
        key.content_revision = source.layer->content_revision;
        key.effect_revision = source.layer->effect_stack.revision;
        key.mask_revision = source.layer->mask_stack_revision;
    }
    return key;
}

FrameCacheKey make_post_effect_key(
    const CompositionLayerSourceResult& source,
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

CompositionLayerRenderer::CompositionLayerRenderer(
    CompositionLayerSourceResolver* source_resolver,
    LayerPostProcessor* post_processor)
    : m_source_resolver(source_resolver),
      m_post_processor(post_processor) {}

bool CompositionLayerRenderer::renderLayer(
    const Request& request,
    LayerRenderOutput* out_output) {
    if (!request.document ||
        !request.parent_composition ||
        !request.layer ||
        !out_output ||
        !request.render_child ||
        !m_source_resolver ||
        !m_post_processor) {
        ENGINE_LOG_ERROR(
            "CompositionLayerRenderer::renderLayer - invalid request or renderer dependencies");
        return false;
    }

    *out_output = {};

    CompositionLayerSourceResult source;
    if (!m_source_resolver->resolveLayer(
            *request.document,
            *request.parent_composition,
            *request.layer,
            request.frame,
            &source)) {
        ENGINE_LOG_ERROR(
            "CompositionLayerRenderer::renderLayer - failed to resolve source for layer %u",
            request.layer->id);
        return false;
    }
    if (!source.layer || !source.source_composition) {
        return true;
    }

    Framebuffer* composition_layer_output =
        m_source_resolver->acquireRenderTarget(
            request.recursion_depth,
            *source.source_composition);
    if (!composition_layer_output) {
        ENGINE_LOG_ERROR(
            "CompositionLayerRenderer::renderLayer - failed to acquire child target for layer %u",
            request.layer->id);
        return false;
    }

    const Framebuffer* child_output = nullptr;
    if (!request.render_child(
            *source.source_composition,
            *composition_layer_output,
            &child_output)) {
        ENGINE_LOG_ERROR(
            "CompositionLayerRenderer::renderLayer - child render failed for layer %u child_comp=%u",
            request.layer->id,
            source.source_composition->id);
        return false;
    }
    if (!child_output || !child_output->isValid()) {
        ENGINE_LOG_ERROR(
            "CompositionLayerRenderer::renderLayer - child output invalid for layer %u child_comp=%u",
            request.layer->id,
            source.source_composition->id);
        return false;
    }

    const Framebuffer* source_for_layer = child_output;
    FrameCacheKey source_cache_key;
    if (request.cache) {
        source_cache_key = make_layer_source_key(
            source,
            request.frame,
            *child_output,
            request.quality_tier);
        if (Framebuffer* source_cached = request.cache->find(source_cache_key)) {
            source_for_layer = source_cached;
        } else {
            Framebuffer* source_write_target = request.cache->acquireWriteTarget(
                source_cache_key,
                child_output->getWidth(),
                child_output->getHeight());
            if (source_write_target &&
                copy_framebuffer_color(*child_output, *source_write_target)) {
                request.cache->markFilled(source_cache_key);
                source_for_layer = source_write_target;
            }
        }
    }

    const Framebuffer* processed_source = nullptr;
    const FrameCacheKey post_effect_key = make_post_effect_key(
        source,
        request.frame,
        *source_for_layer,
        request.quality_tier);
    if (!m_post_processor->process(
            LayerPostProcessRequest{
                source.layer,
                nullptr,
                source_for_layer,
                request.cache,
                &post_effect_key,
            },
            &processed_source)) {
        ENGINE_LOG_ERROR(
            "CompositionLayerRenderer::renderLayer - post-process failed for layer %u",
            request.layer->id);
        return false;
    }
    if (!processed_source || !processed_source->isValid()) {
        ENGINE_LOG_ERROR(
            "CompositionLayerRenderer::renderLayer - post-process output invalid for layer %u",
            request.layer->id);
        return false;
    }

    out_output->source_framebuffer = processed_source;
    out_output->composite_state = source.composite_state;
    out_output->composite_state.source_texture_width =
        static_cast<std::uint32_t>(processed_source->getWidth());
    out_output->composite_state.source_texture_height =
        static_cast<std::uint32_t>(processed_source->getHeight());
    return true;
}

} // namespace AnimationAPP
