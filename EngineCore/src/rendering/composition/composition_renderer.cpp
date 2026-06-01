#include "rendering/composition/composition_renderer.h"

#include "platform/log.h"
#include "rendering/color_space.h"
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

std::uint32_t float_bits(float value) {
    std::uint32_t bits = 0u;
    static_assert(sizeof(bits) == sizeof(value), "float bit cast requires 32-bit float");
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
}

std::uint64_t hash_combine(std::uint64_t hash, std::uint64_t value) {
    return hash ^ (value + 0x9e3779b97f4a7c15ull + (hash << 6) + (hash >> 2));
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

LayerCompositeTintMode onion_tint_mode_for(OnionSkinColorMode mode) {
    switch (mode) {
        case OnionSkinColorMode::Color:
            return LayerCompositeTintMode::Color;
        case OnionSkinColorMode::HalfColor:
            return LayerCompositeTintMode::HalfColor;
        case OnionSkinColorMode::Monochrome:
            return LayerCompositeTintMode::Monochrome;
    }
    return LayerCompositeTintMode::Monochrome;
}

float onion_opacity_for_depth(const OnionSkinSettings& settings, std::size_t depth) {
    const float start = std::clamp(settings.opacity_start, 0.0f, 1.0f);
    if (!settings.opacity_levels_enabled) {
        return start;
    }
    const float step = std::clamp(settings.opacity_step, 0.0f, 1.0f);
    return std::clamp(start - (step * static_cast<float>(depth)), 0.0f, 1.0f);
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

void collect_onion_drawings(
    const Composition& composition,
    const Layer& layer,
    FrameTime frame,
    std::vector<DrawingId>* out_previous_drawings,
    std::vector<DrawingId>* out_next_drawings) {
    if (!out_previous_drawings || !out_next_drawings) {
        return;
    }
    out_previous_drawings->clear();
    out_next_drawings->clear();

    if (!composition.onion_skin.enabled ||
        layer.id != composition.active_layer_id) {
        return;
    }
    const RasterLayer* raster = raster_content(layer);
    if (!raster || raster->width == 0u || raster->height == 0u) {
        return;
    }

    collect_raster_drawings_for_onion_skin(
        *raster,
        frame,
        static_cast<std::int64_t>(composition.duration_frames),
        composition.onion_skin,
        out_previous_drawings,
        out_next_drawings);
}

bool ensure_effect_chain_targets(
    Framebuffer* effect_output,
    Framebuffer* effect_scratch,
    int width,
    int height) {
    if (!effect_output || !effect_scratch) {
        return false;
    }
    if (width <= 0 || height <= 0) {
        return false;
    }

    const FramebufferDesc desc = make_composition_output_desc(width, height);
    return ensure_framebuffer_target(*effect_output, "LayerEffectOutput", desc) &&
           ensure_framebuffer_target(*effect_scratch, "LayerEffectScratch", desc);
}

bool execute_layer_effect_chain(
    EffectPass* effect_pass,
    const Layer& layer,
    const Framebuffer& layer_source,
    Framebuffer* effect_output,
    Framebuffer* effect_scratch,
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
    if (!effect_pass) {
        return false;
    }

    const int width = layer_source.getWidth();
    const int height = layer_source.getHeight();
    if (!ensure_effect_chain_targets(effect_output, effect_scratch, width, height)) {
        return false;
    }

    const glm::mat4 uv_transform(1.0f);
    const Framebuffer* current_src = &layer_source;
    Framebuffer* current_dst = effect_output;
    bool applied_effect = false;

    for (const Effect& effect : layer.effect_stack.effects) {
        if (!effect.enabled) {
            continue;
        }
        if (effect.type != EffectType::kColorMultiply) {
            return false;
        }
        if (!effect_pass->applyColorMultiply(
                *current_src,
                *current_dst,
                effect,
                uv_transform)) {
            return false;
        }
        applied_effect = true;
        current_src = current_dst;
        current_dst = (current_dst == effect_output) ? effect_scratch : effect_output;
    }

    if (!applied_effect) {
        *out_effect_result = &layer_source;
        return true;
    }

    *out_effect_result = current_src;
    return true;
}

bool apply_mask_hook(
    const RasterLayerSourceResult& source,
    const Framebuffer** in_out_framebuffer) {
    if (!in_out_framebuffer || !*in_out_framebuffer || !(*in_out_framebuffer)->isValid()) {
        return false;
    }
    (void)source;
    // Phase 04 seam only. Real mask pass wiring deferred.
    return true;
}

bool apply_adjustment_hook(
    const RasterLayerSourceResult& source,
    const Framebuffer& source_framebuffer) {
    if (!source_framebuffer.isValid()) {
        return false;
    }
    (void)source;
    // Phase 04 seam only. Adjustment layer behavior deferred.
    return true;
}

} // namespace

CompositionRenderer::CompositionRenderer(
    LayerCompositePass* layer_composite_pass,
    EffectPass* effect_pass)
    : m_layer_composite_pass(layer_composite_pass),
      m_effect_pass(effect_pass),
      m_raster_source_resolver(layer_composite_pass),
      m_compositor(layer_composite_pass) {}

bool CompositionRenderer::initialize() {
    if (!m_layer_composite_pass) {
        ENGINE_LOG_ERROR("CompositionRenderer::initialize - layer composite pass missing");
        return false;
    }
    return m_compositor.initialize();
}

void CompositionRenderer::shutdown() {
    m_compositor.shutdown();
    m_effect_output.destroy();
    m_effect_scratch.destroy();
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
    auto composite_composition_layer = [&](const Layer& layer) -> bool {
        CompositionLayerSourceResult source;
        if (!m_composition_source_resolver.resolveLayer(
                document,
                composition,
                layer,
                frame,
                &source)) {
            ENGINE_LOG_ERROR(
                "CompositionRenderer::renderComposition - failed to resolve composition source for layer %u",
                layer.id);
            return false;
        }
        if (!source.layer || !source.source_composition) {
            return true;
        }

        Framebuffer* composition_layer_output =
            m_composition_source_resolver.acquireRenderTarget(
                recursion_stack.size(),
                *source.source_composition);
        if (!composition_layer_output) {
            return false;
        }

        const Framebuffer* child_output = nullptr;
        if (!renderCompositionToTarget(
                document,
                *source.source_composition,
                runtime_lookup,
                frame,
                *composition_layer_output,
                source.source_composition->layers.size(),
                false,
                true,
                &child_output,
                recursion_stack)) {
            return false;
        }
        if (!child_output || !child_output->isValid()) {
            return false;
        }

        const Framebuffer* effect_source = nullptr;
        if (!execute_layer_effect_chain(
                m_effect_pass,
                *source.layer,
                *child_output,
                &m_effect_output,
                &m_effect_scratch,
                &effect_source)) {
            return false;
        }
        if (!effect_source || !effect_source->isValid()) {
            return false;
        }

        const Texture* source_texture = effect_source->getColorTexture();
        const GLuint layer_texture = source_texture ? source_texture->getID() : 0u;
        if (layer_texture == 0u) {
            return false;
        }

        return m_compositor.compositeTexture(
            source.composite_state,
            layer_texture,
            LayerCompositeTintMode::LinearColor,
            glm::vec4(1.0f),
            &composite_session);
    };

    auto composite_raster_layer = [&](const Layer& layer) -> bool {
        RasterLayerSourceResult source;
        if (!m_raster_source_resolver.resolveLayer(
                composition,
                layer,
                runtime_lookup,
                frame,
                &source)) {
            ENGINE_LOG_ERROR(
                "CompositionRenderer::renderComposition - failed to resolve render source for layer %u frame=%lld",
                layer.id,
                static_cast<long long>(frame.frame_index));
            return false;
        }
        if (!source.layer) {
            return true;
        }

        const glm::vec4 previous_tint(
            composition.onion_skin.previous_tint_rgba[0],
            composition.onion_skin.previous_tint_rgba[1],
            composition.onion_skin.previous_tint_rgba[2],
            composition.onion_skin.previous_tint_rgba[3]);
        const glm::vec4 next_tint(
            composition.onion_skin.next_tint_rgba[0],
            composition.onion_skin.next_tint_rgba[1],
            composition.onion_skin.next_tint_rgba[2],
            composition.onion_skin.next_tint_rgba[3]);
        const LayerCompositeTintMode onion_tint_mode =
            onion_tint_mode_for(composition.onion_skin.color_mode);
        std::vector<DrawingId> previous_onion_drawings;
        std::vector<DrawingId> next_onion_drawings;
        collect_onion_drawings(
            composition,
            layer,
            frame,
            &previous_onion_drawings,
            &next_onion_drawings);

        auto composite_runtime_source = [&](const Framebuffer& source_framebuffer,
                                            LayerCompositeState composite_state) -> bool {
            if (render_debug_enabled()) {
                ENGINE_LOG(
                    "[render.debug] CompositionRenderer::resolve layer=%u drawing=%llu frame=%lld runtime=%p runtime_canvas=%p runtime_size=%ux%u source_size=%ux%u source_origin=(%.1f,%.1f) texture_size=%ux%u",
                    source.identity.layer_id,
                    static_cast<unsigned long long>(source.identity.drawing_id),
                    static_cast<long long>(source.identity.frame_index),
                    static_cast<const void*>(source.runtime_state),
                    source.runtime_state && source.runtime_state->paint_workspace
                        ? static_cast<const void*>(source.runtime_state->paint_workspace.get())
                        : nullptr,
                    source.runtime_state ? source.runtime_state->width : 0u,
                    source.runtime_state ? source.runtime_state->height : 0u,
                    composite_state.source_width,
                    composite_state.source_height,
                    composite_state.source_origin.x,
                    composite_state.source_origin.y,
                    composite_state.source_texture_width,
                    composite_state.source_texture_height);
            }

            const Framebuffer* mask_source = &source_framebuffer;
            if (!apply_mask_hook(source, &mask_source)) {
                ENGINE_LOG_ERROR(
                    "CompositionRenderer::renderComposition - mask hook failed for layer %u",
                    source.identity.layer_id);
                return false;
            }

            const Framebuffer* effect_source = nullptr;
            if (!execute_layer_effect_chain(
                    m_effect_pass,
                    *source.layer,
                    *mask_source,
                    &m_effect_output,
                    &m_effect_scratch,
                    &effect_source)) {
                ENGINE_LOG_ERROR(
                    "CompositionRenderer::renderComposition - effect chain failed for layer %u",
                    source.identity.layer_id);
                return false;
            }
            if (!effect_source || !effect_source->isValid()) {
                ENGINE_LOG_ERROR(
                    "CompositionRenderer::renderComposition - missing effect source for layer %u",
                    source.identity.layer_id);
                return false;
            }

            if (!apply_adjustment_hook(source, *effect_source)) {
                ENGINE_LOG_ERROR(
                    "CompositionRenderer::renderComposition - adjustment hook failed for layer %u",
                    source.identity.layer_id);
                return false;
            }

            composite_state.source_texture_width =
                static_cast<std::uint32_t>(effect_source->getWidth());
            composite_state.source_texture_height =
                static_cast<std::uint32_t>(effect_source->getHeight());
            const Texture* source_texture = effect_source->getColorTexture();
            const GLuint layer_texture = source_texture ? source_texture->getID() : 0u;
            if (layer_texture == 0u) {
                ENGINE_LOG_ERROR(
                    "CompositionRenderer::renderComposition - missing source texture for layer %u",
                    source.identity.layer_id);
                return false;
            }
            if (render_debug_enabled()) {
                char label[128];
                std::snprintf(
                    label,
                    sizeof(label),
                    "composition=%u layer=%u source",
                    composition.id,
                    source.identity.layer_id);
                render_debug_log_texture_summary(
                    label,
                    layer_texture,
                    effect_source->getWidth(),
                    effect_source->getHeight());
            }

            if (!m_compositor.compositeTexture(
                    composite_state,
                    layer_texture,
                    LayerCompositeTintMode::LinearColor,
                    glm::vec4(1.0f),
                    &composite_session)) {
                ENGINE_LOG_ERROR(
                    "CompositionRenderer::renderComposition - composite failed for layer %u",
                    source.identity.layer_id);
                return false;
            }
            return true;
        };

        auto composite_onion_drawing = [&](DrawingId drawing_id,
                                           const glm::vec4& tint,
                                           float onion_opacity) -> bool {
            LayerCompositeState onion_state = source.composite_state;
            onion_state.opacity =
                std::clamp(onion_state.opacity * onion_opacity, 0.0f, 1.0f);

            const Framebuffer* overlay_source = nullptr;
            if (!m_raster_source_resolver.resolveDrawingFramebuffer(
                    render_depth,
                    runtime_lookup,
                    source.identity.composition_id,
                    source.identity.layer_id,
                    drawing_id,
                    true,
                    &overlay_source)) {
                return false;
            }

            auto composite_overlay_source = [&](const Framebuffer& overlay_source) -> bool {
                const Texture* overlay_texture = overlay_source.getColorTexture();
                const GLuint overlay_texture_id =
                    overlay_texture ? overlay_texture->getID() : 0u;
                if (overlay_texture_id == 0u) {
                    return true;
                }
                return m_compositor.compositeTexture(
                    RasterLayerSourceResolver::compositeStateForFramebuffer(
                        onion_state,
                        overlay_source),
                    overlay_texture_id,
                    onion_tint_mode,
                    tint,
                    &composite_session);
            };
            if (overlay_source && overlay_source->isValid()) {
                return composite_overlay_source(*overlay_source);
            }
            return true;
        };

        if (include_onion_skin) {
            for (auto it = previous_onion_drawings.rbegin();
                 it != previous_onion_drawings.rend();
                 ++it) {
                const std::size_t depth =
                    static_cast<std::size_t>(
                        std::distance(previous_onion_drawings.begin(), it.base())) -
                    1u;
                if (!composite_onion_drawing(
                        *it,
                        previous_tint,
                        onion_opacity_for_depth(composition.onion_skin, depth))) {
                    ENGINE_LOG_ERROR(
                        "CompositionRenderer::renderComposition - previous onion composite failed for layer %u drawing=%llu",
                        source.identity.layer_id,
                        static_cast<unsigned long long>(*it));
                    return false;
                }
            }
            for (auto it = next_onion_drawings.rbegin();
                 it != next_onion_drawings.rend();
                 ++it) {
                const std::size_t depth =
                    static_cast<std::size_t>(
                        std::distance(next_onion_drawings.begin(), it.base())) -
                    1u;
                if (!composite_onion_drawing(
                        *it,
                        next_tint,
                        onion_opacity_for_depth(composition.onion_skin, depth))) {
                    ENGINE_LOG_ERROR(
                        "CompositionRenderer::renderComposition - next onion composite failed for layer %u drawing=%llu",
                        source.identity.layer_id,
                        static_cast<unsigned long long>(*it));
                    return false;
                }
            }
        }

        const Framebuffer* resolved_source = nullptr;
        if (!m_raster_source_resolver.resolveCurrentFramebuffer(
                render_depth,
                source,
                false,
                &resolved_source)) {
            return false;
        }
        if (!resolved_source) {
            return true;
        }
        if (!composite_runtime_source(
                *resolved_source,
                RasterLayerSourceResolver::compositeStateForFramebuffer(
                    source.composite_state,
                    *resolved_source))) {
            return false;
        }

        if (render_debug_enabled()) {
            char label[128];
            std::snprintf(
                label,
                sizeof(label),
                "composition=%u after-layer=%u output",
                composition.id,
                source.identity.layer_id);
            const Texture* output_texture =
                composite_session.current_target->getColorTexture();
            render_debug_log_texture_summary(
                label,
                output_texture ? output_texture->getID() : 0u,
                composite_session.current_target->getWidth(),
                composite_session.current_target->getHeight());
        }
        return true;
    };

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

        if (layer.kind == LayerKind::Composition) {
            if (!composite_composition_layer(layer)) {
                return false;
            }
            continue;
        }
        if (!composite_raster_layer(layer)) {
            return false;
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
