#include "rendering/composition_renderer.h"

#include "platform/log.h"
#include "rendering/canvas.h"
#include "rendering/render_debug.h"
#include "rendering/render_target_desc.h"

#include <cstdio>
#include <vector>

namespace AnimationAPP {

namespace {

bool resolve_payload_index_for_frame(
    const Composition& composition,
    const Layer& layer,
    FrameTime frame,
    std::uint32_t* out_payload_index) {
    if (!out_payload_index) {
        return false;
    }
    if (layer.kind != LayerKind::Raster) {
        return false;
    }
    if (!layer.frame_range.contains(frame)) {
        return false;
    }
    if (layer.payload_index >= composition.raster_layers.size()) {
        return false;
    }

    const RasterLayer& canonical = composition.raster_layers[layer.payload_index];
    if (canonical.layer_id != layer.id || canonical.width == 0u || canonical.height == 0u) {
        return false;
    }

    const RasterLayer::RasterFrameExposure* exposure =
        find_raster_exposure(canonical, frame);
    if (!exposure) {
        return false;
    }
    if (exposure->raster_payload_index >= composition.raster_layers.size()) {
        return false;
    }

    const RasterLayer& exposed =
        composition.raster_layers[exposure->raster_payload_index];
    if (exposed.layer_id != layer.id || exposed.width == 0u || exposed.height == 0u) {
        return false;
    }

    *out_payload_index = exposure->raster_payload_index;
    return true;
}

void collect_onion_payloads(
    const Composition& composition,
    const Layer& layer,
    const OnionSkinSettings& settings,
    std::vector<std::uint32_t>* out_previous_payloads,
    std::vector<std::uint32_t>* out_next_payloads) {
    if (!out_previous_payloads || !out_next_payloads) {
        return;
    }
    out_previous_payloads->clear();
    out_next_payloads->clear();

    if (!settings.enabled) {
        return;
    }

    for (std::uint32_t offset = settings.previous_count; offset > 0u; --offset) {
        const std::int64_t frame_index =
            composition.active_frame.frame_index - static_cast<std::int64_t>(offset);
        if (frame_index < 0) {
            continue;
        }
        std::uint32_t payload_index = 0u;
        if (resolve_payload_index_for_frame(
                composition,
                layer,
                FrameTime{frame_index},
                &payload_index)) {
            out_previous_payloads->push_back(payload_index);
        }
    }

    for (std::uint32_t offset = 1u; offset <= settings.next_count; ++offset) {
        const std::int64_t frame_index =
            composition.active_frame.frame_index + static_cast<std::int64_t>(offset);
        if (frame_index >= static_cast<std::int64_t>(composition.duration_frames)) {
            continue;
        }
        std::uint32_t payload_index = 0u;
        if (resolve_payload_index_for_frame(
                composition,
                layer,
                FrameTime{frame_index},
                &payload_index)) {
            out_next_payloads->push_back(payload_index);
        }
    }
}

} // namespace

CompositionRenderer::CompositionRenderer(
    LayerCompositePass* layer_composite_pass,
    OnionSkinPass* onion_skin_pass)
    : m_layer_composite_pass(layer_composite_pass),
      m_onion_skin_pass(onion_skin_pass) {}

bool CompositionRenderer::initialize() {
    if (!m_layer_composite_pass) {
        ENGINE_LOG_ERROR("CompositionRenderer::initialize - layer composite pass missing");
        return false;
    }
    if (!m_onion_skin_pass) {
        ENGINE_LOG_ERROR("CompositionRenderer::initialize - onion skin pass missing");
        return false;
    }
    return true;
}

void CompositionRenderer::shutdown() {
    m_output.destroy();
}

bool CompositionRenderer::ensureOutputSize(int width, int height) {
    if (width <= 0 || height <= 0) {
        return false;
    }

    if (m_output.isValid() &&
        m_output.getWidth() == width &&
        m_output.getHeight() == height) {
        return true;
    }

    m_output.destroy();
    return m_output.create("CompositionOutput", make_composition_output_desc(width, height));
}

bool CompositionRenderer::renderComposition(
    const ProjectDocument& document,
    std::uint32_t composition_id,
    const RasterLayerRuntimeLookup& runtime_lookup) {
    if (!m_layer_composite_pass || !m_onion_skin_pass) {
        return false;
    }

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

    const auto& bg = document.settings.bg_rgba;
    if (render_debug_enabled()) {
        ENGINE_LOG(
            "[render.debug] CompositionRenderer::render composition=%u size=%ux%u layers=%zu raster_payloads=%zu output_fbo=%u output_size=%dx%d bg=(%.3f,%.3f,%.3f,%.3f)",
            composition->id,
            composition->width,
            composition->height,
            composition->layers.size(),
            composition->raster_layers.size(),
            m_output.getID(),
            m_output.getWidth(),
            m_output.getHeight(),
            bg[0],
            bg[1],
            bg[2],
            bg[3]);
    }
    m_layer_composite_pass->beginCompositionTarget(
        m_output,
        glm::vec4(bg[0], bg[1], bg[2], bg[3]));

    std::vector<std::uint32_t> previous_payloads;
    std::vector<std::uint32_t> next_payloads;

    for (const Layer& layer : composition->layers) {
        if (!layer.visible || layer.opacity <= 0.0f || layer.kind != LayerKind::Raster) {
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

        std::uint32_t current_payload_index = 0u;
        if (!resolve_payload_index_for_frame(
                *composition,
                layer,
                composition->active_frame,
                &current_payload_index)) {
            ENGINE_LOG_ERROR(
                "CompositionRenderer::renderComposition - missing active frame payload for layer %u frame=%lld",
                layer.id,
                static_cast<long long>(composition->active_frame.frame_index));
            return false;
        }

        LayerCompositeState state;
        if (!buildLayerCompositeStateForPayload(
                layer,
                *composition,
                current_payload_index,
                &state)) {
            ENGINE_LOG_ERROR(
                "CompositionRenderer::renderComposition - failed to build composite state for layer %u",
                layer.id);
            return false;
        }

        const RasterLayerRuntimeState* runtime =
            runtime_lookup.find(composition->id, layer.id, current_payload_index);
        if (render_debug_enabled()) {
            ENGINE_LOG(
                "[render.debug] CompositionRenderer::render layer=%u payload=%u opacity=%.3f "
                "runtime=%p runtime_canvas=%p runtime_size=%ux%u state_source=%ux%u",
                layer.id,
                current_payload_index,
                state.opacity,
                static_cast<const void*>(runtime),
                runtime && runtime->canvas ? static_cast<const void*>(runtime->canvas.get()) : nullptr,
                runtime ? runtime->width : 0u,
                runtime ? runtime->height : 0u,
                state.source_width,
                state.source_height);
        }
        if (!runtime || !runtime->canvas || !runtime->canvas->isValid()) {
            ENGINE_LOG_ERROR(
                "CompositionRenderer::renderComposition - missing raster runtime for composition=%u layer=%u",
                composition->id,
                layer.id);
            return false;
        }

        if (runtime->width != state.source_width ||
            runtime->height != state.source_height) {
            ENGINE_LOG_ERROR(
                "CompositionRenderer::renderComposition - runtime size mismatch for composition=%u layer=%u",
                composition->id,
                layer.id);
            return false;
        }

        const GLuint layer_texture = runtime->canvas->getDisplayTextureID();
        if (render_debug_enabled()) {
            char label[128];
            std::snprintf(
                label,
                sizeof(label),
                "composition=%u layer=%u source",
                composition->id,
                layer.id);
            render_debug_log_texture_summary(
                label,
                layer_texture,
                static_cast<int>(state.source_width),
                static_cast<int>(state.source_height));
        }
        if (!m_layer_composite_pass->compositeRasterLayer(
                state,
                layer_texture,
                m_output)) {
            ENGINE_LOG_ERROR(
                "CompositionRenderer::renderComposition - composite failed for layer %u",
                layer.id);
            return false;
        }

        collect_onion_payloads(
            *composition,
            layer,
            composition->onion_skin,
            &previous_payloads,
            &next_payloads);

        const glm::vec4 previous_tint(
            composition->onion_skin.previous_tint_rgba[0],
            composition->onion_skin.previous_tint_rgba[1],
            composition->onion_skin.previous_tint_rgba[2],
            composition->onion_skin.previous_tint_rgba[3]);
        for (const std::uint32_t payload_index : previous_payloads) {
            const RasterLayerRuntimeState* overlay_runtime =
                runtime_lookup.find(composition->id, layer.id, payload_index);
            if (!overlay_runtime || !overlay_runtime->canvas || !overlay_runtime->canvas->isValid()) {
                continue;
            }
            const Framebuffer* overlay_source =
                overlay_runtime->canvas->getDisplayFramebuffer();
            if (!overlay_source || !overlay_source->isValid()) {
                continue;
            }
            if (!m_onion_skin_pass->compositeTinted(
                    *overlay_source,
                    m_output,
                    previous_tint,
                    composition->onion_skin.previous_opacity)) {
                ENGINE_LOG_ERROR(
                    "CompositionRenderer::renderComposition - previous onion composite failed for layer %u payload=%u",
                    layer.id,
                    payload_index);
                return false;
            }
        }

        const glm::vec4 next_tint(
            composition->onion_skin.next_tint_rgba[0],
            composition->onion_skin.next_tint_rgba[1],
            composition->onion_skin.next_tint_rgba[2],
            composition->onion_skin.next_tint_rgba[3]);
        for (const std::uint32_t payload_index : next_payloads) {
            const RasterLayerRuntimeState* overlay_runtime =
                runtime_lookup.find(composition->id, layer.id, payload_index);
            if (!overlay_runtime || !overlay_runtime->canvas || !overlay_runtime->canvas->isValid()) {
                continue;
            }
            const Framebuffer* overlay_source =
                overlay_runtime->canvas->getDisplayFramebuffer();
            if (!overlay_source || !overlay_source->isValid()) {
                continue;
            }
            if (!m_onion_skin_pass->compositeTinted(
                    *overlay_source,
                    m_output,
                    next_tint,
                    composition->onion_skin.next_opacity)) {
                ENGINE_LOG_ERROR(
                    "CompositionRenderer::renderComposition - next onion composite failed for layer %u payload=%u",
                    layer.id,
                    payload_index);
                return false;
            }
        }

        if (render_debug_enabled()) {
            char label[128];
            std::snprintf(
                label,
                sizeof(label),
                "composition=%u after-layer=%u output",
                composition->id,
                layer.id);
            const Texture2D* output_texture = m_output.getColorTexture();
            render_debug_log_texture_summary(
                label,
                output_texture ? output_texture->getID() : 0u,
                m_output.getWidth(),
                m_output.getHeight());
        }
    }

    render_debug_log_gl_errors("CompositionRenderer::renderComposition");
    return true;
}

const Framebuffer* CompositionRenderer::currentOutput() const {
    if (!m_output.isValid()) {
        return nullptr;
    }
    return &m_output;
}

} // namespace AnimationAPP
