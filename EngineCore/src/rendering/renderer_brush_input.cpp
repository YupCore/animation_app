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
#include <limits>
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
    clearBrushPreview(overlay);
}

void RendererBrushInput::clearBrushPreview(ViewportOverlay& overlay)
{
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
        clearBrushPreview(renderer.m_viewportOverlay);
        m_overlayDirty = true;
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
    if (static_cast<EnginePointerEventType>(event.phase) == ENGINE_POINTER_CANCEL) {
        m_brushInput.clearBrushPreview(m_viewportOverlay);
        m_brushInput.markOverlayDirty();
        requestFrame();
    }
    if (m_transformOverlaySettings.enabled != 0u) {
        return true;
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

    const TransformOverlayRectInteraction interaction =
        m_viewportOverlay.submitPointerEvent(event, output_x, output_y);
    if (!handleTransformOverlayInteraction(interaction)) {
        return false;
    }
    if (static_cast<EnginePointerEventType>(event.phase) == ENGINE_POINTER_CANCEL &&
        m_transformOverlaySettings.enabled != 0u &&
        m_transformOverlaySettings.mode !=
            static_cast<std::uint32_t>(ENGINE_TRANSFORM_OVERLAY_MODE_RECT)) {
        if (!cancelGizmoTransformDrag()) {
            return false;
        }
    }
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

bool Renderer::handleTransformOverlayInteraction(
    const TransformOverlayRectInteraction& interaction)
{
    if (!interaction.valid ||
        m_transformOverlaySettings.enabled == 0u ||
        m_transformOverlaySettings.mode !=
            static_cast<std::uint32_t>(ENGINE_TRANSFORM_OVERLAY_MODE_RECT)) {
        return true;
    }

    if (interaction.drag_canceled) {
        return cancelRectTransformDrag();
    }
    if (interaction.drag_began) {
        return beginRectTransformDrag(interaction);
    }
    if (m_rectTransformDragState.active) {
        if (interaction.drag_ended) {
            return endRectTransformDrag();
        }
        return updateRectTransformDrag(interaction);
    }
    return true;
}

bool Renderer::beginRectTransformDrag(
    const TransformOverlayRectInteraction& interaction)
{
    if (interaction.target == TransformOverlayRectTarget::None) {
        return true;
    }

    Composition* composition = nullptr;
    Layer* layer = nullptr;
    std::uint32_t source_width = 0u;
    std::uint32_t source_height = 0u;
    RasterIntRect source_bounds{0, 0, 0, 0};
    if (!resolveActiveTransformLayer(
            &composition,
            &layer,
            &source_width,
            &source_height,
            &source_bounds)) {
        return true;
    }

    float composition_x = 0.0f;
    float composition_y = 0.0f;
    if (!mapOutputPointToComposition(
            interaction.output_x,
            interaction.output_y,
            false,
            &composition_x,
            &composition_y)) {
        return true;
    }

    glm::mat3 layer_to_composition(1.0f);
    if (!buildLayerToCompositionMatrixForSource(
            *layer,
            *composition,
            source_width,
            source_height,
            &layer_to_composition)) {
        return true;
    }
    const glm::mat3 composition_to_layer = glm::inverse(layer_to_composition);
    const glm::vec3 local_pointer =
        composition_to_layer *
        glm::vec3(composition_x, composition_y, 1.0f);
    if (!std::isfinite(local_pointer.x) || !std::isfinite(local_pointer.y)) {
        return true;
    }

    m_rectTransformDragState = RectTransformDragState{};
    m_rectTransformDragState.active = true;
    m_rectTransformDragState.composition_id = composition->id;
    m_rectTransformDragState.layer_id = layer->id;
    m_rectTransformDragState.source_width = source_width;
    m_rectTransformDragState.source_height = source_height;
    m_rectTransformDragState.source_bounds = source_bounds;
    m_rectTransformDragState.target = interaction.target;
    m_rectTransformDragState.start_transform = layer->transform;
    m_rectTransformDragState.start_output_x = interaction.output_x;
    m_rectTransformDragState.start_output_y = interaction.output_y;
    m_rectTransformDragState.start_composition_x = composition_x;
    m_rectTransformDragState.start_composition_y = composition_y;
    m_rectTransformDragState.dragged_local_x = local_pointer.x;
    m_rectTransformDragState.dragged_local_y = local_pointer.y;

    if (interaction.target >= TransformOverlayRectTarget::Handle0 &&
        interaction.target <= TransformOverlayRectTarget::Handle7) {
        const std::uint8_t index = static_cast<std::uint8_t>(interaction.target) -
            static_cast<std::uint8_t>(TransformOverlayRectTarget::Handle0);
        const std::uint8_t opposite_index = (index + 4u) % 8u;
        float handle_local_x = 0.0f;
        float handle_local_y = 0.0f;
        float fixed_local_x = 0.0f;
        float fixed_local_y = 0.0f;
        if (!resolveRectHandleLocalPoint(
                interaction.target,
                source_bounds,
                &handle_local_x,
                &handle_local_y) ||
            !resolveRectHandleLocalPoint(
                static_cast<TransformOverlayRectTarget>(
                    static_cast<std::uint8_t>(TransformOverlayRectTarget::Handle0) +
                    opposite_index),
                source_bounds,
                &fixed_local_x,
                &fixed_local_y)) {
            m_rectTransformDragState = RectTransformDragState{};
            return true;
        }
        m_rectTransformDragState.dragged_local_x = handle_local_x;
        m_rectTransformDragState.dragged_local_y = handle_local_y;
        m_rectTransformDragState.fixed_local_x = fixed_local_x;
        m_rectTransformDragState.fixed_local_y = fixed_local_y;

        const LayerTransform& start_transform = m_rectTransformDragState.start_transform;
        const float rotation = start_transform.rotation_radians;
        const float cos_theta = std::cos(rotation);
        const float sin_theta = std::sin(rotation);
        const float center_x =
            (static_cast<float>(composition->width) - static_cast<float>(source_width)) * 0.5f;
        const float center_y =
            (static_cast<float>(composition->height) - static_cast<float>(source_height)) * 0.5f;
        const float anchor_x = start_transform.anchor[0];
        const float anchor_y = start_transform.anchor[1];
        const float local_dx = fixed_local_x - anchor_x;
        const float local_dy = fixed_local_y - anchor_y;
        const float scaled_dx = local_dx * start_transform.scale[0];
        const float scaled_dy = local_dy * start_transform.scale[1];
        const float rotated_x = cos_theta * scaled_dx - sin_theta * scaled_dy;
        const float rotated_y = sin_theta * scaled_dx + cos_theta * scaled_dy;
        m_rectTransformDragState.fixed_composition_x =
            center_x + start_transform.position[0] + anchor_x + rotated_x;
        m_rectTransformDragState.fixed_composition_y =
            center_y + start_transform.position[1] + anchor_y + rotated_y;
    }

    return updateRectTransformDrag(interaction);
}

bool Renderer::updateRectTransformDrag(
    const TransformOverlayRectInteraction& interaction)
{
    if (!m_rectTransformDragState.active) {
        return true;
    }

    Composition* composition = find_composition_by_id(
        m_projectSession.m_projectDocument,
        m_rectTransformDragState.composition_id);
    if (!composition) {
        m_rectTransformDragState = RectTransformDragState{};
        return true;
    }
    Layer* layer = find_layer_by_id(*composition, m_rectTransformDragState.layer_id);
    if (!layer || layer->locked || !layer->visible) {
        m_rectTransformDragState = RectTransformDragState{};
        return true;
    }

    float composition_x = 0.0f;
    float composition_y = 0.0f;
    if (!mapOutputPointToComposition(
            interaction.output_x,
            interaction.output_y,
            false,
            &composition_x,
            &composition_y)) {
        return true;
    }

    LayerTransform next = m_rectTransformDragState.start_transform;
    const LayerTransform& start = m_rectTransformDragState.start_transform;
    const float source_width =
        static_cast<float>(m_rectTransformDragState.source_width);
    const float source_height =
        static_cast<float>(m_rectTransformDragState.source_height);
    const bool snap_enabled = m_transformOverlaySettings.snap_enabled != 0u;

    switch (m_rectTransformDragState.target) {
        case TransformOverlayRectTarget::MoveRegion: {
            next.position[0] =
                start.position[0] +
                (composition_x - m_rectTransformDragState.start_composition_x);
            next.position[1] =
                start.position[1] +
                (composition_y - m_rectTransformDragState.start_composition_y);
            if (snap_enabled) {
                snapRectMoveToCompositionBounds(
                    *composition,
                    next,
                    m_rectTransformDragState.source_width,
                    m_rectTransformDragState.source_height,
                    m_rectTransformDragState.source_bounds,
                    &next);
            }
            break;
        }
        case TransformOverlayRectTarget::Pivot: {
            glm::mat3 layer_to_composition(1.0f);
            if (!buildLayerToCompositionMatrixForSource(
                    *layer,
                    *composition,
                    m_rectTransformDragState.source_width,
                    m_rectTransformDragState.source_height,
                    &layer_to_composition)) {
                return true;
            }
            const glm::mat3 composition_to_layer = glm::inverse(layer_to_composition);
            const glm::vec3 local_pointer =
                composition_to_layer *
                glm::vec3(composition_x, composition_y, 1.0f);
            if (!std::isfinite(local_pointer.x) || !std::isfinite(local_pointer.y)) {
                return true;
            }

            const float rotation = start.rotation_radians;
            const float cos_theta = std::cos(rotation);
            const float sin_theta = std::sin(rotation);
            const float delta_anchor_x = start.anchor[0] - local_pointer.x;
            const float delta_anchor_y = start.anchor[1] - local_pointer.y;
            const float scaled_dx = delta_anchor_x * start.scale[0];
            const float scaled_dy = delta_anchor_y * start.scale[1];
            const float offset_x = cos_theta * scaled_dx - sin_theta * scaled_dy;
            const float offset_y = sin_theta * scaled_dx + cos_theta * scaled_dy;
            next.anchor[0] = local_pointer.x;
            next.anchor[1] = local_pointer.y;
            if (m_transformOverlaySettings.pivot_compensation_enabled != 0u) {
                next.position[0] = start.position[0] + offset_x;
                next.position[1] = start.position[1] + offset_y;
            }
            break;
        }
        case TransformOverlayRectTarget::Handle0:
        case TransformOverlayRectTarget::Handle1:
        case TransformOverlayRectTarget::Handle2:
        case TransformOverlayRectTarget::Handle3:
        case TransformOverlayRectTarget::Handle4:
        case TransformOverlayRectTarget::Handle5:
        case TransformOverlayRectTarget::Handle6:
        case TransformOverlayRectTarget::Handle7: {
            const float rotation = start.rotation_radians;
            const float cos_theta = std::cos(rotation);
            const float sin_theta = std::sin(rotation);
            const float axis_x_x = cos_theta;
            const float axis_x_y = sin_theta;
            const float axis_y_x = -sin_theta;
            const float axis_y_y = cos_theta;

            bool snap_x = false;
            bool snap_y = false;
            switch (m_rectTransformDragState.target) {
                case TransformOverlayRectTarget::Handle0:
                case TransformOverlayRectTarget::Handle2:
                case TransformOverlayRectTarget::Handle4:
                case TransformOverlayRectTarget::Handle6:
                    snap_x = true;
                    snap_y = true;
                    break;
                case TransformOverlayRectTarget::Handle1:
                case TransformOverlayRectTarget::Handle5:
                    snap_y = true;
                    break;
                case TransformOverlayRectTarget::Handle3:
                case TransformOverlayRectTarget::Handle7:
                    snap_x = true;
                    break;
                default:
                    break;
            }
            if (snap_enabled) {
                snapTransformPointToCompositionBounds(
                    *composition,
                    snap_x,
                    snap_y,
                    &composition_x,
                    &composition_y);
            }

            const float world_delta_x =
                composition_x - m_rectTransformDragState.fixed_composition_x;
            const float world_delta_y =
                composition_y - m_rectTransformDragState.fixed_composition_y;
            const float projected_x =
                world_delta_x * axis_x_x + world_delta_y * axis_x_y;
            const float projected_y =
                world_delta_x * axis_y_x + world_delta_y * axis_y_y;

            const float denominator_x =
                m_rectTransformDragState.dragged_local_x -
                m_rectTransformDragState.fixed_local_x;
            const float denominator_y =
                m_rectTransformDragState.dragged_local_y -
                m_rectTransformDragState.fixed_local_y;
            constexpr float kScaleEpsilon = 1e-4f;
            float next_scale_x = start.scale[0];
            float next_scale_y = start.scale[1];
            if (std::abs(denominator_x) > kScaleEpsilon) {
                next_scale_x = projected_x / denominator_x;
            }
            if (std::abs(denominator_y) > kScaleEpsilon) {
                next_scale_y = projected_y / denominator_y;
            }

            const float center_x =
                (static_cast<float>(composition->width) - source_width) * 0.5f;
            const float center_y =
                (static_cast<float>(composition->height) - source_height) * 0.5f;
            const float anchor_x = start.anchor[0];
            const float anchor_y = start.anchor[1];
            const float fixed_local_dx =
                m_rectTransformDragState.fixed_local_x - anchor_x;
            const float fixed_local_dy =
                m_rectTransformDragState.fixed_local_y - anchor_y;
            const float scaled_fixed_x = fixed_local_dx * next_scale_x;
            const float scaled_fixed_y = fixed_local_dy * next_scale_y;
            const float rotated_fixed_x =
                cos_theta * scaled_fixed_x - sin_theta * scaled_fixed_y;
            const float rotated_fixed_y =
                sin_theta * scaled_fixed_x + cos_theta * scaled_fixed_y;

            next.scale[0] = next_scale_x;
            next.scale[1] = next_scale_y;
            next.position[0] =
                m_rectTransformDragState.fixed_composition_x -
                (center_x + anchor_x + rotated_fixed_x);
            next.position[1] =
                m_rectTransformDragState.fixed_composition_y -
                (center_y + anchor_y + rotated_fixed_y);
            break;
        }
        case TransformOverlayRectTarget::None:
            return true;
    }

    if (!applyLayerTransformWithCacheInvalidation(
            *this,
            *composition,
            *layer,
            next)) {
        return false;
    }
    return true;
}

bool Renderer::endRectTransformDrag()
{
    m_rectTransformDragState = RectTransformDragState{};
    return true;
}

bool Renderer::cancelRectTransformDrag()
{
    if (!m_rectTransformDragState.active) {
        return true;
    }
    Composition* composition = find_composition_by_id(
        m_projectSession.m_projectDocument,
        m_rectTransformDragState.composition_id);
    Layer* layer = composition
        ? find_layer_by_id(*composition, m_rectTransformDragState.layer_id)
        : nullptr;
    if (composition && layer) {
        if (!applyLayerTransformWithCacheInvalidation(
                *this,
                *composition,
                *layer,
                m_rectTransformDragState.start_transform)) {
            return false;
        }
    }
    m_rectTransformDragState = RectTransformDragState{};
    return true;
}

bool Renderer::handleTransformGizmoInteraction(
    const TransformOverlayGizmoInteraction& interaction)
{
    if (!interaction.valid ||
        m_transformOverlaySettings.enabled == 0u ||
        m_transformOverlaySettings.mode ==
            static_cast<std::uint32_t>(ENGINE_TRANSFORM_OVERLAY_MODE_RECT)) {
        return true;
    }

    if (interaction.drag_began) {
        if (!beginGizmoTransformDrag()) {
            return false;
        }
    }
    if (m_gizmoTransformDragState.active &&
        (interaction.dragging || interaction.drag_ended)) {
        if (!updateGizmoTransformDrag(interaction)) {
            return false;
        }
    }
    if (interaction.drag_ended) {
        return endGizmoTransformDrag();
    }
    return true;
}

bool Renderer::beginGizmoTransformDrag()
{
    Composition* composition = nullptr;
    Layer* layer = nullptr;
    std::uint32_t source_width = 0u;
    std::uint32_t source_height = 0u;
    if (!resolveActiveTransformLayer(
            &composition,
            &layer,
            &source_width,
            &source_height)) {
        return true;
    }

    m_gizmoTransformDragState = GizmoTransformDragState{};
    m_gizmoTransformDragState.active = true;
    m_gizmoTransformDragState.composition_id = composition->id;
    m_gizmoTransformDragState.layer_id = layer->id;
    m_gizmoTransformDragState.source_width = source_width;
    m_gizmoTransformDragState.source_height = source_height;
    m_gizmoTransformDragState.start_transform = layer->transform;
    return true;
}

bool Renderer::updateGizmoTransformDrag(
    const TransformOverlayGizmoInteraction& interaction)
{
    if (!m_gizmoTransformDragState.active) {
        return true;
    }

    Composition* composition = find_composition_by_id(
        m_projectSession.m_projectDocument,
        m_gizmoTransformDragState.composition_id);
    if (!composition) {
        m_gizmoTransformDragState = GizmoTransformDragState{};
        return true;
    }
    Layer* layer = find_layer_by_id(*composition, m_gizmoTransformDragState.layer_id);
    if (!layer || layer->locked || !layer->visible) {
        m_gizmoTransformDragState = GizmoTransformDragState{};
        return true;
    }

    glm::mat3 composition_to_output(1.0f);
    glm::mat3 output_to_composition(1.0f);
    if (!buildCompositionOutputMatrix(
            *composition,
            &composition_to_output,
            &output_to_composition)) {
        return true;
    }

    const std::array<float, 16>& model = interaction.model;
    glm::mat3 layer_to_output(1.0f);
    layer_to_output[0][0] = model[0];
    layer_to_output[0][1] = model[1];
    layer_to_output[1][0] = model[4];
    layer_to_output[1][1] = model[5];
    layer_to_output[2][0] = model[12];
    layer_to_output[2][1] = model[13];

    const LayerTransform& reference = layer->transform;
    glm::mat3 translation_from_anchor(1.0f);
    translation_from_anchor[2][0] = -reference.anchor[0];
    translation_from_anchor[2][1] = -reference.anchor[1];
    layer_to_output = layer_to_output * translation_from_anchor;

    const glm::mat3 layer_to_composition =
        output_to_composition * layer_to_output;
    LayerTransform next = layer->transform;
    if (!decomposeLayerToCompositionMatrix(
            layer_to_composition,
            reference,
            *composition,
            m_gizmoTransformDragState.source_width,
            m_gizmoTransformDragState.source_height,
            &next)) {
        return true;
    }
    if (!applyLayerTransformWithCacheInvalidation(
            *this,
            *composition,
            *layer,
            next)) {
        return false;
    }
    return true;
}

bool Renderer::endGizmoTransformDrag()
{
    m_gizmoTransformDragState = GizmoTransformDragState{};
    return true;
}

bool Renderer::cancelGizmoTransformDrag()
{
    if (!m_gizmoTransformDragState.active) {
        return true;
    }
    Composition* composition = find_composition_by_id(
        m_projectSession.m_projectDocument,
        m_gizmoTransformDragState.composition_id);
    Layer* layer = composition
        ? find_layer_by_id(*composition, m_gizmoTransformDragState.layer_id)
        : nullptr;
    if (composition && layer) {
        if (!applyLayerTransformWithCacheInvalidation(
                *this,
                *composition,
                *layer,
                m_gizmoTransformDragState.start_transform)) {
            return false;
        }
    }
    m_gizmoTransformDragState = GizmoTransformDragState{};
    return true;
}

bool Renderer::buildCompositionOutputMatrix(
    const Composition& composition,
    glm::mat3* out_composition_to_output,
    glm::mat3* out_output_to_composition) const
{
    if (!out_composition_to_output || !out_output_to_composition ||
        composition.width == 0u || composition.height == 0u) {
        return false;
    }

    const int output_width = presentationOutputWidth();
    const int output_height = presentationOutputHeight();
    if (output_width <= 0 || output_height <= 0) {
        return false;
    }

    float origin_x = 0.0f;
    float origin_y = 0.0f;
    float x1_x = 0.0f;
    float x1_y = 0.0f;
    float y1_x = 0.0f;
    float y1_y = 0.0f;
    if (!m_cameraController.mapCompositionToOutput(
            0.0,
            0.0,
            composition.width,
            composition.height,
            output_width,
            output_height,
            &origin_x,
            &origin_y) ||
        !m_cameraController.mapCompositionToOutput(
            1.0,
            0.0,
            composition.width,
            composition.height,
            output_width,
            output_height,
            &x1_x,
            &x1_y) ||
        !m_cameraController.mapCompositionToOutput(
            0.0,
            1.0,
            composition.width,
            composition.height,
            output_width,
            output_height,
            &y1_x,
            &y1_y)) {
        return false;
    }

    glm::mat3 composition_to_output(1.0f);
    composition_to_output[0][0] = x1_x - origin_x;
    composition_to_output[0][1] = x1_y - origin_y;
    composition_to_output[1][0] = y1_x - origin_x;
    composition_to_output[1][1] = y1_y - origin_y;
    composition_to_output[2][0] = origin_x;
    composition_to_output[2][1] = origin_y;
    const float determinant = glm::determinant(composition_to_output);
    if (std::abs(determinant) <= std::numeric_limits<float>::epsilon()) {
        return false;
    }

    *out_composition_to_output = composition_to_output;
    *out_output_to_composition = glm::inverse(composition_to_output);
    return true;
}

bool Renderer::mapOutputPointToComposition(
    float output_x,
    float output_y,
    bool clamp_to_bounds,
    float* out_composition_x,
    float* out_composition_y) const
{
    if (!out_composition_x || !out_composition_y) {
        return false;
    }
    const int output_width = presentationOutputWidth();
    const int output_height = presentationOutputHeight();
    if (output_width <= 0 || output_height <= 0) {
        return false;
    }

    EnginePointerEvent output_event = engine_pointer_event_v2_defaults();
    output_event.coordinate_space = static_cast<std::uint16_t>(
        ENGINE_POINTER_SPACE_ENGINE_OUTPUT_PIXELS);
    output_event.phase = static_cast<std::uint16_t>(ENGINE_POINTER_MOVE);
    output_event.x = output_x;
    output_event.y = output_y;

    EnginePointerEvent composition_event = output_event;
    if (!m_cameraController.mapOutputPointerToComposition(
            output_event,
            output_width,
            output_height,
            false,
            clamp_to_bounds,
            &composition_event)) {
        return false;
    }
    *out_composition_x = composition_event.x;
    *out_composition_y = composition_event.y;
    return std::isfinite(*out_composition_x) && std::isfinite(*out_composition_y);
}

bool Renderer::snapTransformPointToCompositionBounds(
    const Composition& composition,
    bool snap_x,
    bool snap_y,
    float* composition_x,
    float* composition_y) const
{
    if ((!snap_x && !snap_y) || !composition_x || !composition_y) {
        return false;
    }
    glm::mat3 composition_to_output(1.0f);
    glm::mat3 output_to_composition(1.0f);
    if (!buildCompositionOutputMatrix(
            composition,
            &composition_to_output,
            &output_to_composition)) {
        return false;
    }

    constexpr float kSnapThresholdOutputPx = 12.0f;
    bool snapped = false;
    if (snap_x) {
        const glm::vec3 pointer_output =
            composition_to_output *
            glm::vec3(*composition_x, *composition_y, 1.0f);
        const glm::vec3 left_output =
            composition_to_output *
            glm::vec3(0.0f, *composition_y, 1.0f);
        const glm::vec3 right_output =
            composition_to_output *
            glm::vec3(static_cast<float>(composition.width), *composition_y, 1.0f);
        if (std::abs(pointer_output.x - left_output.x) <=
            kSnapThresholdOutputPx) {
            *composition_x = 0.0f;
            snapped = true;
        } else if (std::abs(pointer_output.x - right_output.x) <=
                   kSnapThresholdOutputPx) {
            *composition_x = static_cast<float>(composition.width);
            snapped = true;
        }
    }
    if (snap_y) {
        const glm::vec3 pointer_output =
            composition_to_output *
            glm::vec3(*composition_x, *composition_y, 1.0f);
        const glm::vec3 top_output =
            composition_to_output *
            glm::vec3(*composition_x, 0.0f, 1.0f);
        const glm::vec3 bottom_output =
            composition_to_output *
            glm::vec3(*composition_x, static_cast<float>(composition.height), 1.0f);
        if (std::abs(pointer_output.y - top_output.y) <=
            kSnapThresholdOutputPx) {
            *composition_y = 0.0f;
            snapped = true;
        } else if (std::abs(pointer_output.y - bottom_output.y) <=
                   kSnapThresholdOutputPx) {
            *composition_y = static_cast<float>(composition.height);
            snapped = true;
        }
    }
    return snapped;
}

bool Renderer::snapRectMoveToCompositionBounds(
    const Composition& composition,
    const LayerTransform& transform,
    std::uint32_t source_width,
    std::uint32_t source_height,
    const RasterIntRect& source_bounds,
    LayerTransform* in_out_transform) const
{
    if (!in_out_transform ||
        source_width == 0u ||
        source_height == 0u ||
        source_bounds.width <= 0 ||
        source_bounds.height <= 0) {
        return false;
    }

    Layer probe;
    probe.transform = transform;
    glm::mat3 layer_to_composition(1.0f);
    if (!buildLayerToCompositionMatrixForSource(
            probe,
            composition,
            source_width,
            source_height,
            &layer_to_composition)) {
        return false;
    }

    const float min_x = static_cast<float>(source_bounds.x);
    const float min_y = static_cast<float>(source_bounds.y);
    const float max_x = static_cast<float>(source_bounds.x + source_bounds.width);
    const float max_y = static_cast<float>(source_bounds.y + source_bounds.height);
    const glm::vec3 points[4] = {
        layer_to_composition * glm::vec3(min_x, min_y, 1.0f),
        layer_to_composition * glm::vec3(max_x, min_y, 1.0f),
        layer_to_composition * glm::vec3(max_x, max_y, 1.0f),
        layer_to_composition * glm::vec3(min_x, max_y, 1.0f),
    };

    float bounds_min_x = points[0].x;
    float bounds_max_x = points[0].x;
    float bounds_min_y = points[0].y;
    float bounds_max_y = points[0].y;
    for (const glm::vec3& point : points) {
        bounds_min_x = std::min(bounds_min_x, point.x);
        bounds_max_x = std::max(bounds_max_x, point.x);
        bounds_min_y = std::min(bounds_min_y, point.y);
        bounds_max_y = std::max(bounds_max_y, point.y);
    }

    glm::mat3 composition_to_output(1.0f);
    glm::mat3 output_to_composition(1.0f);
    if (!buildCompositionOutputMatrix(
            composition,
            &composition_to_output,
            &output_to_composition)) {
        return false;
    }
    const float output_scale_x = glm::length(
        glm::vec2(composition_to_output[0][0], composition_to_output[0][1]));
    const float output_scale_y = glm::length(
        glm::vec2(composition_to_output[1][0], composition_to_output[1][1]));
    constexpr float kSnapThresholdOutputPx = 12.0f;
    float correction_x = 0.0f;
    float correction_y = 0.0f;
    bool snapped = false;
    if (output_scale_x > 0.0f) {
        if (std::abs(bounds_min_x) * output_scale_x <=
            kSnapThresholdOutputPx) {
            correction_x = -bounds_min_x;
            snapped = true;
        } else if (std::abs(static_cast<float>(composition.width) - bounds_max_x) *
                       output_scale_x <=
                   kSnapThresholdOutputPx) {
            correction_x = static_cast<float>(composition.width) - bounds_max_x;
            snapped = true;
        }
    }
    if (output_scale_y > 0.0f) {
        if (std::abs(bounds_min_y) * output_scale_y <=
            kSnapThresholdOutputPx) {
            correction_y = -bounds_min_y;
            snapped = true;
        } else if (std::abs(static_cast<float>(composition.height) - bounds_max_y) *
                       output_scale_y <=
                   kSnapThresholdOutputPx) {
            correction_y = static_cast<float>(composition.height) - bounds_max_y;
            snapped = true;
        }
    }
    if (snapped) {
        in_out_transform->position[0] += correction_x;
        in_out_transform->position[1] += correction_y;
    }
    return snapped;
}

bool Renderer::resolveRectHandleLocalPoint(
    TransformOverlayRectTarget target,
    const RasterIntRect& source_bounds,
    float* out_local_x,
    float* out_local_y)
{
    if (!out_local_x || !out_local_y ||
        source_bounds.width <= 0 ||
        source_bounds.height <= 0) {
        return false;
    }
    const float min_x = static_cast<float>(source_bounds.x);
    const float min_y = static_cast<float>(source_bounds.y);
    const float max_x = static_cast<float>(source_bounds.x + source_bounds.width);
    const float max_y = static_cast<float>(source_bounds.y + source_bounds.height);
    const float center_x = 0.5f * (min_x + max_x);
    const float center_y = 0.5f * (min_y + max_y);
    switch (target) {
        case TransformOverlayRectTarget::Handle0:
            *out_local_x = min_x;
            *out_local_y = min_y;
            return true;
        case TransformOverlayRectTarget::Handle1:
            *out_local_x = center_x;
            *out_local_y = min_y;
            return true;
        case TransformOverlayRectTarget::Handle2:
            *out_local_x = max_x;
            *out_local_y = min_y;
            return true;
        case TransformOverlayRectTarget::Handle3:
            *out_local_x = max_x;
            *out_local_y = center_y;
            return true;
        case TransformOverlayRectTarget::Handle4:
            *out_local_x = max_x;
            *out_local_y = max_y;
            return true;
        case TransformOverlayRectTarget::Handle5:
            *out_local_x = center_x;
            *out_local_y = max_y;
            return true;
        case TransformOverlayRectTarget::Handle6:
            *out_local_x = min_x;
            *out_local_y = max_y;
            return true;
        case TransformOverlayRectTarget::Handle7:
            *out_local_x = min_x;
            *out_local_y = center_y;
            return true;
        default:
            return false;
    }
}

bool Renderer::resolveActiveTransformLayer(
    Composition** out_composition,
    Layer** out_layer,
    std::uint32_t* out_source_width,
    std::uint32_t* out_source_height,
    RasterIntRect* out_source_bounds)
{
    if (!out_composition || !out_layer || !out_source_width || !out_source_height) {
        return false;
    }
    *out_composition = nullptr;
    *out_layer = nullptr;
    *out_source_width = 0u;
    *out_source_height = 0u;
    if (out_source_bounds) {
        *out_source_bounds = RasterIntRect{0, 0, 0, 0};
    }

    const std::uint32_t target_composition_id =
        m_transformOverlaySettings.active_composition_id != 0u
            ? m_transformOverlaySettings.active_composition_id
            : m_projectSession.m_projectDocument.active_composition_id;
    Composition* composition = find_composition_by_id(
        m_projectSession.m_projectDocument,
        target_composition_id);
    if (!composition) {
        return false;
    }

    const std::uint32_t target_layer_id =
        m_transformOverlaySettings.active_layer_id != 0u
            ? m_transformOverlaySettings.active_layer_id
            : composition->active_layer_id;
    if (target_layer_id == 0u) {
        return false;
    }
    Layer* layer = find_layer_by_id(*composition, target_layer_id);
    if (!layer || layer->locked || !layer->visible) {
        return false;
    }

    std::uint32_t source_width = 0u;
    std::uint32_t source_height = 0u;
    if (const RasterLayer* raster = raster_content(*layer)) {
        source_width = raster->width;
        source_height = raster->height;
    } else if (const CompositionLayerContent* content = composition_content(*layer)) {
        const Composition* source = find_composition_by_id(
            m_projectSession.m_projectDocument,
            content->source_composition_id);
        if (source) {
            source_width = source->width;
            source_height = source->height;
        }
    }
    if (source_width == 0u || source_height == 0u) {
        return false;
    }

    if (out_source_bounds) {
        if (!resolveTransformOverlaySourceBounds(
                *composition,
                *layer,
                source_width,
                source_height,
                out_source_bounds)) {
            *out_source_bounds = RasterIntRect{
                0,
                0,
                static_cast<int>(source_width),
                static_cast<int>(source_height),
            };
        }
        if (out_source_bounds->width <= 0 || out_source_bounds->height <= 0) {
            *out_source_bounds = RasterIntRect{
                0,
                0,
                static_cast<int>(source_width),
                static_cast<int>(source_height),
            };
        }
    }

    *out_composition = composition;
    *out_layer = layer;
    *out_source_width = source_width;
    *out_source_height = source_height;
    return true;
}

bool Renderer::buildLayerToCompositionMatrixForSource(
    const Layer& layer,
    const Composition& composition,
    std::uint32_t source_width,
    std::uint32_t source_height,
    glm::mat3* out_matrix)
{
    if (!out_matrix || source_width == 0u || source_height == 0u) {
        return false;
    }

    glm::mat3 translation_to_position(1.0f);
    translation_to_position[2][0] = layer.transform.position[0];
    translation_to_position[2][1] = layer.transform.position[1];

    glm::mat3 translation_to_center(1.0f);
    translation_to_center[2][0] =
        (static_cast<float>(composition.width) - static_cast<float>(source_width)) * 0.5f;
    translation_to_center[2][1] =
        (static_cast<float>(composition.height) - static_cast<float>(source_height)) * 0.5f;

    glm::mat3 translation_to_anchor(1.0f);
    translation_to_anchor[2][0] = layer.transform.anchor[0];
    translation_to_anchor[2][1] = layer.transform.anchor[1];

    const float c = std::cos(layer.transform.rotation_radians);
    const float s = std::sin(layer.transform.rotation_radians);
    glm::mat3 rotation(1.0f);
    rotation[0][0] = c;
    rotation[1][0] = -s;
    rotation[0][1] = s;
    rotation[1][1] = c;

    glm::mat3 scale(1.0f);
    scale[0][0] = layer.transform.scale[0];
    scale[1][1] = layer.transform.scale[1];

    glm::mat3 translation_from_anchor(1.0f);
    translation_from_anchor[2][0] = -layer.transform.anchor[0];
    translation_from_anchor[2][1] = -layer.transform.anchor[1];

    const glm::mat3 layer_to_composition =
        translation_to_center *
        translation_to_position *
        translation_to_anchor *
        rotation *
        scale *
        translation_from_anchor;
    const float determinant = glm::determinant(layer_to_composition);
    if (std::abs(determinant) <= std::numeric_limits<float>::epsilon()) {
        return false;
    }

    *out_matrix = layer_to_composition;
    return true;
}

bool Renderer::decomposeLayerToCompositionMatrix(
    const glm::mat3& layer_to_composition,
    const LayerTransform& reference_transform,
    const Composition& composition,
    std::uint32_t source_width,
    std::uint32_t source_height,
    LayerTransform* out_transform)
{
    if (!out_transform || source_width == 0u || source_height == 0u) {
        return false;
    }

    const glm::vec2 x_axis(
        layer_to_composition[0][0],
        layer_to_composition[0][1]);
    const glm::vec2 y_axis(
        layer_to_composition[1][0],
        layer_to_composition[1][1]);
    const glm::vec2 translation(
        layer_to_composition[2][0],
        layer_to_composition[2][1]);

    constexpr float kScaleEpsilon = 1e-6f;
    const float scale_x_abs = glm::length(x_axis);
    if (!std::isfinite(scale_x_abs) || scale_x_abs <= kScaleEpsilon) {
        return false;
    }
    const glm::vec2 unit_x = x_axis / scale_x_abs;
    const glm::vec2 unit_x_perp(-unit_x.y, unit_x.x);
    const float scale_y_signed = glm::dot(unit_x_perp, y_axis);
    if (!std::isfinite(scale_y_signed)) {
        return false;
    }

    constexpr float kPi = 3.14159265358979323846f;
    const float rotation_a = std::atan2(unit_x.y, unit_x.x);
    const float rotation_b = rotation_a + kPi;
    const float scale_x_a = scale_x_abs;
    const float scale_y_a = scale_y_signed;
    const float scale_x_b = -scale_x_abs;
    const float scale_y_b = -scale_y_signed;

    const auto angle_delta = [kPi](float lhs, float rhs) {
        float delta = lhs - rhs;
        while (delta > kPi) {
            delta -= 2.0f * kPi;
        }
        while (delta < -kPi) {
            delta += 2.0f * kPi;
        }
        return std::abs(delta);
    };
    const auto score_candidate = [&](float rotation, float sx, float sy) {
        return angle_delta(rotation, reference_transform.rotation_radians) +
               0.25f *
                   (std::abs(sx - reference_transform.scale[0]) +
                    std::abs(sy - reference_transform.scale[1]));
    };
    const bool choose_a =
        score_candidate(rotation_a, scale_x_a, scale_y_a) <=
        score_candidate(rotation_b, scale_x_b, scale_y_b);

    const float rotation = choose_a ? rotation_a : rotation_b;
    const float scale_x = choose_a ? scale_x_a : scale_x_b;
    const float scale_y = choose_a ? scale_y_a : scale_y_b;

    const float center_x =
        (static_cast<float>(composition.width) - static_cast<float>(source_width)) * 0.5f;
    const float center_y =
        (static_cast<float>(composition.height) - static_cast<float>(source_height)) * 0.5f;
    const float anchor_x = reference_transform.anchor[0];
    const float anchor_y = reference_transform.anchor[1];
    const float cos_theta = std::cos(rotation);
    const float sin_theta = std::sin(rotation);
    const float scaled_anchor_x = anchor_x * scale_x;
    const float scaled_anchor_y = anchor_y * scale_y;
    const float rotated_anchor_x =
        cos_theta * scaled_anchor_x - sin_theta * scaled_anchor_y;
    const float rotated_anchor_y =
        sin_theta * scaled_anchor_x + cos_theta * scaled_anchor_y;

    LayerTransform next = reference_transform;
    next.rotation_radians = rotation;
    next.scale[0] = scale_x;
    next.scale[1] = scale_y;
    next.position[0] =
        translation.x - (center_x + anchor_x - rotated_anchor_x);
    next.position[1] =
        translation.y - (center_y + anchor_y - rotated_anchor_y);
    if (!std::isfinite(next.position[0]) ||
        !std::isfinite(next.position[1]) ||
        !std::isfinite(next.scale[0]) ||
        !std::isfinite(next.scale[1]) ||
        !std::isfinite(next.rotation_radians)) {
        return false;
    }

    *out_transform = next;
    return true;
}

bool Renderer::applyLayerTransformWithCacheInvalidation(
    Renderer& renderer,
    Composition& composition,
    Layer& layer,
    const LayerTransform& transform)
{
    const bool changed =
        layer.transform.position != transform.position ||
        layer.transform.scale != transform.scale ||
        layer.transform.rotation_radians != transform.rotation_radians ||
        layer.transform.anchor != transform.anchor;
    if (!AnimationAPP::set_layer_properties(
            renderer.m_projectSession.m_projectDocument,
            composition.id,
            layer.id,
            transform,
            layer.opacity)) {
        return false;
    }
    if (changed) {
        renderer.invalidateCompositionAndParents(composition.id);
        renderer.requestFrame();
    }
    return true;
}

} // namespace AnimationAPP
