#include "rendering/composition/composition_renderer.h"

#include "common/log.h"
#include "common/time.h"
#include "gpu/gl_helpers.h"
#include "gpu/gl_includes.h"
#include "project/effect_instance_utils.h"
#include "project/layer.h"
#include "rendering/color_space.h"
#include "rendering/composition/frame_cache_key_builders.h"
#include "rendering/composition/layer_mask_source_resolver.h"
#include "rendering/frame_node_metadata.h"
#include "rendering/render_debug.h"
#include "rendering/render_target_desc.h"
#include "rendering/render_target_utils.h"
#include "rendering/visual_transform.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace AnimationAPP {

namespace {

struct RenderTargetSelection {
    int width = 0;
    int height = 0;
    glm::mat3 target_to_composition = glm::mat3(1.0f);
};

RenderTargetSelection select_render_target(
    const Composition& composition,
    const CompositionRenderRequest& request) {
    RenderTargetSelection selection;
    const RasterProxyLevel proxy_level =
        raster_proxy_level_from_quality_tier(request.quality_tier);
    selection.width = static_cast<int>(
        raster_proxy_dimension(composition.width, proxy_level));
    selection.height = static_cast<int>(
        raster_proxy_dimension(composition.height, proxy_level));

    if (request.responsive_preview &&
        request.preview_target_width > 0u &&
        request.preview_target_height > 0u &&
        request.preview_target_width <= composition.width &&
        request.preview_target_height <= composition.height) {
        selection.width = (std::min)(
            selection.width,
            static_cast<int>(request.preview_target_width));
        selection.height = (std::min)(
            selection.height,
            static_cast<int>(request.preview_target_height));
    }

    selection.width = (std::max)(1, selection.width);
    selection.height = (std::max)(1, selection.height);
    if (selection.width != static_cast<int>(composition.width)) {
        selection.target_to_composition[0][0] =
            static_cast<float>(composition.width) /
            static_cast<float>(selection.width);
    }
    if (selection.height != static_cast<int>(composition.height)) {
        selection.target_to_composition[1][1] =
            static_cast<float>(composition.height) /
            static_cast<float>(selection.height);
    }
    return selection;
}

glm::mat3 target_to_composition_for_framebuffer(
    const Composition& composition,
    const Framebuffer& output_target) {
    glm::mat3 matrix(1.0f);
    if (output_target.getWidth() > 0 &&
        output_target.getWidth() != static_cast<int>(composition.width)) {
        matrix[0][0] =
            static_cast<float>(composition.width) /
            static_cast<float>(output_target.getWidth());
    }
    if (output_target.getHeight() > 0 &&
        output_target.getHeight() != static_cast<int>(composition.height)) {
        matrix[1][1] =
            static_cast<float>(composition.height) /
            static_cast<float>(output_target.getHeight());
    }
    return matrix;
}

bool should_render_layer_as_mask_source_edit_overlay(
    const Composition& composition,
    const Layer& layer) {
    return composition.active_layer_id == layer.id &&
           layer_is_assigned_mask_source(composition, layer.id);
}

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

bool layer_uses_temporal_effects(
    const Layer& layer,
    FrameTime frame,
    const EffectPackageIndex* effect_package_index,
    EvaluatedEffectsCache& evaluated_effects_cache) {
    if (effect_package_index == nullptr ||
        !layer.effect_stack.has_enabled_effects()) {
        return false;
    }
    const std::vector<Effect>& evaluated_effects =
        evaluate_layer_effects_cached(evaluated_effects_cache, layer, frame);
    for (const Effect& effect : evaluated_effects) {
        if (!effect.enabled || effect.effect_id.empty()) {
            continue;
        }
        const EffectPackage* package =
            effect_package_index->find_by_id(effect.effect_id);
        if (package != nullptr &&
            (package->time_dependent ||
             effect_package_uses_previous_frame(*package))) {
            return true;
        }
    }
    return false;
}

bool composition_uses_temporal_effects(
    const ProjectDocument& document,
    const Composition& composition,
    FrameTime frame,
    const EffectPackageIndex* effect_package_index,
    EvaluatedEffectsCache& evaluated_effects_cache,
    std::vector<std::uint32_t>& recursion_stack) {
    RecursionStackScope recursion_scope(recursion_stack, composition.id);
    if (!recursion_scope.pushed()) {
        return false;
    }
    for (const Layer& layer : composition.layers) {
        if (layer_uses_temporal_effects(
                layer,
                frame,
                effect_package_index,
                evaluated_effects_cache)) {
            return true;
        }
        const CompositionLayerContent* content = composition_content(layer);
        if (!content) {
            continue;
        }
        const Composition* child =
            find_composition_by_id(document, content->source_composition_id);
        if (child == nullptr) {
            continue;
        }
        if (composition_uses_temporal_effects(
                document,
                *child,
                frame,
                effect_package_index,
                evaluated_effects_cache,
                recursion_stack)) {
            return true;
        }
    }
    return false;
}

const char* layer_step_kind_name(LayerStepKind kind) {
    switch (kind) {
    case LayerStepKind::RenderLayer:
        return "RenderLayer";
    case LayerStepKind::ApplyEffects:
        return "ApplyEffects";
    case LayerStepKind::ApplyMask:
        return "ApplyMask";
    case LayerStepKind::CompositeItem:
        return "CompositeItem";
    }
    return "Unknown";
}

const char* output_placement_name(LayerRenderOutputPlacement placement) {
    switch (placement) {
    case LayerRenderOutputPlacement::LayerContent:
        return "LayerContent";
    case LayerRenderOutputPlacement::OverlayBeforeLayer:
        return "OverlayBeforeLayer";
    case LayerRenderOutputPlacement::OverlayAfterLayer:
        return "OverlayAfterLayer";
    }
    return "Unknown";
}

const char* debug_layer_kind_name(LayerKind kind) {
    return AnimationAPP::layer_kind_name(kind);
}

LayerRenderTransform make_adjustment_render_transform(
    const Layer& layer,
    const Composition& composition,
    const Framebuffer& framebuffer) {
    LayerRenderTransform transform;
    transform.composition_id = composition.id;
    transform.layer_id = layer.id;
    transform.target_kind = TransformTargetKind::Layer;
    transform.opacity = 1.0f;
    transform.source_geometry = make_full_source_geometry(
        static_cast<std::uint32_t>(framebuffer.getWidth()),
        static_cast<std::uint32_t>(framebuffer.getHeight()),
        composition.render_revision);
    return transform;
}

std::string debug_dump_render_steps(
    std::uint32_t composition_id,
    FrameTime frame,
    const Framebuffer& output_target,
    const Framebuffer* composite_target,
    std::size_t layer_index,
    std::uint32_t layer_id,
    LayerKind layer_kind,
    const std::vector<LayerStepResult>& steps) {
    char header[256];
    std::snprintf(
        header,
        sizeof(header),
        "comp=%u frame=%lld output=%ux%u layer_index=%zu layer=%u layer_kind=%s steps=%zu",
        composition_id,
        static_cast<long long>(frame.frame_index),
        static_cast<unsigned>(output_target.getWidth()),
        static_cast<unsigned>(output_target.getHeight()),
        layer_index,
        layer_id,
        debug_layer_kind_name(layer_kind),
        steps.size());
    std::string dump(header);
    for (std::size_t i = 0u; i < steps.size(); ++i) {
        const LayerStepResult& step = steps[i];
        FramebufferMetadata fb_metadata;
        if (step.kind != LayerStepKind::CompositeItem) {
            writeSourceMetadata(step.input_framebuffer, &fb_metadata);
            writeTargetMetadata(step.output_framebuffer, &fb_metadata);
        } else {
            writeSourceMetadata(step.output_framebuffer, &fb_metadata);
            writeTargetMetadata(composite_target, &fb_metadata);
        }

        char line[512];
        std::snprintf(
            line,
            sizeof(line),
            "\n  [%zu] kind=%s placement=%s src_tex=%u src_fbo=%u src=%ux%u dst_fbo=%u dst=%ux%u cached=%u",
            i,
            layer_step_kind_name(step.kind),
            output_placement_name(step.output_placement),
            fb_metadata.source_texture_id,
            fb_metadata.source_fbo_id,
            fb_metadata.source_width,
            fb_metadata.source_height,
            fb_metadata.target_fbo_id,
            fb_metadata.target_width,
            fb_metadata.target_height,
            step.from_cache ? 1u : 0u);
        dump += line;
    }
    return dump;
}

} // namespace

CompositionRenderer::CompositionRenderer(
    LayerCompositePass* layer_composite_pass,
    EffectExecutor* effect_executor,
    const EffectPackageIndex* effect_package_index)
    : m_layer_composite_pass(layer_composite_pass),
      m_raster_source_resolver(layer_composite_pass),
      m_media_source_resolver(),
      m_compositor(layer_composite_pass),
      m_layer_post_processor(
          effect_executor,
          effect_package_index,
          &m_evaluated_effects_cache),
      m_raster_layer_renderer(
          &m_raster_source_resolver,
          &m_layer_post_processor,
          &m_overlay_planner),
      m_composition_layer_renderer(
          &m_composition_source_resolver,
          &m_raster_source_resolver,
          &m_layer_post_processor),
      m_media_layer_renderer(
          &m_media_source_resolver,
          &m_raster_source_resolver,
          &m_layer_post_processor),
      m_effect_package_index(effect_package_index) {}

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
    m_media_source_resolver.shutdown();
    m_solid_output.destroy();
}

void CompositionRenderer::discardMediaSource(const MediaLayerContent& content) {
    m_media_source_resolver.discardSource(content);
}

bool CompositionRenderer::ensureOutputSize(int width, int height) {
    return m_compositor.ensureOutputSize(width, height);
}

bool CompositionRenderer::renderSolidLayer(
    const Layer& layer,
    const Composition& composition,
    const RasterLayerRuntimeLookup& runtime_lookup,
    FrameTime frame,
    FrameCache* cache,
    std::uint32_t quality_tier,
    std::size_t render_depth,
    CompositionCompositor::Session& composite_session) {
    if (!is_solid_layer(layer)) {
        return false;
    }
    if (!ensure_framebuffer_target(
            m_solid_output,
            "SolidLayerOutput",
            make_linear_canvas_desc(composition.width, composition.height))) {
        ENGINE_LOG_ERROR(
            "CompositionRenderer::renderSolidLayer - failed to ensure solid FBO");
        return false;
    }
    // Solid layer UI color is straight sRGB. The compositor blends in
    // linear space, so decode sRGB -> linear here and premultiply alpha
    // before clearing the FBO. The post-processor then applies the layer's
    // effects/masks before the compositor blends the result onto the
    // accumulator with the layer's own blend mode / opacity.
    const glm::vec4 linear_rgba = color_space::srgb_to_linear_rgba(glm::vec4(
        layer.solid_rgba[0], layer.solid_rgba[1],
        layer.solid_rgba[2], layer.solid_rgba[3]));
    const float alpha = linear_rgba.a;
    const glm::vec4 premultiplied(
        linear_rgba.r * alpha,
        linear_rgba.g * alpha,
        linear_rgba.b * alpha,
        alpha);
    GlHelpers::bindFramebuffer(m_solid_output);
    glViewport(0, 0, m_solid_output.getWidth(), m_solid_output.getHeight());
    glClearColor(
        premultiplied.r, premultiplied.g, premultiplied.b, premultiplied.a);
    glClear(GL_COLOR_BUFFER_BIT);
    GlHelpers::bindDefaultFramebuffer();

    // Anchor the solid quad at the full composition extent so transforms
    // (position/scale/rotation) still drive the visible region.
    const ResolvedSourceGeometry source_geometry = make_full_source_geometry(
        composition.width, composition.height, layer.content_revision);
    LayerRenderTransform render_transform;
    if (!build_layer_render_transform(
            composition,
            layer,
            frame,
            TransformTargetKind::Layer,
            0u,
            source_geometry,
            &render_transform)) {
        ENGINE_LOG_ERROR(
            "CompositionRenderer::renderSolidLayer - failed to build transform for layer %u",
            layer.id);
        return false;
    }

    // Resolve raster mask sources. Solid layers consume the same mask
    // pipeline as raster/composition layers — only the source layer kind
    // is constrained to raster by the resolver.
    std::vector<LayerMaskSourceInput> mask_source_inputs;
    if (!resolve_layer_mask_source_inputs(
            composition,
            layer,
            runtime_lookup,
            frame,
            render_depth,
            cache,
            quality_tier,
            m_raster_source_resolver,
            m_layer_post_processor,
            &mask_source_inputs)) {
        ENGINE_LOG_ERROR(
            "CompositionRenderer::renderSolidLayer - failed to resolve mask sources for layer %u",
            layer.id);
        return false;
    }

    // Route the cleared solid FBO through the standard post-processor so
    // effects (e.g. fill/tint) and masks run on the same pipeline as
    // raster/composition layers.
    std::vector<LayerStepResult> steps;
    if (!m_layer_post_processor.buildLayerContent(
            LayerPostProcessRequest{
                &layer,
                frame,
                nullptr,
                &m_solid_output,
                nullptr,
                cache,
                nullptr,
                mask_source_inputs.empty() ? nullptr : &mask_source_inputs,
                nullptr,
                composition.width,
                composition.height,
                composition.fps_num,
                composition.fps_den,
            },
            render_transform,
            &steps)) {
        ENGINE_LOG_ERROR(
            "CompositionRenderer::renderSolidLayer - post-process failed for layer %u",
            layer.id);
        return false;
    }

    for (const LayerStepResult& step : steps) {
        if (step.kind != LayerStepKind::CompositeItem) {
            continue;
        }
        if (!step.output_framebuffer || !step.output_framebuffer->isValid()) {
            ENGINE_LOG_ERROR(
                "CompositionRenderer::renderSolidLayer - invalid post-process output for layer %u",
                layer.id);
            return false;
        }
        const Texture* source_texture = step.output_framebuffer->getColorTexture();
        const GLuint layer_texture = source_texture ? source_texture->getID() : 0u;
        if (layer_texture == 0u) {
            ENGINE_LOG_ERROR(
                "CompositionRenderer::renderSolidLayer - missing texture for layer %u",
                layer.id);
            return false;
        }
        if (!m_compositor.compositeTexture(
                step.render_transform,
                layer_texture,
                step.blend_mode,
                step.tint_mode,
                step.tint,
                &composite_session)) {
            ENGINE_LOG_ERROR(
                "CompositionRenderer::renderSolidLayer - composite failed for layer %u",
                layer.id);
            return false;
        }
    }
    composite_session.has_composited_content = true;
    return true;
}

bool CompositionRenderer::renderComposition(
    const ProjectDocument& document,
    std::uint32_t composition_id,
    FrameTime frame,
    const RasterLayerRuntimeLookup& runtime_lookup) {
    CompositionRenderRequest request;
    request.document = &document;
    request.composition_id = composition_id;
    request.frame = frame;
    request.runtime_lookup = &runtime_lookup;
    request.quality_tier = 0u;
    request.cache_tier = FrameCacheTier::CompositionPreview;
    request.include_onion_skin = true;
    return renderDirect(request);
}

bool CompositionRenderer::renderDirect(const CompositionRenderRequest& request) {
    if (!request.document || !request.runtime_lookup) {
        return false;
    }
    const Composition* composition = find_composition_by_id(
        *request.document, request.composition_id);
    if (!composition) {
        ENGINE_LOG_ERROR(
            "CompositionRenderer::renderComposition - composition %u not found",
            request.composition_id);
        return false;
    }
    const RenderTargetSelection target_selection =
        select_render_target(*composition, request);
    if (!ensureOutputSize(target_selection.width, target_selection.height)) {
        ENGINE_LOG_ERROR("CompositionRenderer::renderComposition - failed to ensure output size");
        return false;
    }
    Framebuffer* output_target = m_compositor.outputTarget();
    if (!output_target) {
        ENGINE_LOG_ERROR("CompositionRenderer::renderComposition - compositor output target unavailable");
        return false;
    }
    const std::size_t scratch_depth_count =
        request.document->compositions.size() + 1u;
    m_compositor.reserveDepth(scratch_depth_count);
    m_composition_source_resolver.reserveDepth(scratch_depth_count);
    m_recursion_stack.clear();
    m_recursion_stack.reserve(scratch_depth_count);
    m_evaluated_effects_cache.clear();
    m_media_source_resolver.beginFrameResolve();
    return renderCompositionToTarget(
        *request.document,
        *composition,
        *request.runtime_lookup,
        nullptr,
        0u,
        request.frame,
        *output_target,
        composition->layers.size(),
        request.include_onion_skin,
        false,
        target_selection.target_to_composition,
        nullptr,
        m_recursion_stack);
}

bool CompositionRenderer::renderWithCache(
    FrameCache* cache,
    const CompositionRenderRequest& request) {
    if (!request.document || !request.runtime_lookup) {
        return false;
    }
    if (!cache || debug_force_render_enabled()) {
        return renderDirect(request);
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

    // Cache hit short-circuits before any GL work. On miss, render directly
    // into the reserved cache target and let FrameCache decide whether the
    // measured render cost justifies keeping the preview entry resident.
    const RenderTargetSelection target_selection =
        select_render_target(*composition, request);
    Framebuffer* target = nullptr;
    bool include_onion_skin = request.include_onion_skin;
    bool preserve_output_target = true;
    glm::mat3 target_to_composition = target_selection.target_to_composition;
    FrameCacheKey key{};
    FrameCache* layer_cache = cache;
    std::uint32_t layer_cache_quality_tier = request.quality_tier;

    if (request.responsive_preview && playback_trace_enabled()) {
        if (target_selection.width != static_cast<int>(composition->width) ||
            target_selection.height != static_cast<int>(composition->height)) {
            ENGINE_LOG(
                "[playback.trace] responsive_preview comp=%u frame=%lld target=%dx%d full=%ux%u scale=%.4f",
                composition->id,
                static_cast<long long>(request.frame.frame_index),
                target_selection.width,
                target_selection.height,
                composition->width,
                composition->height,
                static_cast<double>(target_selection.width) /
                    static_cast<double>(composition->width));
        } else {
            ENGINE_LOG(
                "[playback.trace] responsive_preview fallback=full_res reason=invalid_request comp=%u frame=%lld requested=%ux%u full=%ux%u",
                composition->id,
                static_cast<long long>(request.frame.frame_index),
                request.preview_target_width,
                request.preview_target_height,
                composition->width,
                composition->height);
        }
    }

    key.tier = request.cache_tier;
    key.composition_id = composition->id;
    key.frame_index = request.frame.to_frame_units();
    key.output_width = static_cast<std::uint32_t>(target_selection.width);
    key.output_height = static_cast<std::uint32_t>(target_selection.height);
    key.quality_tier = request.quality_tier;
    key.composition_revision = composition->render_revision;
    key.settings_revision = build_composition_settings_revision(*composition);
    m_revision_stack.clear();
    m_evaluated_effects_cache.clear();
    key.layer_stack_revision = build_layer_stack_revision(
        *request.document,
        *composition,
        request.frame,
        m_revision_stack,
        m_evaluated_effects_cache);
    key.onion_skin_revision = build_onion_skin_revision(composition->onion_skin);

    std::vector<std::uint32_t> temporal_recursion_stack;
    const bool disable_preview_store =
        request.cache_tier == FrameCacheTier::CompositionPreview &&
        composition_uses_temporal_effects(
            *request.document,
            *composition,
            request.frame,
            m_effect_package_index,
            m_evaluated_effects_cache,
            temporal_recursion_stack);
    if (disable_preview_store) {
        return renderDirect(request);
    }
    if (request.cache_tier == FrameCacheTier::CompositionPreview) {
        // Phase 4 policy: preview-level reuse should come from the top-level
        // composition entry, not nested composition or post-effect sub-caches.
        layer_cache = nullptr;
        layer_cache_quality_tier = 0u;
    }

    m_media_source_resolver.beginFrameResolve();
    if (Framebuffer* cached = cache->find(key)) {
        m_compositor.setCurrentOutput(cached);
        return true;
    }
    target = cache->acquireWriteTarget(
        key,
        target_selection.width,
        target_selection.height);
    if (!target) {
        return renderDirect(request);
    }

    const std::size_t scratch_depth_count =
        request.document->compositions.size() + 1u;
    m_compositor.reserveDepth(scratch_depth_count);
    m_composition_source_resolver.reserveDepth(scratch_depth_count);
    m_recursion_stack.clear();
    m_recursion_stack.reserve(scratch_depth_count);
    m_revision_stack.clear();
    m_evaluated_effects_cache.clear();
    m_media_source_resolver.beginFrameResolve();
    const auto render_started_at = Time::now();
    if (!renderCompositionToTarget(
            *request.document,
            *composition,
            *request.runtime_lookup,
            layer_cache,
            layer_cache_quality_tier,
            request.frame,
            *target,
            composition->layers.size(),
            include_onion_skin,
            preserve_output_target,
            target_to_composition,
            nullptr,
            m_recursion_stack)) {
        return false;
    }
    const auto render_finished_at = Time::now();
    const std::uint64_t render_cost_us =
        static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::microseconds>(
                render_finished_at - render_started_at)
                .count());
    const bool stored = cache->markFilled(
        key,
        request.cache_admission,
        render_cost_us,
        request.frame_budget_us);
    if (!stored && request.cache_tier == FrameCacheTier::CompositionPreview) {
        return renderDirect(request);
    }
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
    const std::size_t scratch_depth_count = document.compositions.size() + 1u;
    m_compositor.reserveDepth(scratch_depth_count);
    m_composition_source_resolver.reserveDepth(scratch_depth_count);
    m_recursion_stack.clear();
    m_recursion_stack.reserve(scratch_depth_count);
    m_media_source_resolver.beginFrameResolve();
    return renderCompositionToTarget(
        document,
        *composition,
        runtime_lookup,
        nullptr,
        0u,
        frame,
        output_target,
        std::min(layer_end_exclusive, composition->layers.size()),
        false,
        true,
        glm::mat3(1.0f),
        nullptr,
        m_recursion_stack);
}

bool CompositionRenderer::renderChildComposition(
    const CompositionRenderer::NestedCompositionRenderRequest& request,
    Framebuffer& output_target,
    const Framebuffer** out_final_output) {
    if (!request.document ||
        !request.composition ||
        !request.runtime_lookup ||
        !request.recursion_stack) {
        return false;
    }
    const glm::mat3 target_to_composition =
        target_to_composition_for_framebuffer(*request.composition, output_target);
    return renderCompositionToTarget(
        *request.document,
        *request.composition,
        *request.runtime_lookup,
        request.cache,
        request.quality_tier,
        request.frame,
        output_target,
        request.layer_end_exclusive,
        request.include_onion_skin,
        request.preserve_output_target,
        target_to_composition,
        out_final_output,
        *request.recursion_stack);
}

bool CompositionRenderer::renderCompositionToTarget(
    const ProjectDocument& document,
    const Composition& composition,
    const RasterLayerRuntimeLookup& runtime_lookup,
    FrameCache* layer_cache,
    std::uint32_t layer_cache_quality_tier,
    FrameTime frame,
    Framebuffer& output_target,
    std::size_t layer_end_exclusive,
    bool include_onion_skin,
    bool preserve_output_target,
    const glm::mat3& target_to_composition,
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
        const std::size_t raster_payload_count = std::count_if(
            composition.layers.begin(), composition.layers.end(),
            [](const Layer& l) { return raster_content(l) != nullptr; });
        ENGINE_LOG(
            "[render.debug] CompositionRenderer::render composition=%u size=%ux%u layers=%zu raster_payloads=%zu output_fbo=%u output_size=%dx%d bg=(%.3f,%.3f,%.3f,%.3f)",
            composition.id,
            composition.width,
            composition.height,
            std::min(layer_end_exclusive, composition.layers.size()),
            raster_payload_count,
            output_target.getID(),
            output_target.getWidth(),
            output_target.getHeight(),
            bg[0],
            bg[1],
            bg[2],
            bg[3]);
    }

    const std::size_t layer_count =
        std::min(layer_end_exclusive, composition.layers.size());
    CompositionCompositor::Session composite_session;
    if (!m_compositor.begin(
            output_target,
            background,
            render_depth,
            target_to_composition,
            &composite_session)) {
        return false;
    }

    for (std::size_t layer_index = 0u; layer_index < layer_count; ++layer_index) {
        const Layer& layer = composition.layers[layer_index];
        if (!is_renderable_layer(layer, frame)) {
            continue;
        }
        if (!should_render_layer_as_mask_source_edit_overlay(composition, layer) &&
            layer_is_assigned_mask_source(composition, layer.id)) {
            continue;
        }

        std::vector<LayerStepResult> steps;

        if (layer.kind == LayerKind::Adjustment) {
            std::vector<LayerMaskSourceInput> mask_source_inputs;
            if (!resolve_layer_mask_source_inputs(
                    composition,
                    layer,
                    runtime_lookup,
                    frame,
                    render_depth,
                    layer_cache,
                    layer_cache_quality_tier,
                    m_raster_source_resolver,
                    m_layer_post_processor,
                    &mask_source_inputs)) {
                return false;
            }

            const Framebuffer* adjusted_output = nullptr;
            const LayerRenderTransform adjustment_transform =
                make_adjustment_render_transform(
                    layer,
                    composition,
                    *composite_session.current_target);
            if (!m_layer_post_processor.process(
                    LayerPostProcessRequest{
                        &layer,
                        frame,
                        nullptr,
                        composite_session.current_target,
                        composite_session.current_target,
                        nullptr,
                        nullptr,
                        mask_source_inputs.empty() ? nullptr : &mask_source_inputs,
                        &adjustment_transform,
                        composition.width,
                        composition.height,
                        composition.fps_num,
                        composition.fps_den,
                    },
                    &adjusted_output,
                    &steps)) {
                return false;
            }
            if (!adjusted_output || !adjusted_output->isValid()) {
                ENGINE_LOG_ERROR(
                    "CompositionRenderer::renderComposition - invalid adjustment output for layer %u",
                    layer.id);
                return false;
            }
            if (adjusted_output != composite_session.current_target &&
                !GlHelpers::copyFramebufferColor(
                    *adjusted_output,
                    *composite_session.current_target)) {
                ENGINE_LOG_ERROR(
                    "CompositionRenderer::renderComposition - failed to overwrite accumulator for adjustment layer %u",
                    layer.id);
                return false;
            }
            composite_session.has_composited_content = true;
        } else if (layer.kind == LayerKind::Solid) {
            if (!renderSolidLayer(
                    layer,
                    composition,
                    runtime_lookup,
                    frame,
                    layer_cache,
                    layer_cache_quality_tier,
                    render_depth,
                    composite_session)) {
                ENGINE_LOG_ERROR(
                    "CompositionRenderer::renderComposition - solid layer %u failed",
                    layer.id);
                return false;
            }
        } else if (layer.kind == LayerKind::Composition) {
            if (!m_composition_layer_renderer.renderLayer(
                    CompositionLayerRenderer::Request{
                        &document,
                        &composition,
                        &layer,
                        frame,
                        recursion_stack.size(),
                        &runtime_lookup,
                        layer_cache,
                        layer_cache_quality_tier,
                        &recursion_stack,
                        this,
                    },
                    &steps)) {
                return false;
            }
        } else if (layer.kind == LayerKind::Media) {
            if (!m_media_layer_renderer.renderLayer(
                    MediaLayerRenderer::Request{
                        &composition,
                        &layer,
                        &runtime_lookup,
                        frame,
                        render_depth,
                        layer_cache,
                        layer_cache_quality_tier,
                    },
                    &steps)) {
                return false;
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
                        layer_cache,
                        layer_cache_quality_tier,
                    },
                    &steps)) {
                return false;
            }
        } else if (layer.kind == LayerKind::Audio) {
            continue;
        }

        if (render_debug_enabled()) {
            const std::string step_dump = debug_dump_render_steps(
                composition.id,
                frame,
                output_target,
                composite_session.current_target,
                layer_index,
                layer.id,
                layer.kind,
                steps);
            ENGINE_LOG("[render.debug] layer %s", step_dump.c_str());
        }

        for (const LayerStepResult& step : steps) {
            if (step.kind != LayerStepKind::CompositeItem) {
                continue;
            }
            if (!step.output_framebuffer || !step.output_framebuffer->isValid()) {
                ENGINE_LOG_ERROR(
                    "CompositionRenderer::renderComposition - invalid layer output for layer %u",
                    layer.id);
                return false;
            }
            const Texture* source_texture = step.output_framebuffer->getColorTexture();
            const GLuint layer_texture = source_texture ? source_texture->getID() : 0u;
            if (layer_texture == 0u) {
                ENGINE_LOG_ERROR(
                    "CompositionRenderer::renderComposition - missing layer texture for layer %u",
                    layer.id);
                return false;
            }

            if (!m_compositor.compositeTexture(
                    step.render_transform,
                    layer_texture,
                    step.blend_mode,
                    step.tint_mode,
                    step.tint,
                    &composite_session)) {
                ENGINE_LOG_ERROR(
                    "CompositionRenderer::renderComposition - composite failed for layer %u",
                    layer.id);
                return false;
            }
        }
    }

    const Framebuffer* final_output = nullptr;
    m_compositor.finalize(
        preserve_output_target,
        output_target,
        &composite_session,
        &final_output);
    if (out_final_output) {
        *out_final_output = final_output;
    }

    if (render_depth == 0u) {
        m_last_render_info = LastCompositionRenderInfo{
            composition.id,
            frame.frame_index,
            static_cast<std::uint32_t>(output_target.getWidth()),
            static_cast<std::uint32_t>(output_target.getHeight()),
        };
    }

    render_debug_log_gl_errors("CompositionRenderer::renderComposition");
    return true;
}

const Framebuffer* CompositionRenderer::currentOutput() const {
    return m_compositor.currentOutput();
}

const LastCompositionRenderInfo& CompositionRenderer::lastRenderInfo() const {
    return m_last_render_info;
}

void CompositionRenderer::reloadMediaShaders() {
    ENGINE_LOG("CompositionRenderer::reloadMediaShaders - reloading media shaders");
    m_media_source_resolver.reloadShaders();
}

void CompositionRenderer::invalidateEffectRuntimes() {
    m_layer_post_processor.invalidateEffectRuntimes();
}

void CompositionRenderer::setEffectResultSessionIdentity(
    const std::string& session_identity) {
    m_layer_post_processor.setEffectResultSessionIdentity(session_identity);
}

void CompositionRenderer::setPreviewFrameDropPolicy(bool allow_frame_drop) {
    m_media_source_resolver.setPreviewFrameDropPolicy(allow_frame_drop);
}

void CompositionRenderer::setPreviewPlaybackActive(bool active) {
    m_media_source_resolver.setPreviewPlaybackActive(active);
}

void CompositionRenderer::setHardwareCapabilities(
    const media::HardwareCapabilities* hardware_caps) {
    m_media_source_resolver.setHardwareCapabilities(hardware_caps);
}

void CompositionRenderer::setPreferredDecodeBackend(
    MediaDecodeBackend backend) {
    m_media_source_resolver.setPreferredDecodeBackend(backend);
}

bool CompositionRenderer::hasPendingMediaDecodeWork() const {
    return m_media_source_resolver.hasPendingDecodeWork();
}

} // namespace AnimationAPP
