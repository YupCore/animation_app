#include "rendering/composition/composition_renderer.h"

#include "core/hash_utils.h"
#include "platform/log.h"
#include "rendering/color_space.h"
#include "rendering/render_debug.h"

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

std::uint32_t float_bits(float value) {
    std::uint32_t bits = 0u;
    static_assert(sizeof(bits) == sizeof(value), "float bit cast requires 32-bit float");
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
}

std::size_t count_raster_layers(const Composition& composition) {
    return static_cast<std::size_t>(std::count_if(
        composition.layers.begin(),
        composition.layers.end(),
        [](const Layer& layer) {
            return raster_content(layer) != nullptr;
        }));
}

std::uint64_t build_layer_stack_revision(
    const ProjectDocument& document,
    const Composition& composition,
    FrameTime frame,
    std::vector<std::uint32_t>& recursion_stack) {
    std::uint64_t hash = 1469598103934665603ull;
    if (std::find(
            recursion_stack.begin(),
            recursion_stack.end(),
            composition.id) != recursion_stack.end()) {
        return hash_combine(hash, 0xffffffffffffffffull);
    }
    recursion_stack.push_back(composition.id);

    hash = hash_combine(hash, static_cast<std::uint64_t>(composition.layers.size()));
    hash = hash_combine(hash, composition.structure_revision);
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
        hash = hash_combine(hash, layer.effect_stack.revision);
        hash = hash_combine(hash, static_cast<std::uint64_t>(layer.effect_stack.effects.size()));
        if (const RasterLayer* raster = raster_content(layer)) {
            hash = hash_combine(hash, raster->width);
            hash = hash_combine(hash, raster->height);
            hash = hash_combine(hash, static_cast<std::uint64_t>(raster->creation_mode));
            hash = hash_combine(hash, raster->fixed_exposure_length);
            hash = hash_combine(hash, static_cast<std::uint64_t>(raster->pre_behavior));
            hash = hash_combine(hash, static_cast<std::uint64_t>(raster->post_behavior));
            hash = hash_combine(hash, raster->drawing_token);
            hash = hash_combine(hash, static_cast<std::uint64_t>(raster->exposures.size()));
            for (const ExposureSpan& exposure : raster->exposures) {
                hash = hash_combine(hash, static_cast<std::uint64_t>(exposure.start));
                hash = hash_combine(hash, static_cast<std::uint64_t>(exposure.length));
                hash = hash_combine(hash, exposure.drawing_id);
            }
        }
        if (const CompositionLayerContent* content = composition_content(layer)) {
            hash = hash_combine(hash, content->source_composition_id);
            hash = hash_combine(hash, static_cast<std::uint64_t>(frame.frame_index));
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
                        recursion_stack));
            }
        }
        for (const Effect& effect : layer.effect_stack.effects) {
            hash = hash_combine(hash, static_cast<std::uint64_t>(effect.type));
            hash = hash_combine(hash, effect.enabled ? 1u : 0u);
            hash = hash_combine(hash, float_bits(effect.param0));
            hash = hash_combine(hash, float_bits(effect.param1));
            hash = hash_combine(hash, float_bits(effect.param2));
            hash = hash_combine(hash, float_bits(effect.param3));
        }
    }
    recursion_stack.pop_back();
    return hash;
}

std::uint64_t build_onion_skin_revision(const OnionSkinSettings& settings) {
    std::uint64_t hash = 1469598103934665603ull;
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
    std::uint64_t hash = 1469598103934665603ull;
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

} // namespace

CompositionRenderer::CompositionRenderer(
    LayerCompositePass* layer_composite_pass,
    EffectPass* effect_pass)
    : m_layer_composite_pass(layer_composite_pass),
      m_raster_source_resolver(layer_composite_pass),
      m_compositor(layer_composite_pass),
      m_layer_post_processor(effect_pass),
      m_raster_layer_renderer(
          &m_raster_source_resolver,
          &m_layer_post_processor,
          &m_overlay_planner),
      m_composition_layer_renderer(
          &m_composition_source_resolver,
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
}

bool CompositionRenderer::ensureOutputSize(int width, int height) {
    return m_compositor.ensureOutputSize(width, height);
}

bool CompositionRenderer::renderComposition(
    const ProjectDocument& document,
    std::uint32_t composition_id,
    FrameTime frame,
    const RasterLayerRuntimeLookup& runtime_lookup) {
    const Composition* composition = find_composition_by_id(document, composition_id);
    if (!composition) {
        ENGINE_LOG_ERROR(
            "CompositionRenderer::renderComposition - composition %u not found",
            composition_id);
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
    const std::size_t scratch_depth_count = document.compositions.size() + 1u;
    m_compositor.reserveDepth(scratch_depth_count);
    m_layer_cache = nullptr;
    m_layer_cache_quality_tier = 0u;
    std::vector<std::uint32_t> recursion_stack;
    if (!renderCompositionToTarget(
            document,
            *composition,
            runtime_lookup,
            frame,
            *output_target,
            composition->layers.size(),
            true,
            false,
            nullptr,
            recursion_stack)) {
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
    if (!cache) {
        return renderComposition(
            *request.document,
            request.composition_id,
            request.frame,
            *request.runtime_lookup);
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

    FrameCacheKey key;
    key.tier = FrameCacheTier::CompositionPreview;
    key.composition_id = composition->id;
    key.frame_index = request.frame.frame_index;
    key.output_width = composition->width;
    key.output_height = composition->height;
    key.quality_tier = request.quality_tier;
    key.composition_revision = composition->render_revision;
    key.settings_revision = build_composition_settings_revision(*composition);
    std::vector<std::uint32_t> revision_stack;
    key.layer_stack_revision = build_layer_stack_revision(
        *request.document,
        *composition,
        request.frame,
        revision_stack);
    key.onion_skin_revision = build_onion_skin_revision(composition->onion_skin);

    Framebuffer* cached = cache->find(key);
    if (cached) {
        if (render_debug_enabled()) {
            const FrameCacheStats& stats = cache->stats();
            ENGINE_LOG(
                "[render.debug] CompositionRenderer::renderWithCache hit comp=%u frame=%lld hits=%llu misses=%llu stores=%llu invalidations=%llu",
                key.composition_id,
                static_cast<long long>(key.frame_index),
                static_cast<unsigned long long>(stats.hits),
                static_cast<unsigned long long>(stats.misses),
                static_cast<unsigned long long>(stats.stores),
                static_cast<unsigned long long>(stats.invalidations));
        }
        m_compositor.setCurrentOutput(cached);
        return true;
    }

    if (render_debug_enabled()) {
        const FrameCacheStats& stats = cache->stats();
        ENGINE_LOG(
            "[render.debug] CompositionRenderer::renderWithCache miss comp=%u frame=%lld hits=%llu misses=%llu stores=%llu invalidations=%llu",
            key.composition_id,
            static_cast<long long>(key.frame_index),
            static_cast<unsigned long long>(stats.hits),
            static_cast<unsigned long long>(stats.misses),
            static_cast<unsigned long long>(stats.stores),
            static_cast<unsigned long long>(stats.invalidations));
    }

    Framebuffer* write_target = cache->acquireWriteTarget(
        key,
        static_cast<int>(composition->width),
        static_cast<int>(composition->height));
    if (!write_target) {
        return renderComposition(
            *request.document,
            request.composition_id,
            request.frame,
            *request.runtime_lookup);
    }

    const std::size_t scratch_depth_count = request.document->compositions.size() + 1u;
    m_compositor.reserveDepth(scratch_depth_count);
    m_layer_cache = cache;
    m_layer_cache_quality_tier = request.quality_tier;
    std::vector<std::uint32_t> recursion_stack;
    if (!renderCompositionToTarget(
            *request.document,
            *composition,
            *request.runtime_lookup,
            request.frame,
            *write_target,
            composition->layers.size(),
            true,
            true,
            nullptr,
            recursion_stack)) {
        m_layer_cache = nullptr;
        m_layer_cache_quality_tier = 0u;
        return false;
    }
    m_layer_cache = nullptr;
    m_layer_cache_quality_tier = 0u;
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
    m_layer_cache = nullptr;
    m_layer_cache_quality_tier = 0u;
    std::vector<std::uint32_t> recursion_stack;
    const std::size_t scratch_depth_count = document.compositions.size() + 1u;
    m_compositor.reserveDepth(scratch_depth_count);
    return renderCompositionToTarget(
        document,
        *composition,
        runtime_lookup,
        frame,
        output_target,
        std::min(layer_end_exclusive, composition->layers.size()),
        false,
        true,
        nullptr,
        recursion_stack);
}

bool CompositionRenderer::renderCompositionToTarget(
    const ProjectDocument& document,
    const Composition& composition,
    const RasterLayerRuntimeLookup& runtime_lookup,
    FrameTime frame,
    Framebuffer& output_target,
    std::size_t layer_end_exclusive,
    bool include_onion_skin,
    bool preserve_output_target,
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
    CompositionCompositor::Session composite_session;
    if (!m_compositor.begin(
            output_target,
            background,
            render_depth,
            &composite_session)) {
        return false;
    }

    const std::size_t layer_count =
        std::min(layer_end_exclusive, composition.layers.size());
    for (std::size_t layer_index = 0; layer_index < layer_count; ++layer_index) {
        const Layer& layer = composition.layers[layer_index];
        if (!layer.visible ||
            layer.opacity <= 0.0f ||
            (layer.kind != LayerKind::Raster &&
             layer.kind != LayerKind::Composition)) {
            if (render_debug_enabled()) {
                ENGINE_LOG(
                    "[render.debug] CompositionRenderer::render skip layer=%u visible=%d opacity=%.3f kind=%u",
                    layer.id,
                    layer.visible ? 1 : 0,
                    layer.opacity,
                    static_cast<unsigned>(layer.kind));
            }
            continue;
        }

        std::vector<LayerRenderOutput> layer_outputs;
        if (layer.kind == LayerKind::Composition) {
            LayerRenderOutput composition_output;
            if (!m_composition_layer_renderer.renderLayer(
                    CompositionLayerRenderer::Request{
                        &document,
                        &composition,
                        &layer,
                        frame,
                        recursion_stack.size(),
                        m_layer_cache,
                        m_layer_cache_quality_tier,
                        [&](const Composition& child_composition,
                            Framebuffer& child_target,
                            const Framebuffer** out_child_output) -> bool {
                            return renderCompositionToTarget(
                                document,
                                child_composition,
                                runtime_lookup,
                                frame,
                                child_target,
                                child_composition.layers.size(),
                                false,
                                true,
                                out_child_output,
                                recursion_stack);
                        },
                    },
                    &composition_output)) {
                return false;
            }
            if (composition_output.source_framebuffer) {
                layer_outputs.push_back(composition_output);
            }
        } else {
            if (!m_raster_layer_renderer.renderLayer(
                    RasterLayerRenderer::Request{
                        &composition,
                        &layer,
                        &runtime_lookup,
                        frame,
                        render_depth,
                        include_onion_skin,
                        m_layer_cache,
                        m_layer_cache_quality_tier,
                    },
                    &layer_outputs)) {
                return false;
            }
        }

        for (const LayerRenderOutput& output : layer_outputs) {
            if (!output.source_framebuffer || !output.source_framebuffer->isValid()) {
                ENGINE_LOG_ERROR(
                    "CompositionRenderer::renderComposition - invalid layer output for layer %u",
                    layer.id);
                return false;
            }
            const Texture* source_texture = output.source_framebuffer->getColorTexture();
            const GLuint layer_texture = source_texture ? source_texture->getID() : 0u;
            if (layer_texture == 0u) {
                ENGINE_LOG_ERROR(
                    "CompositionRenderer::renderComposition - missing layer texture for layer %u",
                    layer.id);
                return false;
            }
            if (!m_compositor.compositeTexture(
                    output.composite_state,
                    layer_texture,
                    output.tint_mode,
                    output.tint,
                    &composite_session)) {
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
        &composite_session,
        out_final_output);

    render_debug_log_gl_errors("CompositionRenderer::renderComposition");
    return true;
}

const Framebuffer* CompositionRenderer::currentOutput() const {
    return m_compositor.currentOutput();
}

} // namespace AnimationAPP
