#include "rendering/composition_renderer.h"

#include "platform/log.h"
#include "rendering/canvas.h"
#include "rendering/render_debug.h"

#include <cstdio>

namespace AnimationAPP {

namespace {

const Composition* find_composition_by_id(
    const ProjectDocument& document,
    std::uint32_t id) {
    for (const Composition& composition : document.compositions) {
        if (composition.id == id) {
            return &composition;
        }
    }
    return nullptr;
}

} // namespace

CompositionRenderer::CompositionRenderer(LayerCompositePass* layer_composite_pass)
    : m_layer_composite_pass(layer_composite_pass) {}

bool CompositionRenderer::initialize() {
    if (!m_layer_composite_pass) {
        ENGINE_LOG_ERROR("CompositionRenderer::initialize - layer composite pass missing");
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
    return m_output.create(
        "CompositionOutput",
        width,
        height,
        false,
        GL_RGBA8,
        GL_RGBA,
        GL_UNSIGNED_BYTE,
        GL_LINEAR,
        GL_CLAMP_TO_EDGE);
}

bool CompositionRenderer::renderComposition(
    const ProjectDocument& document,
    std::uint32_t composition_id,
    const RasterLayerRuntimeLookup& runtime_lookup) {
    if (!m_layer_composite_pass) {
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

        LayerCompositeState state;
        if (!buildLayerCompositeState(layer, *composition, &state)) {
            ENGINE_LOG_ERROR(
                "CompositionRenderer::renderComposition - failed to build composite state for layer %u",
                layer.id);
            return false;
        }

        const RasterLayerRuntimeState* runtime =
            runtime_lookup.find(composition->id, layer.id);
        if (render_debug_enabled()) {
            ENGINE_LOG(
                "[render.debug] CompositionRenderer::render layer=%u payload=%u opacity=%.3f "
                "runtime=%p runtime_canvas=%p runtime_size=%ux%u state_source=%ux%u",
                layer.id,
                layer.payload_index,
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
