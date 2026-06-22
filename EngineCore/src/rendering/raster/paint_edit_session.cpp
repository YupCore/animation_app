#include "rendering/raster/paint_edit_session.h"

#include "common/log.h"
#include "rendering/raster/paint_layer_runtime.h"
#include "rendering/render_debug.h"

#include <chrono>
#include <glm.hpp>

namespace AnimationAPP {

void PaintEditSession::reset() {
    m_isDrawing = false;
    m_penDown = false;
    m_penPressure = 1.0f;
    m_smoothPressure = 1.0f;
    m_penTiltX = 0.0f;
    m_penTiltY = 0.0f;
}

PaintEditSessionResult PaintEditSession::handlePointer(
    const EnginePointerEvent& event,
    PaintLayerRuntime& runtime,
    const PaintEditSessionContext& context) {
    PaintEditSessionResult result;

    const auto event_phase = static_cast<EnginePointerEventType>(event.phase);
    const auto event_kind = static_cast<EnginePointerKind>(event.kind);

    if (event.coordinate_space == ENGINE_POINTER_SPACE_ENGINE_OUTPUT_PIXELS) {
        ENGINE_LOG_ERROR(
            "PaintEditSession::handlePointer - output-space event reached paint session without viewport/layer mapping");
        return result;
    }

    const float layer_x = event.x;
    const float layer_y = event.y;

    if (render_debug_enabled()) {
        ENGINE_LOG(
            "[render.debug] PaintEditSession::pointer phase=%u kind=%u coord_space=%u layer=(%.2f,%.2f) "
            "pressure=%.3f buttons=%u active_comp=%u active_layer=%u canvas_size=%dx%d session_drawing=%d runtime_drawing=%d",
            static_cast<unsigned>(event.phase),
            static_cast<unsigned>(event.kind),
            static_cast<unsigned>(event.coordinate_space),
            layer_x,
            layer_y,
            event.pressure,
            event.buttons,
            context.composition_id,
            context.layer_id,
            runtime.getLayerWidth(),
            runtime.getLayerHeight(),
            m_isDrawing ? 1 : 0,
            runtime.isDrawing() ? 1 : 0);
    }

    switch (event_phase) {
    case ENGINE_POINTER_DOWN:
        m_penDown = true;
        if (event_kind == ENGINE_POINTER_KIND_STYLUS) {
            m_penPressure = event.pressure > 0.0f ? event.pressure : 1.0f;
            m_penTiltX = event.tilt_x;
            m_penTiltY = event.tilt_y;
        } else {
            m_smoothPressure = event.pressure > 0.0f ? event.pressure : 1.0f;
            m_penPressure = m_smoothPressure;
        }
        if (!m_isDrawing) {
            // Bucket fill is a one-shot click; do not start a stroke. The
            // flood fill is its own undoable commit so the existing
            // finalize path in renderer_brush_input still fires.
            if (runtime.getBrushSettings().type == BrushType::Fill) {
                const BrushSettings& fill_settings = runtime.getBrushSettings();
                const int seed_x = static_cast<int>(std::floor(layer_x));
                const int seed_y = static_cast<int>(std::floor(layer_y));
                const bool flood_ok = runtime.floodFill(
                    seed_x,
                    seed_y,
                    fill_settings.fill.tolerance,
                    fill_settings.fill.contiguous);
                if (render_debug_enabled()) {
                    ENGINE_LOG(
                        "[render.debug] PaintEditSession::pointer bucket fill seed=(%d,%d) tolerance=%.3f contiguous=%d ok=%d",
                        seed_x,
                        seed_y,
                        fill_settings.fill.tolerance,
                        fill_settings.fill.contiguous ? 1 : 0,
                        flood_ok ? 1 : 0);
                }
                if (flood_ok) {
                    result.frame_dirty = true;
                    result.stroke_committed = true;
                }
                break;
            }
            runtime.beginStroke(StrokePoint(
                glm::vec2(layer_x, layer_y),
                m_penPressure,
                glm::vec2(m_penTiltX, m_penTiltY),
                event.orientation_radians,
                event.tilt_radians,
                event.input_flags,
                context.now_seconds));
            result.frame_dirty = runtime.isDrawing();
            m_isDrawing = runtime.isDrawing();
            if (render_debug_enabled()) {
                ENGINE_LOG(
                    "[render.debug] PaintEditSession::pointer began stroke session_drawing=%d runtime_drawing=%d display_tex=%u",
                    m_isDrawing ? 1 : 0,
                    runtime.isDrawing() ? 1 : 0,
                    runtime.getDisplayTextureID());
                render_debug_log_gl_errors("PaintEditSession::beginStroke");
            }
        }
        break;

    case ENGINE_POINTER_MOVE:
        if (event_kind == ENGINE_POINTER_KIND_STYLUS) {
            m_penPressure = event.pressure > 0.0f ? event.pressure : 1.0f;
            m_penTiltX = event.tilt_x;
            m_penTiltY = event.tilt_y;
        } else {
            const float target = event.pressure > 0.0f ? event.pressure : 1.0f;
            m_smoothPressure = glm::mix(m_smoothPressure, target, 0.3f);
            m_penPressure = m_smoothPressure;
        }
        if (m_isDrawing && m_penDown) {
            runtime.continueStroke(StrokePoint(
                glm::vec2(layer_x, layer_y),
                m_penPressure,
                glm::vec2(m_penTiltX, m_penTiltY),
                event.orientation_radians,
                event.tilt_radians,
                event.input_flags,
                context.now_seconds), context.dt);
            result.frame_dirty = true;
            render_debug_log_gl_errors("PaintEditSession::continueStroke");
        } else {
            (void)runtime.updateHoverPosition(
                glm::vec2(layer_x, layer_y),
                context.now_seconds);
        }
        break;

    case ENGINE_POINTER_HOVER:
        if (!m_isDrawing) {
            (void)runtime.updateHoverPosition(
                glm::vec2(layer_x, layer_y),
                context.now_seconds);
        }
        break;

    case ENGINE_POINTER_UP:
    case ENGINE_POINTER_CANCEL:
        m_penDown = false;
        m_penPressure = 1.0f;
        if (m_isDrawing) {
            const auto t_end_begin = std::chrono::steady_clock::now();
            ENGINE_LOG("[brush.t] PaintEditSession::pointer phase=END begin runtime.endStroke()");
            runtime.endStroke();
            const auto t_end_end = std::chrono::steady_clock::now();
            ENGINE_LOG(
                "[brush.t] PaintEditSession::pointer phase=END runtime.endStroke() returned elapsed_ms=%.3f",
                std::chrono::duration<double, std::milli>(t_end_end - t_end_begin).count());
            result.frame_dirty = true;
            result.stroke_committed = true;
            m_isDrawing = false;
            if (render_debug_enabled()) {
                ENGINE_LOG(
                    "[render.debug] PaintEditSession::pointer ended stroke session_drawing=%d runtime_drawing=%d display_tex=%u",
                    m_isDrawing ? 1 : 0,
                    runtime.isDrawing() ? 1 : 0,
                    runtime.getDisplayTextureID());
                render_debug_log_gl_errors("PaintEditSession::endStroke");
                render_debug_log_texture_summary(
                    "active paint runtime after endStroke",
                    runtime.getDisplayTextureID(),
                    runtime.getLayerWidth(),
                    runtime.getLayerHeight());
            }
        }
        break;
    }

    return result;
}

} // namespace AnimationAPP
