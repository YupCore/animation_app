#include "rendering/composition_renderer.h"

#include "platform/log.h"
#include "rendering/canvas.h"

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
    m_layer_composite_pass->beginCompositionTarget(
        m_output,
        glm::vec4(bg[0], bg[1], bg[2], bg[3]));

    for (const Layer& layer : composition->layers) {
        if (!layer.visible || layer.opacity <= 0.0f || layer.kind != LayerKind::Raster) {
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
        if (!m_layer_composite_pass->compositeRasterLayer(
                state,
                layer_texture,
                m_output)) {
            ENGINE_LOG_ERROR(
                "CompositionRenderer::renderComposition - composite failed for layer %u",
                layer.id);
            return false;
        }
    }

    return true;
}

const Framebuffer* CompositionRenderer::currentOutput() const {
    if (!m_output.isValid()) {
        return nullptr;
    }
    return &m_output;
}

} // namespace AnimationAPP
