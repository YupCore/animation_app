#include "rendering/composition/composition_renderer.h"

#include "common/log.h"
#include "rendering/color_space.h"
#include "rendering/composition/frame_cache_key_builders.h"
#include "rendering/frame_node_metadata.h"
#include "rendering/render_debug.h"
#include "rendering/render_target_utils.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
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

const char* layer_step_kind_name(LayerStepKind kind) {
    switch (kind) {
    case LayerStepKind::RenderLayer:
        return "RenderLayer";
    case LayerStepKind::ApplyMask:
        return "ApplyMask";
    case LayerStepKind::ApplyEffects:
        return "ApplyEffects";
    case LayerStepKind::ApplyAdjustments:
        return "ApplyAdjustments";
    case LayerStepKind::CompositeItem:
        return "CompositeItem";
    }
    return "Unknown";
}

const char* layer_kind_name(LayerKind kind) {
    switch (kind) {
    case LayerKind::Raster:
        return "Raster";
    case LayerKind::Media:
        return "Media";
    case LayerKind::Text:
        return "Text";
    case LayerKind::Shape:
        return "Shape";
    case LayerKind::Adjustment:
        return "Adjustment";
    case LayerKind::Audio:
        return "Audio";
    case LayerKind::Composition:
        return "Composition";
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

std::string debug_dump_render_steps(
    std::uint32_t composition_id,
    FrameTime frame,
    const Framebuffer& output_target,
    const Framebuffer* composite_target,
    std::size_t layer_index,
    std::uint32_t layer_id,
    LayerKind layer_kind,
    const std::vector<LayerStepResult>& steps,
    const std::vector<LayerRenderOutput>& outputs) {
    char header[256];
    std::snprintf(
        header,
        sizeof(header),
        "comp=%u frame=%lld output=%ux%u layer_index=%zu layer=%u layer_kind=%s steps=%zu outputs=%zu",
        composition_id,
        static_cast<long long>(frame.frame_index),
        static_cast<unsigned>(output_target.getWidth()),
        static_cast<unsigned>(output_target.getHeight()),
        layer_index,
        layer_id,
        layer_kind_name(layer_kind),
        steps.size(),
        outputs.size());
    std::string dump(header);
    std::size_t output_cursor = 0u;
    for (std::size_t i = 0u; i < steps.size(); ++i) {
        const LayerStepResult& step = steps[i];
        FramebufferMetadata fb_metadata;
        writeSourceMetadata(step.input_framebuffer, &fb_metadata);
        if (step.kind != LayerStepKind::CompositeItem) {
            writeTargetMetadata(step.output_framebuffer, &fb_metadata);
        } else {
            const LayerRenderOutput* output = nullptr;
            for (std::size_t j = output_cursor; j < outputs.size(); ++j) {
                if (outputs[j].placement == step.output_placement) {
                    output = &outputs[j];
                    output_cursor = j + 1u;
                    break;
                }
            }
            if (output && output->source_framebuffer && output->source_framebuffer->isValid()) {
                writeSourceMetadata(output->source_framebuffer, &fb_metadata);
            }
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
    EffectPass* effect_pass)
    : m_layer_composite_pass(layer_composite_pass),
      m_raster_source_resolver(layer_composite_pass),
      m_media_source_resolver(),
      m_compositor(layer_composite_pass),
      m_layer_post_processor(effect_pass, &m_evaluated_effects_cache),
      m_raster_layer_renderer(
          &m_raster_source_resolver,
          &m_layer_post_processor,
          &m_overlay_planner),
      m_composition_layer_renderer(
          &m_composition_source_resolver,
          &m_layer_post_processor),
      m_media_layer_renderer(
          &m_media_source_resolver,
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
    m_media_source_resolver.shutdown();
    m_rolling_preview_slot.destroy();
}

bool CompositionRenderer::ensureOutputSize(int width, int height) {
    return m_compositor.ensureOutputSize(width, height);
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
        glm::mat3(1.0f),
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

    // Output target and target_to_composition. The preview-pump bypass
    // reuses a private rolling FBO; the cache path goes through
    // acquireWriteTarget. A cache hit short-circuits before any GL work.
    Framebuffer* target = nullptr;
    bool include_onion_skin = request.include_onion_skin;
    bool preserve_output_target = true;
    glm::mat3 target_to_composition(1.0f);
    FrameCacheKey key{};
    bool is_bypass = false;
    FrameCache* layer_cache = cache;
    std::uint32_t layer_cache_quality_tier = request.quality_tier;

    if (request.preview_pump_bypass) {
        int slot_w = static_cast<int>(composition->width);
        int slot_h = static_cast<int>(composition->height);
        if (request.responsive_preview &&
            request.preview_target_width > 0u &&
            request.preview_target_height > 0u &&
            request.preview_target_width <= composition->width &&
            request.preview_target_height <= composition->height) {
            slot_w = static_cast<int>(request.preview_target_width);
            slot_h = static_cast<int>(request.preview_target_height);
            target_to_composition[0][0] =
                static_cast<float>(composition->width) /
                static_cast<float>(slot_w);
            target_to_composition[1][1] =
                static_cast<float>(composition->height) /
                static_cast<float>(slot_h);
            if (playback_trace_enabled()) {
                ENGINE_LOG(
                    "[playback.trace] responsive_preview comp=%u frame=%lld target=%dx%d full=%ux%u scale=%.4f",
                    composition->id,
                    static_cast<long long>(request.frame.frame_index),
                    slot_w,
                    slot_h,
                    composition->width,
                    composition->height,
                    static_cast<double>(slot_w) /
                        static_cast<double>(composition->width));
            }
        } else if (request.responsive_preview && playback_trace_enabled()) {
            ENGINE_LOG(
                "[playback.trace] responsive_preview fallback=full_res reason=invalid_request comp=%u frame=%lld requested=%ux%u full=%ux%u",
                composition->id,
                static_cast<long long>(request.frame.frame_index),
                request.preview_target_width,
                request.preview_target_height,
                composition->width,
                composition->height);
        }
        if (!m_rolling_preview_slot.isValid() ||
            m_rolling_preview_slot.getWidth() != slot_w ||
            m_rolling_preview_slot.getHeight() != slot_h) {
            if (!ensure_framebuffer_target(
                    m_rolling_preview_slot,
                    "RollingPreviewSlot",
                    make_composition_output_desc(slot_w, slot_h))) {
                ENGINE_LOG_ERROR(
                    "CompositionRenderer::renderWithCache - failed to allocate rolling preview slot");
                return false;
            }
        }
        target = &m_rolling_preview_slot;
        include_onion_skin = true;
        preserve_output_target = true;
        is_bypass = true;
        layer_cache = nullptr;
        layer_cache_quality_tier = 0u;
    } else {
        key.tier = request.cache_tier;
        key.composition_id = composition->id;
        key.frame_index = request.frame.to_frame_units();
        key.output_width = composition->width;
        key.output_height = composition->height;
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

        m_media_source_resolver.beginFrameResolve();
        if (Framebuffer* cached = cache->find(key)) {
            m_compositor.setCurrentOutput(cached);
            return true;
        }
        target = cache->acquireWriteTarget(
            key,
            static_cast<int>(composition->width),
            static_cast<int>(composition->height));
        if (!target) {
            return renderDirect(request);
        }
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

    if (is_bypass) {
        m_compositor.setCurrentOutput(&m_rolling_preview_slot);
    } else {
        cache->markFilled(key);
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
    const CompositionChildRenderRequest& request,
    Framebuffer& output_target,
    const Framebuffer** out_final_output) {
    if (!request.document ||
        !request.composition ||
        !request.runtime_lookup ||
        !request.recursion_stack) {
        return false;
    }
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
        glm::mat3(1.0f),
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

        std::vector<LayerRenderOutput> outputs;
        std::vector<LayerStepResult> steps;

        if (layer.kind == LayerKind::Composition) {
            LayerRenderOutput composition_output;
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
                    &composition_output,
                    &steps)) {
                return false;
            }
            if (composition_output.source_framebuffer) {
                outputs.push_back(composition_output);
            }
        } else if (layer.kind == LayerKind::Media) {
            LayerRenderOutput media_output;
            if (!m_media_layer_renderer.renderLayer(
                    MediaLayerRenderer::Request{
                        &composition,
                        &layer,
                        frame,
                        layer_cache,
                        layer_cache_quality_tier,
                    },
                    &media_output,
                    &steps)) {
                return false;
            }
            if (media_output.source_framebuffer) {
                outputs.push_back(media_output);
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
                    &outputs,
                    &steps)) {
                return false;
            }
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
                steps,
                outputs);
            ENGINE_LOG("[render.debug] layer %s", step_dump.c_str());
        }

        std::size_t output_cursor = 0u;
        for (const LayerStepResult& step : steps) {
            if (step.kind != LayerStepKind::CompositeItem) {
                continue;
            }

            const LayerRenderOutput* output = nullptr;
            for (std::size_t i = output_cursor; i < outputs.size(); ++i) {
                if (outputs[i].placement == step.output_placement) {
                    output = &outputs[i];
                    output_cursor = i + 1u;
                    break;
                }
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

            if (!m_compositor.compositeTexture(
                    output->render_transform,
                    layer_texture,
                    output->tint_mode,
                    output->tint,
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

bool CompositionRenderer::hasPendingMediaDecodeWork() const {
    return m_media_source_resolver.hasPendingDecodeWork();
}

} // namespace AnimationAPP
