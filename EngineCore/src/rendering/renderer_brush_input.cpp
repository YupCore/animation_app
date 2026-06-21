#include "rendering/renderer_brush_input.h"

#include "brush_engine/brush_preset_store.h"
#include "common/log.h"
#include "common/time.h"
#include "rendering/renderer.h"
#include "rendering/raster/paint_layer_runtime.h"
#include "rendering/raster/raster_layer_runtime.h"
#include "rendering/render_debug.h"
#include "rendering/render_target_desc.h"
#include "rendering/render_target_utils.h"
#include "rendering/visual_transform.h"
#include "rendering/overlays/viewport_overlay.h"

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

bool RendererBrushInput::reset(ViewportOverlay& overlay)
{
    const bool changed =
        m_hasBrushPreviewEvent ||
        m_paintEditSession.penDown() ||
        m_paintEditSession.isDrawing();
    m_paintEditSession.reset();
    clearBrushPreview(overlay);
    return changed;
}

void RendererBrushInput::clearBrushPreview(ViewportOverlay& overlay)
{
    const bool had_preview = m_hasBrushPreviewEvent;
    m_hasBrushPreviewEvent = false;
    if (had_preview) {
        m_overlayDirty = true;
    }
    overlay.clearBrushTipPreview();
}

void RendererBrushInput::clearDirtyState()
{
    m_inputStrokeDirty = false;
    m_overlayDirty = false;
}

bool RendererBrushInput::buildActiveBrushTipPreview(
    const RendererBrushInputDeps& deps,
    BrushTipPreview* out_preview)
{
    if (!out_preview || !m_hasBrushPreviewEvent) {
        return false;
    }

    PaintLayerRuntime* active_runtime =
        deps.rasterLayerRuntimes().active(deps.renderer->m_projectSession.m_projectDocument);
    if (!active_runtime || !active_runtime->isValid()) {
        return false;
    }

    Composition* composition = find_composition_by_id(
        const_cast<ProjectDocument&>(deps.renderer->m_projectSession.m_projectDocument),
        deps.renderer->m_projectSession.m_projectDocument.active_composition_id);
    if (!composition || composition->width == 0u || composition->height == 0u) {
        return false;
    }

    Layer* layer = find_layer_by_id(*composition, composition->active_layer_id);
    if (!layer || layer->kind != LayerKind::Raster) {
        return false;
    }

    DrawingId active_drawing_id = kInvalidDrawingId;
    if (!resolve_active_raster_drawing_id(
            deps.renderer->m_projectSession.m_projectDocument,
            &active_drawing_id)) {
        return false;
    }

    LayerRenderTransform render_transform;
    if (!build_raster_layer_render_transform(
            *composition,
            *layer,
            composition->active_frame,
            active_drawing_id,
            &render_transform)) {
        return false;
    }
    const glm::mat3 source_to_composition =
        render_transform.local_to_composition;

    PaintEditSessionContext context;
    context.viewport_width = deps.viewport_width;
    context.viewport_height = deps.viewport_height;
    context.composition_id =
        deps.renderer->m_projectSession.m_projectDocument.active_composition_id;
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
        source_to_composition * glm::vec3(preview.layer_position, 1.0f);
    if (!std::isfinite(composition_position.x) ||
        !std::isfinite(composition_position.y)) {
        return false;
    }

    const int output_width = deps.output_width;
    const int output_height = deps.output_height;
    if (output_width <= 0 || output_height <= 0) {
        return false;
    }

    ViewportDisplayMetrics metrics;
    double output_px_per_composition_x = 0.0;
    double output_px_per_composition_y = 0.0;
    if (!deps.renderer->m_cameraController.computeCompositionOutputMetrics(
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
        glm::vec2(source_to_composition * glm::vec3(1.0f, 0.0f, 0.0f));
    const glm::vec2 layer_y_axis =
        glm::vec2(source_to_composition * glm::vec3(0.0f, 1.0f, 0.0f));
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

    if (!deps.renderer->m_cameraController.mapCompositionToOutput(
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
    RendererBrushInputDeps& deps,
    const EnginePointerEvent& event)
{
    const auto event_phase = static_cast<EnginePointerEventType>(event.phase);
    if (event_phase == ENGINE_POINTER_CANCEL) {
        clearBrushPreview(deps.viewportOverlay());
        m_overlayDirty = true;
    }

    const bool needs_active_workspace =
        event_phase == ENGINE_POINTER_DOWN ||
        event_phase == ENGINE_POINTER_MOVE ||
        event_phase == ENGINE_POINTER_HOVER;
    if (needs_active_workspace &&
        !deps.renderer->ensureActivePaintLayerRuntimeForEdit()) {
        ENGINE_LOG_ERROR(
            "RendererBrushInput::routePointerToActiveRasterLayer - failed to prepare active edit runtime");
        return false;
    }

    PaintLayerRuntime* active_runtime =
        deps.rasterLayerRuntimes().active(deps.renderer->m_projectSession.m_projectDocument);
    if (!active_runtime) {
        if (render_debug_enabled()) {
            const Composition* composition = find_composition_by_id(
                const_cast<ProjectDocument&>(deps.renderer->m_projectSession.m_projectDocument),
                deps.renderer->m_projectSession.m_projectDocument.active_composition_id);
            const Layer* layer = composition
                ? find_layer_by_id(*composition, composition->active_layer_id)
                : nullptr;
            const LayerKind kind = layer ? layer->kind : LayerKind::Raster;
            ENGINE_LOG(
                "[render.debug] RendererBrushInput::routePointerToActiveRasterLayer - no active raster runtime (active_layer=%u kind=%u); pointer accepted without paint action",
                composition ? composition->active_layer_id : 0u,
                static_cast<unsigned>(kind));
        }
        deps.renderer->resetEditPreviewState();
        return true;
    }
    if (!active_runtime->isValid()) {
        return false;
    }

    EnginePointerEvent mapped_event = event;
    float composition_x = event.x;
    float composition_y = event.y;
    if (event.coordinate_space == ENGINE_POINTER_SPACE_ENGINE_OUTPUT_PIXELS) {
        const bool require_inside =
            event_phase == ENGINE_POINTER_DOWN ||
            ((event_phase == ENGINE_POINTER_MOVE ||
              event_phase == ENGINE_POINTER_HOVER) &&
             !m_paintEditSession.isDrawing());
        const bool clamp_to_bounds = event_phase != ENGINE_POINTER_DOWN;
        if (!deps.renderer->mapOutputPointToComposition(
                event.x,
                event.y,
                require_inside,
                clamp_to_bounds,
                &composition_x,
                &composition_y)) {
            if (event_phase == ENGINE_POINTER_UP ||
                event_phase == ENGINE_POINTER_CANCEL) {
                composition_x = 0.0f;
                composition_y = 0.0f;
            } else {
                return true;
            }
        }
    } else if (event.coordinate_space != ENGINE_POINTER_SPACE_LAYER_LOCAL_PIXELS) {
        return true;
    }
    if (event.coordinate_space != ENGINE_POINTER_SPACE_LAYER_LOCAL_PIXELS) {
        const Composition* composition = find_composition_by_id(
            const_cast<ProjectDocument&>(deps.renderer->m_projectSession.m_projectDocument),
            deps.renderer->m_projectSession.m_projectDocument.active_composition_id);
        if (!composition) {
            return false;
        }

        const Layer* layer = find_layer_by_id(
            *composition,
            composition->active_layer_id);
        if (!layer || !is_paintable_layer(*layer)) {
            // Defensive: if a non-paintable active layer somehow reaches this
            // branch (e.g. a future code path keeps a paint runtime alive for
            // a media layer), accept the pointer without painting and clear
            // any stale brush state. The normal path returns earlier via
            // RasterLayerRuntimeTable::active() == nullptr for non-raster
            // layers, so this is a safety net only.
            m_hasBrushPreviewEvent = false;
            m_paintEditSession.reset();
            active_runtime->clearCanvasSampleUnderlay();
            if (render_debug_enabled()) {
                const LayerKind kind = layer ? layer->kind : LayerKind::Raster;
                ENGINE_LOG(
                    "[render.debug] RendererBrushInput::routePointerToActiveRasterLayer - active layer %u is not paintable (kind=%u); pointer accepted without paint action",
                    composition->active_layer_id,
                    static_cast<unsigned>(kind));
            }
            return true;
        }

        DrawingId active_drawing_id = kInvalidDrawingId;
        if (!resolve_active_raster_drawing_id(
                deps.renderer->m_projectSession.m_projectDocument,
                &active_drawing_id)) {
            return false;
        }

        LayerRenderTransform render_transform;
        if (!build_raster_layer_render_transform(
                *composition,
                *layer,
                composition->active_frame,
                active_drawing_id,
                &render_transform)) {
            return false;
        }

        const glm::vec3 layer_point =
            render_transform.composition_to_local *
            glm::vec3(composition_x, composition_y, 1.0f);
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
                composition_x,
                composition_y,
                composition->width,
                composition->height,
                composition->active_layer_id,
                active_runtime->getLayerWidth(),
                active_runtime->getLayerHeight(),
                layer_point.x,
                layer_point.y,
                inside_active_layer ? 1 : 0,
                render_transform.composition_to_local[0][0],
                render_transform.composition_to_local[1][0],
                render_transform.composition_to_local[2][0],
                render_transform.composition_to_local[0][1],
                render_transform.composition_to_local[1][1],
                render_transform.composition_to_local[2][1],
                render_transform.composition_to_local[0][2],
                render_transform.composition_to_local[1][2],
                render_transform.composition_to_local[2][2]);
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
        mapped_event.coordinate_space = static_cast<std::uint16_t>(
            ENGINE_POINTER_SPACE_LAYER_LOCAL_PIXELS);
    }

    if (event_phase == ENGINE_POINTER_DOWN ||
        event_phase == ENGINE_POINTER_MOVE ||
        event_phase == ENGINE_POINTER_UP ||
        event_phase == ENGINE_POINTER_HOVER) {
        m_lastBrushPreviewEvent = mapped_event;
        m_hasBrushPreviewEvent = true;
    }

    if (event_phase == ENGINE_POINTER_DOWN &&
        !prepareActiveLayerBrushUnderlay(deps, *active_runtime)) {
        ENGINE_LOG_ERROR(
            "RendererBrushInput::routePointerToActiveRasterLayer - failed to prepare brush underlay");
        return false;
    }

    const float dt = deps.frame_timer_started
        ? static_cast<float>(Time::elapsedSeconds(deps.last_frame_time, Time::now()))
        : 1.0f / 60.0f;
    const Composition* active_composition = find_composition_by_id(
        const_cast<ProjectDocument&>(deps.renderer->m_projectSession.m_projectDocument),
        deps.renderer->m_projectSession.m_projectDocument.active_composition_id);
    if (!active_composition) {
        return false;
    }
    PaintEditSessionContext context;
    context.viewport_width = deps.viewport_width;
    context.viewport_height = deps.viewport_height;
    context.composition_id =
        deps.renderer->m_projectSession.m_projectDocument.active_composition_id;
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
        if (!deps.renderer->m_projectSession.finalizeCommittedBrushStroke(
                *deps.renderer,
                *active_runtime)) {
            ENGINE_LOG_ERROR(
                "RendererBrushInput::routePointerToActiveRasterLayer - failed to finalize committed brush stroke");
            return false;
        }
    }
    if (result.frame_dirty && !result.stroke_committed) {
        m_inputStrokeDirty = true;
    }
    return true;
}

bool RendererBrushInput::prepareActiveLayerBrushUnderlay(
    RendererBrushInputDeps& deps,
    PaintLayerRuntime& active_runtime)
{
    const BrushSettings& brush = active_runtime.getBrushSettings();
    if (brush.type != BrushType::Smudge && brush.type != BrushType::Blur) {
        active_runtime.clearCanvasSampleUnderlay();
        return true;
    }

    Composition* composition = find_composition_by_id(
        deps.renderer->m_projectSession.m_projectDocument,
        deps.renderer->m_projectSession.m_projectDocument.active_composition_id);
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
        deps.rasterLayerRuntimes().lookup();
    if (!deps.compositionRenderer().renderCompositionPrefixToTarget(
            deps.renderer->m_projectSession.m_projectDocument,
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
    if (!ensureActivePaintLayerRuntimeForEdit()) {
        return nullptr;
    }
    return m_projectSession.m_rasterLayerRuntimes.active(
        m_projectSession.m_projectDocument);
}

RendererBrushInputDeps Renderer::makeBrushInputDeps()
{
    RendererBrushInputDeps deps;
    deps.renderer = this;
    deps.raster_layer_runtimes = &m_projectSession.m_rasterLayerRuntimes;
    deps.composition_renderer = &m_compositionRenderer;
    deps.viewport_overlay = &m_viewportOverlay;
    deps.viewport_width = m_viewportWidth;
    deps.viewport_height = m_viewportHeight;
    deps.output_width = presentationOutputWidth();
    deps.output_height = presentationOutputHeight();
    deps.frame_timer_started = m_frameTimerStarted;
    deps.last_frame_time = m_lastFrameTime;
    return deps;
}

void Renderer::resetEditPreviewState()
{
    if (m_brushInput.reset(m_viewportOverlay)) {
        requestOverlayRender();
    }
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
    requestOverlayRender();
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
        requestOverlayRender();
    }
    if (m_transformOverlayController.enabled()) {
        return true;
    }
    if (m_viewportOverlay.wantsPointerCapture()) {
        return true;
    }
    RendererBrushInputDeps deps = makeBrushInputDeps();
    if (!m_brushInput.routePointerToActiveRasterLayer(deps, event)) {
        ENGINE_LOG_ERROR("Renderer::handlePointer - failed to route pointer event to active raster layer");
        return false;
    }
    return true;
}

bool Renderer::routePointerToViewportOverlay(const EnginePointerEvent& event)
{
    TransformOverlayContext overlay_context = makeTransformOverlayContext();
    return m_transformOverlayController.routePointerEvent(
        overlay_context,
        event);
}

bool Renderer::ensureActivePaintLayerRuntime()
{
    ENGINE_LOG("[brush.ws] Renderer::ensureActivePaintLayerRuntime enter");
    if (!m_projectSession.m_rasterLayerRuntimes.ensureActive(
            m_projectSession.m_projectDocument,
            nullptr)) {
        return false;
    }
    return m_projectSession.hydrateActiveWorkspacePayloadNeighborhood();
}

bool Renderer::ensureActivePaintLayerRuntimeForEdit()
{
        ENGINE_LOG("[brush.ws] Renderer::ensureActivePaintLayerRuntimeForEdit enter");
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
    if (!layer || !raster_content(*layer) || !layer->visible) {
        return true;
    }

    DrawingId drawing_id = kInvalidDrawingId;
    if (!resolve_active_raster_drawing_id(
            m_projectSession.m_projectDocument,
            &drawing_id)) {
        return true;
    }
    if (!ensureActivePaintLayerRuntime()) {
        return false;
    }
    const RasterLayerRuntimeState* active_state =
        m_projectSession.m_rasterLayerRuntimes.activeState(
            m_projectSession.m_projectDocument);
    if (!active_state) {
        return false;
    }
    return m_projectSession.m_rasterLayerRuntimes.acquireEditWorkspace(
        RasterLayerRuntimeKey{
            m_projectSession.m_projectDocument.active_composition_id,
            composition->active_layer_id,
            drawing_id,
        },
        active_state->width,
        active_state->height,
        &m_projectSession.m_brushToolState);
}

} // namespace AnimationAPP
