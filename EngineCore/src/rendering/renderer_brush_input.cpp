#include "rendering/renderer_brush_input.h"

#include "brush_engine/brush_preset_store.h"
#include "rendering/renderer.h"
#include "platform/log.h"
#include "platform/time.h"
#include "rendering/composition_renderer.h"
#include "rendering/layer_transform_math.h"
#include "rendering/paint_layer_runtime.h"
#include "rendering/raster_layer_runtime.h"
#include "rendering/render_debug.h"
#include "rendering/render_target_desc.h"
#include "rendering/render_target_utils.h"
#include "rendering/viewport_overlay.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace AnimationAPP
{

void RendererBrushInput::shutdown()
{
    m_paintEditSession.reset();
    m_hasBrushPreviewEvent = false;
    m_inputStrokeDirty = false;
    m_overlayDirty = false;
    m_activeLayerUnderlayFBO.destroy();
}

void RendererBrushInput::releaseContextResources()
{
    m_activeLayerUnderlayFBO.destroy();
}

void RendererBrushInput::reset(ViewportOverlay& overlay)
{
    m_paintEditSession.reset();
    m_hasBrushPreviewEvent = false;
    m_overlayDirty = false;
    overlay.clearBrushTipPreview();
}

void RendererBrushInput::clearDirtyState()
{
    m_inputStrokeDirty = false;
    m_overlayDirty = false;
}

bool RendererBrushInput::buildActiveBrushTipPreview(
    Renderer& renderer,
    BrushTipPreview* out_preview)
{
    if (!out_preview || !m_hasBrushPreviewEvent) {
        return false;
    }

    PaintLayerRuntime* active_runtime =
        renderer.m_projectSession.m_rasterLayerRuntimes.active(
            renderer.m_projectSession.m_projectDocument);
    if (!active_runtime || !active_runtime->isValid()) {
        return false;
    }

    Composition* composition = find_composition_by_id(
        renderer.m_projectSession.m_projectDocument,
        renderer.m_projectSession.m_projectDocument.active_composition_id);
    if (!composition || composition->width == 0u || composition->height == 0u) {
        return false;
    }

    Layer* layer = find_layer_by_id(*composition, composition->active_layer_id);
    if (!layer || layer->kind != LayerKind::Raster) {
        return false;
    }

    DrawingId active_drawing_id = kInvalidDrawingId;
    if (!resolve_active_raster_drawing_id(
            renderer.m_projectSession.m_projectDocument,
            &active_drawing_id)) {
        return false;
    }

    glm::mat3 layer_to_composition(1.0f);
    if (!build_layer_to_composition_matrix(
            *layer,
            *composition,
            &layer_to_composition)) {
        return false;
    }

    PaintEditSessionContext context;
    context.viewport_width = renderer.m_viewportWidth;
    context.viewport_height = renderer.m_viewportHeight;
    context.composition_id =
        renderer.m_projectSession.m_projectDocument.active_composition_id;
    context.layer_id = composition->active_layer_id;
    context.now_seconds = Time::getTicksSec();

    BrushTipPreview preview;
    if (!active_runtime->buildBrushTipPreview(
            m_lastBrushPreviewEvent,
            context,
            &preview)) {
        return false;
    }

    const glm::vec3 composition_position =
        layer_to_composition * glm::vec3(preview.layer_position, 1.0f);
    if (!std::isfinite(composition_position.x) ||
        !std::isfinite(composition_position.y)) {
        return false;
    }

    const int output_width = renderer.presentationOutputWidth();
    const int output_height = renderer.presentationOutputHeight();
    if (output_width <= 0 || output_height <= 0) {
        return false;
    }

    ViewportDisplayMetrics metrics;
    double output_px_per_composition_x = 0.0;
    double output_px_per_composition_y = 0.0;
    if (!renderer.m_cameraController.computeCompositionOutputMetrics(
            composition->width,
            composition->height,
            output_width,
            output_height,
            &metrics,
            &output_px_per_composition_x,
            &output_px_per_composition_y)) {
        return false;
    }

    const glm::vec2 layer_x_axis =
        glm::vec2(layer_to_composition * glm::vec3(1.0f, 0.0f, 0.0f));
    const glm::vec2 layer_y_axis =
        glm::vec2(layer_to_composition * glm::vec3(0.0f, 1.0f, 0.0f));
    const float transformed_x_scale =
        glm::length(glm::vec2(
            static_cast<float>(layer_x_axis.x * output_px_per_composition_x),
            static_cast<float>(layer_x_axis.y * output_px_per_composition_y)));
    const float transformed_y_scale =
        glm::length(glm::vec2(
            static_cast<float>(layer_y_axis.x * output_px_per_composition_x),
            static_cast<float>(layer_y_axis.y * output_px_per_composition_y)));
    if (transformed_x_scale <= 0.0f || transformed_y_scale <= 0.0f) {
        return false;
    }

    if (!renderer.m_cameraController.mapCompositionToOutput(
            composition_position.x,
            composition_position.y,
            composition->width,
            composition->height,
            output_width,
            output_height,
            &preview.output_position.x,
            &preview.output_position.y)) {
        return false;
    }
    preview.output_size *= transformed_x_scale;
    preview.aspect *= transformed_y_scale / transformed_x_scale;
    preview.rotation += std::atan2(layer_x_axis.y, layer_x_axis.x);
    preview.underlay_scale = glm::vec2(1.0f);
    preview.underlay_offset = glm::vec2(0.0f);
    preview.visible =
        preview.output_size > 0.0f &&
        std::isfinite(preview.output_position.x) &&
        std::isfinite(preview.output_position.y);

    *out_preview = preview;
    return preview.visible;
}

bool RendererBrushInput::routePointerToActiveRasterLayer(
    Renderer& renderer,
    const EnginePointerEvent& event)
{
    const auto event_phase = static_cast<EnginePointerEventType>(event.phase);
    if (event_phase == ENGINE_POINTER_CANCEL) {
        m_hasBrushPreviewEvent = false;
        m_overlayDirty = true;
        renderer.m_viewportOverlay.clearBrushTipPreview();
    }

    if (event_phase == ENGINE_POINTER_DOWN &&
        !renderer.ensureActivePaintLayerRuntimeForEdit()) {
        ENGINE_LOG_ERROR(
            "RendererBrushInput::routePointerToActiveRasterLayer - failed to prepare active edit runtime");
        return false;
    }

    PaintLayerRuntime* active_runtime =
        renderer.m_projectSession.m_rasterLayerRuntimes.active(
            renderer.m_projectSession.m_projectDocument);
    if (!active_runtime) {
        renderer.resetEditPreviewState();
        return true;
    }
    if (!active_runtime->isValid()) {
        return false;
    }

    EnginePointerEvent mapped_event = event;
    if (event.coordinate_space == ENGINE_POINTER_SPACE_ENGINE_OUTPUT_PIXELS) {
        const bool require_inside =
            event_phase == ENGINE_POINTER_DOWN ||
            ((event_phase == ENGINE_POINTER_MOVE ||
              event_phase == ENGINE_POINTER_HOVER) &&
             !m_paintEditSession.isDrawing());
        const bool clamp_to_bounds = event_phase != ENGINE_POINTER_DOWN;
        if (!renderer.mapOutputPointerToComposition(
                event,
                require_inside,
                clamp_to_bounds,
                &mapped_event)) {
            if (event_phase == ENGINE_POINTER_UP ||
                event_phase == ENGINE_POINTER_CANCEL) {
                mapped_event.coordinate_space = static_cast<std::uint16_t>(
                    ENGINE_POINTER_SPACE_CANVAS_DOCUMENT_PIXELS);
                mapped_event.x = 0.0f;
                mapped_event.y = 0.0f;
            } else {
                return true;
            }
        }
    }
    if (mapped_event.coordinate_space ==
        ENGINE_POINTER_SPACE_CANVAS_DOCUMENT_PIXELS) {
        const Composition* composition = find_composition_by_id(
            renderer.m_projectSession.m_projectDocument,
            renderer.m_projectSession.m_projectDocument.active_composition_id);
        if (!composition) {
            return false;
        }

        const Layer* layer = find_layer_by_id(
            *composition,
            composition->active_layer_id);
        if (!layer || layer->kind != LayerKind::Raster) {
            return false;
        }

        DrawingId active_drawing_id = kInvalidDrawingId;
        if (!resolve_active_raster_drawing_id(
                renderer.m_projectSession.m_projectDocument,
                &active_drawing_id)) {
            return false;
        }

        LayerCompositeState composite_state;
        if (!buildLayerCompositeStateForPayload(
                *layer,
                *composition,
                &composite_state)) {
            return false;
        }

        const glm::vec3 layer_point =
            composite_state.composition_to_layer *
            glm::vec3(mapped_event.x, mapped_event.y, 1.0f);
        if (!std::isfinite(layer_point.x) || !std::isfinite(layer_point.y)) {
            return false;
        }

        const float max_x =
            static_cast<float>(active_runtime->getLayerWidth() - 1);
        const float max_y =
            static_cast<float>(active_runtime->getLayerHeight() - 1);
        const bool inside_active_layer =
            layer_point.x >= 0.0f &&
            layer_point.y >= 0.0f &&
            layer_point.x <= max_x &&
            layer_point.y <= max_y;
        if (render_debug_enabled()) {
            ENGINE_LOG(
                "[render.debug] RendererBrushInput::routePointerToActiveRasterLayer phase=%u coord_space=%u "
                "project=(%.2f,%.2f) comp_size=%ux%u active_layer=%u runtime_size=%dx%d "
                "mapped_layer=(%.2f,%.2f) inside=%d comp_to_layer=[%.5f %.5f %.5f | %.5f %.5f %.5f | %.5f %.5f %.5f]",
                static_cast<unsigned>(event.phase),
                static_cast<unsigned>(mapped_event.coordinate_space),
                mapped_event.x,
                mapped_event.y,
                composition->width,
                composition->height,
                composition->active_layer_id,
                active_runtime->getLayerWidth(),
                active_runtime->getLayerHeight(),
                layer_point.x,
                layer_point.y,
                inside_active_layer ? 1 : 0,
                composite_state.composition_to_layer[0][0],
                composite_state.composition_to_layer[1][0],
                composite_state.composition_to_layer[2][0],
                composite_state.composition_to_layer[0][1],
                composite_state.composition_to_layer[1][1],
                composite_state.composition_to_layer[2][1],
                composite_state.composition_to_layer[0][2],
                composite_state.composition_to_layer[1][2],
                composite_state.composition_to_layer[2][2]);
        }
        if (!inside_active_layer) {
            if (event_phase == ENGINE_POINTER_DOWN ||
                !m_paintEditSession.isDrawing()) {
                return true;
            }
            mapped_event.x = std::clamp(layer_point.x, 0.0f, max_x);
            mapped_event.y = std::clamp(layer_point.y, 0.0f, max_y);
        } else {
            mapped_event.x = layer_point.x;
            mapped_event.y = layer_point.y;
        }
    }

    if (event_phase == ENGINE_POINTER_DOWN ||
        event_phase == ENGINE_POINTER_MOVE ||
        event_phase == ENGINE_POINTER_UP ||
        event_phase == ENGINE_POINTER_HOVER) {
        m_lastBrushPreviewEvent = mapped_event;
        m_hasBrushPreviewEvent = true;
    }

    if (event_phase == ENGINE_POINTER_DOWN &&
        !prepareActiveLayerBrushUnderlay(renderer, *active_runtime)) {
        ENGINE_LOG_ERROR(
            "RendererBrushInput::routePointerToActiveRasterLayer - failed to prepare brush underlay");
        return false;
    }

    const float dt = renderer.m_frameTimerStarted
        ? static_cast<float>(Time::elapsedSeconds(renderer.m_lastFrameTime, Time::now()))
        : 1.0f / 60.0f;
    const Composition* active_composition = find_composition_by_id(
        renderer.m_projectSession.m_projectDocument,
        renderer.m_projectSession.m_projectDocument.active_composition_id);
    if (!active_composition) {
        return false;
    }
    PaintEditSessionContext context;
    context.viewport_width = renderer.m_viewportWidth;
    context.viewport_height = renderer.m_viewportHeight;
    context.composition_id =
        renderer.m_projectSession.m_projectDocument.active_composition_id;
    context.layer_id = active_composition->active_layer_id;
    context.dt = dt;
    context.now_seconds = Time::getTicksSec();

    if (event_phase == ENGINE_POINTER_HOVER) {
        if (!m_paintEditSession.isDrawing() &&
            active_runtime->updateHoverPosition(
                glm::vec2(mapped_event.x, mapped_event.y),
                context.now_seconds)) {
            m_overlayDirty = true;
        }
        return true;
    }

    if (event_phase == ENGINE_POINTER_MOVE && !m_paintEditSession.isDrawing()) {
        if (active_runtime->updateHoverPosition(
                glm::vec2(mapped_event.x, mapped_event.y),
                context.now_seconds)) {
            m_overlayDirty = true;
        }
        return true;
    }

    const PaintEditSessionResult result =
        m_paintEditSession.handlePointer(mapped_event, *active_runtime, context);
    if (event_phase == ENGINE_POINTER_UP ||
        event_phase == ENGINE_POINTER_CANCEL ||
        result.stroke_committed) {
        active_runtime->clearCanvasSampleUnderlay();
    }
    if (result.stroke_committed) {
        DrawingId committed_drawing_id = kInvalidDrawingId;
        if (!resolve_active_raster_drawing_id(
                renderer.m_projectSession.m_projectDocument,
                &committed_drawing_id)) {
            ENGINE_LOG_ERROR(
                "RendererBrushInput::routePointerToActiveRasterLayer - failed to resolve committed drawing id");
            return false;
        }
        std::vector<PaintStrokeTileChange> stroke_changes =
            active_runtime->consumeCommittedStrokeTileChanges();
        if (!renderer.m_projectSession.captureCommittedBrushStrokeUndo(
                renderer,
                renderer.m_projectSession.m_projectDocument.active_composition_id,
                active_composition->active_layer_id,
                committed_drawing_id,
                std::move(stroke_changes))) {
            ENGINE_LOG_ERROR(
                "RendererBrushInput::routePointerToActiveRasterLayer - failed to capture brush stroke undo");
            return false;
        }
        if (!active_runtime->usesBoundedWorkspace()) {
            if (RasterLayerRuntimeState* active_state =
                    renderer.m_projectSession.m_rasterLayerRuntimes.activeState(
                        renderer.m_projectSession.m_projectDocument)) {
                if (!flush_paint_workspace_to_tiled_runtime(*active_state)) {
                    ENGINE_LOG_ERROR(
                        "RendererBrushInput::routePointerToActiveRasterLayer - failed to flush committed stroke tiles");
                    return false;
                }
            }
        }
        Composition* composition = find_composition_by_id(
            renderer.m_projectSession.m_projectDocument,
            renderer.m_projectSession.m_projectDocument.active_composition_id);
        if (composition) {
            Layer* layer = find_layer_by_id(
                *composition,
                composition->active_layer_id);
            if (layer) {
                ++layer->render_revision;
                ++layer->content_revision;
            }
            ++composition->render_revision;
        }
        renderer.invalidateActiveCompositionFrameCache();
    }
    if (result.frame_dirty && !result.stroke_committed) {
        m_inputStrokeDirty = true;
    }
    if (result.stroke_committed) {
        renderer.requestFrame();
    }
    return true;
}

bool RendererBrushInput::prepareActiveLayerBrushUnderlay(
    Renderer& renderer,
    PaintLayerRuntime& active_runtime)
{
    const BrushSettings& brush = active_runtime.getBrushSettings();
    if (brush.type != BrushType::Smudge && brush.type != BrushType::Blur) {
        active_runtime.clearCanvasSampleUnderlay();
        return true;
    }

    Composition* composition = find_composition_by_id(
        renderer.m_projectSession.m_projectDocument,
        renderer.m_projectSession.m_projectDocument.active_composition_id);
    if (!composition || composition->width == 0u || composition->height == 0u) {
        return false;
    }

    std::size_t active_layer_index = composition->layers.size();
    for (std::size_t i = 0; i < composition->layers.size(); ++i) {
        if (composition->layers[i].id == composition->active_layer_id) {
            active_layer_index = i;
            break;
        }
    }
    if (active_layer_index == composition->layers.size()) {
        return false;
    }

    if (!ensure_framebuffer_target(
            m_activeLayerUnderlayFBO,
            "ActiveLayerUnderlay",
            make_linear_canvas_desc(
                static_cast<int>(composition->width),
                static_cast<int>(composition->height)))) {
        return false;
    }

    const RasterLayerRuntimeLookup lookup =
        renderer.m_projectSession.m_rasterLayerRuntimes.lookup();
    if (!renderer.m_compositionRenderer.renderCompositionPrefixToTarget(
            renderer.m_projectSession.m_projectDocument,
            composition->id,
            lookup,
            composition->active_frame,
            active_layer_index,
            m_activeLayerUnderlayFBO)) {
        return false;
    }

    if (render_debug_enabled()) {
        ENGINE_LOG(
            "[render.debug] RendererBrushInput::prepareActiveLayerBrushUnderlay brush='%s' comp=%u active_layer=%u active_index=%zu below_layers=%zu composition_size=%ux%u underlay_fbo=%u underlay_size=%dx%d",
            brush.name.c_str(),
            composition->id,
            composition->active_layer_id,
            active_layer_index,
            active_layer_index,
            composition->width,
            composition->height,
            m_activeLayerUnderlayFBO.getID(),
            m_activeLayerUnderlayFBO.getWidth(),
            m_activeLayerUnderlayFBO.getHeight());
        render_debug_log_texture_summary(
            "active layer brush underlay",
            m_activeLayerUnderlayFBO.getColorTexture()
                ? m_activeLayerUnderlayFBO.getColorTexture()->getID()
                : 0u,
            m_activeLayerUnderlayFBO.getWidth(),
            m_activeLayerUnderlayFBO.getHeight());
    }

    active_runtime.setCanvasSampleUnderlay(&m_activeLayerUnderlayFBO);
    return true;
}

PaintLayerRuntime* Renderer::getActivePaintLayerRuntime()
{
    if (!ensureActivePaintLayerRuntime()) {
        return nullptr;
    }
    return m_projectSession.m_rasterLayerRuntimes.active(
        m_projectSession.m_projectDocument);
}

void Renderer::resetEditPreviewState()
{
    m_brushInput.reset(m_viewportOverlay);
}

const BrushSettings* Renderer::getBrushSettings() const
{
    return &m_projectSession.m_brushToolState.settings();
}

int Renderer::applyBrushSettings(const BrushSettings& settings)
{
    const int status = m_projectSession.m_brushToolState.applySettings(settings);
    if (status != 0) {
        return status;
    }
    PaintLayerRuntime* active_runtime =
        m_projectSession.m_rasterLayerRuntimes.active(
            m_projectSession.m_projectDocument);
    if (active_runtime && !active_runtime->refreshBrushToolState()) {
        return 2;
    }
    m_brushInput.markOverlayDirty();
    requestFrame();
    return 0;
}

bool Renderer::loadBrushPreset(const std::string& preset_name)
{
    BrushSettings next_settings;
    if (!load_brush_preset_from_preferences(
            preset_name,
            m_projectSession.m_brushToolState.settings(),
            &next_settings)) {
        return false;
    }
    return applyBrushSettings(next_settings) == 0;
}

void Renderer::setBrushSettings(const BrushSettings& settings)
{
    if (applyBrushSettings(settings) != 0) {
        return;
    }
}

bool Renderer::handlePointer(const EnginePointerEvent& event)
{
    if (!m_projectSession.m_hasActiveProject) {
        return false;
    }
    if (!routePointerToViewportOverlay(event)) {
        ENGINE_LOG_ERROR("Renderer::handlePointer - failed to route pointer event to viewport overlay");
        return false;
    }
    if (m_viewportOverlay.wantsPointerCapture()) {
        return true;
    }
    if (!m_brushInput.routePointerToActiveRasterLayer(*this, event)) {
        ENGINE_LOG_ERROR("Renderer::handlePointer - failed to route pointer event to active raster layer");
        return false;
    }
    return true;
}

bool Renderer::routePointerToViewportOverlay(const EnginePointerEvent& event)
{
    float output_x = event.x;
    float output_y = event.y;

    const bool canvas_space =
        event.coordinate_space ==
        ENGINE_POINTER_SPACE_CANVAS_DOCUMENT_PIXELS;
    const bool output_space =
        event.coordinate_space ==
        ENGINE_POINTER_SPACE_ENGINE_OUTPUT_PIXELS;
    if (!output_space && canvas_space) {
        const Composition* composition = find_composition_by_id(
            m_projectSession.m_projectDocument,
            m_projectSession.m_projectDocument.active_composition_id);
        if (!composition ||
            composition->width == 0u ||
            composition->height == 0u) {
            return true;
        }
        const int output_width = presentationOutputWidth();
        const int output_height = presentationOutputHeight();
        const double comp_x = std::clamp(
            static_cast<double>(event.x),
            0.0,
            static_cast<double>(composition->width) - 1.0);
        const double comp_y = std::clamp(
            static_cast<double>(event.y),
            0.0,
            static_cast<double>(composition->height) - 1.0);
        if (!m_cameraController.mapCompositionToOutput(
                comp_x,
                comp_y,
                composition->width,
                composition->height,
                output_width,
                output_height,
                &output_x,
                &output_y)) {
            return true;
        }
    }

    if (!std::isfinite(output_x) || !std::isfinite(output_y)) {
        return true;
    }

    m_viewportOverlay.submitPointerEvent(event, output_x, output_y);
    if (m_transformOverlaySettings.enabled != 0u) {
        m_brushInput.markOverlayDirty();
        requestFrame();
    }
    return true;
}

bool Renderer::ensureActivePaintLayerRuntime()
{
    return m_projectSession.m_rasterLayerRuntimes.ensureActive(
        m_projectSession.m_projectDocument,
        &m_projectSession.m_brushToolState);
}

bool Renderer::ensureActivePaintLayerRuntimeForEdit()
{
    if (!m_projectSession.m_hasActiveProject) {
        return false;
    }
    Composition* composition = find_composition_by_id(
        m_projectSession.m_projectDocument,
        m_projectSession.m_projectDocument.active_composition_id);
    if (!composition || composition->active_layer_id == 0u) {
        return true;
    }
    Layer* layer = find_layer_by_id(*composition, composition->active_layer_id);
    if (!layer || !raster_content(*layer) || !layer->visible || layer->locked) {
        return true;
    }

    DrawingId drawing_id = kInvalidDrawingId;
    if (!resolve_active_raster_drawing_id(
            m_projectSession.m_projectDocument,
            &drawing_id)) {
        return true;
    }
    return ensureActivePaintLayerRuntime();
}

} // namespace AnimationAPP
