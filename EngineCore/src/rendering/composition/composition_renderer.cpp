#include "rendering/composition/composition_renderer.h"

#include "core/numeric_utils.h"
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

std::size_t count_raster_layers(const Composition& composition) {
    return static_cast<std::size_t>(std::count_if(
        composition.layers.begin(),
        composition.layers.end(),
        [](const Layer& layer) {
            return raster_content(layer) != nullptr;
        }));
}

bool is_renderable_layer(const Layer& layer) {
    return layer.visible &&
           layer.opacity > 0.0f &&
           (layer.kind == LayerKind::Raster ||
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

const LayerRenderOutput* find_output_with_placement(
    const std::vector<LayerRenderOutput>& outputs,
    LayerRenderOutputPlacement placement) {
    for (const LayerRenderOutput& output : outputs) {
        if (output.placement == placement) {
            return &output;
        }
    }
    return nullptr;
}

std::uint64_t build_layer_stack_revision(
    const ProjectDocument& document,
    const Composition& composition,
    FrameTime frame,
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
    m_composition_source_resolver.reserveDepth(scratch_depth_count);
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
    m_composition_source_resolver.reserveDepth(scratch_depth_count);
    m_layer_cache = nullptr;
    m_layer_cache_quality_tier = 0u;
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
    m_composition_source_resolver.reserveDepth(scratch_depth_count);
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

bool CompositionRenderer::buildRenderPlan(
    const Composition& composition,
    FrameTime frame,
    std::size_t layer_end_exclusive,
    bool include_onion_skin,
    bool preserve_output_target,
    const Framebuffer& output_target,
    RenderPlan* out_plan) const {
    if (!out_plan) {
        return false;
    }

    out_plan->clear(RenderPlanInfo{
        composition.id,
        frame.frame_index,
        static_cast<std::uint32_t>(output_target.getWidth()),
        static_cast<std::uint32_t>(output_target.getHeight()),
    });

    const std::size_t layer_count =
        std::min(layer_end_exclusive, composition.layers.size());
    for (std::size_t layer_index = 0u; layer_index < layer_count; ++layer_index) {
        const Layer& layer = composition.layers[layer_index];
        if (!is_renderable_layer(layer)) {
            continue;
        }

        RenderNode& render_layer_node = out_plan->append(RenderNodeKind::RenderLayer);
        render_layer_node.layer_index = layer_index;
        render_layer_node.composition_id = composition.id;
        render_layer_node.layer_id = layer.id;
        render_layer_node.layer_kind = layer.kind;
        render_layer_node.include_onion_skin = include_onion_skin;
        render_layer_node.include_mask_step = layer.mask_stack_revision != 0u;
        render_layer_node.include_effect_step = layer.effect_stack.has_enabled_effects();

        if (render_layer_node.include_mask_step) {
            RenderNode& mask_node = out_plan->append(RenderNodeKind::ApplyMask);
            mask_node.layer_index = layer_index;
            mask_node.composition_id = composition.id;
            mask_node.layer_id = layer.id;
            mask_node.layer_kind = layer.kind;
        }
        if (render_layer_node.include_effect_step) {
            RenderNode& effect_node = out_plan->append(RenderNodeKind::ApplyEffects);
            effect_node.layer_index = layer_index;
            effect_node.composition_id = composition.id;
            effect_node.layer_id = layer.id;
            effect_node.layer_kind = layer.kind;
        }

        RasterLayerOverlayPlan overlay_plan;
        if (layer.kind == LayerKind::Raster) {
            if (!m_overlay_planner.buildRasterLayerPlan(
                    composition,
                    layer,
                    frame,
                    include_onion_skin,
                    &overlay_plan)) {
                return false;
            }
            for (const LayerOverlayInsert& overlay : overlay_plan.inserts) {
                if (overlay.placement != LayerOverlayPlacement::BeforeLayer) {
                    continue;
                }
                RenderNode& composite_node = out_plan->append(RenderNodeKind::CompositeItem);
                composite_node.layer_index = layer_index;
                composite_node.composition_id = composition.id;
                composite_node.layer_id = layer.id;
                composite_node.layer_kind = layer.kind;
                composite_node.output_placement = LayerRenderOutputPlacement::OverlayBeforeLayer;
            }
        }

        RenderNode& layer_composite_node = out_plan->append(RenderNodeKind::CompositeItem);
        layer_composite_node.layer_index = layer_index;
        layer_composite_node.composition_id = composition.id;
        layer_composite_node.layer_id = layer.id;
        layer_composite_node.layer_kind = layer.kind;
        layer_composite_node.output_placement = LayerRenderOutputPlacement::LayerContent;

        if (layer.kind == LayerKind::Raster) {
            for (const LayerOverlayInsert& overlay : overlay_plan.inserts) {
                if (overlay.placement != LayerOverlayPlacement::AfterLayer) {
                    continue;
                }
                RenderNode& composite_node = out_plan->append(RenderNodeKind::CompositeItem);
                composite_node.layer_index = layer_index;
                composite_node.composition_id = composition.id;
                composite_node.layer_id = layer.id;
                composite_node.layer_kind = layer.kind;
                composite_node.output_placement = LayerRenderOutputPlacement::OverlayAfterLayer;
            }
        }
    }

    RenderNode& present_node = out_plan->append(RenderNodeKind::Present);
    present_node.composition_id = composition.id;
    present_node.preserve_output_target = preserve_output_target;
    present_node.target_fbo_id = output_target.getID();
    present_node.target_width = static_cast<std::uint32_t>(output_target.getWidth());
    present_node.target_height = static_cast<std::uint32_t>(output_target.getHeight());

    RenderNode& readback_node = out_plan->append(RenderNodeKind::Readback);
    readback_node.composition_id = composition.id;
    readback_node.target_fbo_id = output_target.getID();
    readback_node.target_width = static_cast<std::uint32_t>(output_target.getWidth());
    readback_node.target_height = static_cast<std::uint32_t>(output_target.getHeight());
    readback_node.preserve_output_target = preserve_output_target;

    return true;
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

    RenderPlan frame_plan;
    if (!buildRenderPlan(
            composition,
            frame,
            layer_end_exclusive,
            include_onion_skin,
            preserve_output_target,
            output_target,
            &frame_plan)) {
        ENGINE_LOG_ERROR(
            "CompositionRenderer::renderComposition - failed to build render plan for composition %u",
            composition.id);
        return false;
    }

    if (render_debug_enabled()) {
        const std::string plan_dump = frame_plan.debugDump();
        ENGINE_LOG("[render.debug] %s", plan_dump.c_str());
    }

    struct LayerExecutionState {
        std::vector<LayerRenderOutput> outputs;
        std::size_t output_cursor = 0u;
    };
    const std::size_t layer_count =
        std::min(layer_end_exclusive, composition.layers.size());
    std::vector<LayerExecutionState> execution_layers(layer_count);

    std::vector<RenderNode>& plan_nodes = frame_plan.mutableNodes();
    for (RenderNode& node : plan_nodes) {
        switch (node.kind) {
        case RenderNodeKind::RenderLayer: {
            if (node.layer_index >= layer_count) {
                return false;
            }
            const Layer& layer = composition.layers[node.layer_index];
            LayerExecutionState& layer_state = execution_layers[node.layer_index];
            layer_state.outputs.clear();
            layer_state.output_cursor = 0u;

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
                    layer_state.outputs.push_back(composition_output);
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
                            m_layer_cache,
                            m_layer_cache_quality_tier,
                        },
                        &layer_state.outputs)) {
                    return false;
                }
            }
            if (const LayerRenderOutput* layer_content_output =
                    find_output_with_placement(
                        layer_state.outputs,
                        LayerRenderOutputPlacement::LayerContent)) {
                if (layer_content_output->source_framebuffer &&
                    layer_content_output->source_framebuffer->isValid()) {
                    node.source_fbo_id = layer_content_output->source_framebuffer->getID();
                    node.source_width = static_cast<std::uint32_t>(
                        layer_content_output->source_framebuffer->getWidth());
                    node.source_height = static_cast<std::uint32_t>(
                        layer_content_output->source_framebuffer->getHeight());
                    const Texture* source_texture =
                        layer_content_output->source_framebuffer->getColorTexture();
                    node.source_texture_id = source_texture ? source_texture->getID() : 0u;
                }
            }
            break;
        }
        case RenderNodeKind::ApplyMask:
        case RenderNodeKind::ApplyEffects: {
            if (node.layer_index >= layer_count) {
                return false;
            }
            const LayerExecutionState& layer_state = execution_layers[node.layer_index];
            const LayerRenderOutput* layer_content_output = find_output_with_placement(
                layer_state.outputs,
                LayerRenderOutputPlacement::LayerContent);
            if (layer_content_output &&
                layer_content_output->source_framebuffer &&
                layer_content_output->source_framebuffer->isValid()) {
                node.source_fbo_id = layer_content_output->source_framebuffer->getID();
                node.source_width = static_cast<std::uint32_t>(
                    layer_content_output->source_framebuffer->getWidth());
                node.source_height = static_cast<std::uint32_t>(
                    layer_content_output->source_framebuffer->getHeight());
                const Texture* source_texture =
                    layer_content_output->source_framebuffer->getColorTexture();
                node.source_texture_id = source_texture ? source_texture->getID() : 0u;
            }
            node.target_fbo_id =
                composite_session.current_target
                ? composite_session.current_target->getID()
                : 0u;
            node.target_width =
                composite_session.current_target
                ? static_cast<std::uint32_t>(composite_session.current_target->getWidth())
                : 0u;
            node.target_height =
                composite_session.current_target
                ? static_cast<std::uint32_t>(composite_session.current_target->getHeight())
                : 0u;
            break;
        }
        case RenderNodeKind::CompositeItem: {
            if (node.layer_index >= layer_count) {
                return false;
            }
            const Layer& layer = composition.layers[node.layer_index];
            LayerExecutionState& layer_state = execution_layers[node.layer_index];
            const LayerRenderOutput* output = nullptr;
            if (!take_next_output_with_placement(
                    layer_state.outputs,
                    &layer_state.output_cursor,
                    node.output_placement,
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

            node.source_texture_id = layer_texture;
            node.source_fbo_id = output->source_framebuffer->getID();
            node.source_width =
                static_cast<std::uint32_t>(output->source_framebuffer->getWidth());
            node.source_height =
                static_cast<std::uint32_t>(output->source_framebuffer->getHeight());
            node.target_fbo_id =
                composite_session.current_target
                ? composite_session.current_target->getID()
                : 0u;
            node.target_width =
                composite_session.current_target
                ? static_cast<std::uint32_t>(composite_session.current_target->getWidth())
                : 0u;
            node.target_height =
                composite_session.current_target
                ? static_cast<std::uint32_t>(composite_session.current_target->getHeight())
                : 0u;

            if (!m_compositor.compositeTexture(
                    output->composite_state,
                    layer_texture,
                    output->tint_mode,
                    output->tint,
                    &composite_session)) {
                ENGINE_LOG_ERROR(
                    "CompositionRenderer::renderComposition - composite failed for layer %u",
                    layer.id);
                return false;
            }
            break;
        }
        case RenderNodeKind::Present:
            m_compositor.finalize(
                node.preserve_output_target,
                output_target,
                &composite_session,
                out_final_output);
            break;
        case RenderNodeKind::Readback: {
            const Framebuffer* final_output = out_final_output ? *out_final_output : nullptr;
            if (!final_output) {
                final_output = m_compositor.currentOutput();
            }
            if (final_output && final_output->isValid()) {
                node.source_fbo_id = final_output->getID();
                node.source_width = static_cast<std::uint32_t>(final_output->getWidth());
                node.source_height = static_cast<std::uint32_t>(final_output->getHeight());
                const Texture* source_texture = final_output->getColorTexture();
                node.source_texture_id = source_texture ? source_texture->getID() : 0u;
            }
            break;
        }
        }
    }

    if (render_debug_enabled()) {
        const std::string executed_plan_dump = frame_plan.debugDump();
        ENGINE_LOG("[render.debug] executed %s", executed_plan_dump.c_str());
    }

    if (render_depth == 0u) {
        m_render_plan = frame_plan;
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

std::string CompositionRenderer::debugDescribeLastRenderPlan() const {
    return m_render_plan.debugDump();
}

} // namespace AnimationAPP
