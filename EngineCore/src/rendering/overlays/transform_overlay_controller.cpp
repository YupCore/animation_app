#include "rendering/overlays/transform_overlay_controller.h"

#include "platform/log.h"
#include "platform/time.h"
#include "rendering/composition/composition_renderer.h"
#include "rendering/renderer.h"
#include "rendering/composition/layer_composite_state_builder.h"
#include "rendering/overlays/viewport_overlay.h"
#include "rendering/presentation/thumbnail_renderer.h"
#include "rendering/raster/raster_layer_runtime.h"
#include "rendering/renderer_brush_input.h"
#include "rendering/viewport_camera_controller.h"
#include "rendering/render_debug.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <vector>

namespace AnimationAPP {

namespace {

constexpr std::uint32_t kTransformBoundsSourceRaster = 1u;
constexpr std::uint32_t kTransformBoundsSourceComposition = 2u;
constexpr std::uint32_t kPrimaryButtonMask = 1u;

bool transform_target_is_cel(const EngineTransformOverlaySettings& settings) {
    return settings.target_kind ==
        static_cast<std::uint32_t>(ENGINE_TRANSFORM_OVERLAY_TARGET_CEL);
}

bool maintain_aspect_ratio_enabled(const EngineTransformOverlaySettings& settings) {
    return settings.maintain_aspect_ratio_enabled != 0u;
}

float choose_uniform_scale_factor(
    float start_scale_x,
    float start_scale_y,
    float candidate_scale_x,
    float candidate_scale_y,
    bool candidate_x_valid,
    bool candidate_y_valid)
{
    constexpr float kScaleEpsilon = 1e-4f;
    bool factor_x_valid = false;
    bool factor_y_valid = false;
    float factor_x = 1.0f;
    float factor_y = 1.0f;
    if (candidate_x_valid &&
        std::isfinite(candidate_scale_x) &&
        std::abs(start_scale_x) > kScaleEpsilon) {
        factor_x = candidate_scale_x / start_scale_x;
        factor_x_valid = std::isfinite(factor_x);
    }
    if (candidate_y_valid &&
        std::isfinite(candidate_scale_y) &&
        std::abs(start_scale_y) > kScaleEpsilon) {
        factor_y = candidate_scale_y / start_scale_y;
        factor_y_valid = std::isfinite(factor_y);
    }
    if (factor_x_valid && factor_y_valid) {
        const float delta_x = std::abs(factor_x - 1.0f);
        const float delta_y = std::abs(factor_y - 1.0f);
        return delta_x >= delta_y ? factor_x : factor_y;
    }
    if (factor_x_valid) {
        return factor_x;
    }
    if (factor_y_valid) {
        return factor_y;
    }
    return 1.0f;
}

} // namespace

void TransformOverlayContext::requestCompositionRender() const
{
    renderer->requestCompositionRender();
}

void TransformOverlayContext::requestOverlayRender() const
{
    renderer->requestOverlayRender();
}

void TransformOverlayController::releaseContextResources()
{
    m_transformBoundsReducer.shutdown();
    m_transformContentBoundsCache = TransformContentBoundsCacheEntry{};
}

void TransformOverlayController::shutdown()
{
    releaseContextResources();
    m_settings = engine_transform_overlay_settings_defaults_v1();
    m_rectTransformDragState = RectTransformDragState{};
    m_gizmoTransformDragState = GizmoTransformDragState{};
}

bool TransformOverlayController::setSettings(
    TransformOverlayContext& context,

    const EngineTransformOverlaySettings& settings)
{
    const bool current_enabled = m_settings.enabled != 0u;
    const bool current_rect_mode =
        m_settings.mode ==
        static_cast<std::uint32_t>(ENGINE_TRANSFORM_OVERLAY_MODE_RECT);
    const bool next_enabled = settings.enabled != 0u;
    const bool next_rect_mode =
        settings.mode ==
        static_cast<std::uint32_t>(ENGINE_TRANSFORM_OVERLAY_MODE_RECT);

    if (m_rectTransformDragState.active &&
        (!next_enabled ||
         !next_rect_mode ||
         transform_target_is_cel(settings) !=
             m_rectTransformDragState.cel_target ||
         settings.active_composition_id !=
             m_rectTransformDragState.composition_id ||
         settings.active_layer_id !=
             m_rectTransformDragState.layer_id)) {
        if (!cancelRectTransformDrag(context)) {
            return false;
        }
    }
    if (m_gizmoTransformDragState.active &&
        (!next_enabled || next_rect_mode ||
         settings.mode != m_settings.mode ||
         transform_target_is_cel(settings) !=
             m_gizmoTransformDragState.cel_target ||
         settings.active_composition_id !=
             m_gizmoTransformDragState.composition_id ||
         settings.active_layer_id !=
             m_gizmoTransformDragState.layer_id)) {
        if (!cancelGizmoTransformDrag(context)) {
            return false;
        }
    }
    if (current_enabled && !current_rect_mode && !next_enabled) {
        m_gizmoTransformDragState = GizmoTransformDragState{};
    }
    if (next_enabled) {
        context.renderer->m_brushInput.clearBrushPreview(context.renderer->m_viewportOverlay);
    }
    m_settings = settings;
    context.renderer->m_viewportOverlay.setTransformOverlaySettings(settings);
    context.requestOverlayRender();
    return true;
}

bool TransformOverlayController::routePointerEvent(
    TransformOverlayContext& context,
    const EnginePointerEvent& event)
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
            context.projectDocument(),
            context.projectDocument().active_composition_id);
        if (!composition ||
            composition->width == 0u ||
            composition->height == 0u) {
            return true;
        }
        const int output_width = context.outputWidth();
        const int output_height = context.outputHeight();
        const double comp_x = std::clamp(
            static_cast<double>(event.x),
            0.0,
            static_cast<double>(composition->width) - 1.0);
        const double comp_y = std::clamp(
            static_cast<double>(event.y),
            0.0,
            static_cast<double>(composition->height) - 1.0);
        if (!context.cameraController().mapCompositionToOutput(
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
        context.renderer->m_viewportOverlay.submitPointerEvent(event, output_x, output_y);
    if (!handleTransformOverlayInteraction(context, interaction)) {
        return false;
    }
    bool request_overlay_render = interaction.needs_overlay_render;
    const auto phase = static_cast<EnginePointerEventType>(event.phase);
    const bool rect_mode =
        m_settings.mode ==
        static_cast<std::uint32_t>(ENGINE_TRANSFORM_OVERLAY_MODE_RECT);
    if (!rect_mode && m_settings.enabled != 0u) {
        const bool primary_down = (event.buttons & kPrimaryButtonMask) != 0u;
        if (phase == ENGINE_POINTER_DOWN ||
            phase == ENGINE_POINTER_UP ||
            phase == ENGINE_POINTER_CANCEL) {
            request_overlay_render = true;
        } else if ((phase == ENGINE_POINTER_MOVE ||
                    phase == ENGINE_POINTER_HOVER) &&
                   (m_gizmoTransformDragState.active || primary_down)) {
            request_overlay_render = true;
        }
    }
    if (static_cast<EnginePointerEventType>(event.phase) == ENGINE_POINTER_CANCEL &&
        m_settings.enabled != 0u &&
        m_settings.mode !=
            static_cast<std::uint32_t>(ENGINE_TRANSFORM_OVERLAY_MODE_RECT)) {
        if (!cancelGizmoTransformDrag(context)) {
            return false;
        }
    }
    if (request_overlay_render) {
        context.requestOverlayRender();
    }
    return true;
}
bool TransformOverlayController::handleTransformOverlayInteraction(
    TransformOverlayContext& context,

    const TransformOverlayRectInteraction& interaction)
{
    if (!interaction.valid ||
        m_settings.enabled == 0u ||
        m_settings.mode !=
            static_cast<std::uint32_t>(ENGINE_TRANSFORM_OVERLAY_MODE_RECT)) {
        return true;
    }

    if (interaction.drag_canceled) {
        return cancelRectTransformDrag(context);
    }
    if (interaction.drag_began) {
        return beginRectTransformDrag(context, interaction);
    }
    if (m_rectTransformDragState.active) {
        if (interaction.drag_ended) {
            return endRectTransformDrag();
        }
        return updateRectTransformDrag(context, interaction);
    }
    return true;
}

bool TransformOverlayController::beginRectTransformDrag(
    TransformOverlayContext& context,

    const TransformOverlayRectInteraction& interaction)
{
    if (interaction.target == TransformOverlayRectTarget::None) {
        return true;
    }

    Composition* composition = nullptr;
    Layer* layer = nullptr;
    DrawingId drawing_id = kInvalidDrawingId;
    LayerTransform active_transform = {};
    std::uint32_t source_width = 0u;
    std::uint32_t source_height = 0u;
    RasterIntRect source_bounds{0, 0, 0, 0};
    if (!resolveActiveTransformLayer(context,
            &composition,
            &layer,
            &drawing_id,
            &active_transform,
            &source_width,
            &source_height,
            &source_bounds)) {
        return true;
    }

    float composition_x = 0.0f;
    float composition_y = 0.0f;
    if (!mapOutputPointToComposition(context,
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
            m_settings.target_kind ==
                    static_cast<std::uint32_t>(ENGINE_TRANSFORM_OVERLAY_TARGET_CEL)
                ? &active_transform
                : nullptr,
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
    m_rectTransformDragState.drawing_id = drawing_id;
    m_rectTransformDragState.cel_target = transform_target_is_cel(m_settings);
    m_rectTransformDragState.source_width = source_width;
    m_rectTransformDragState.source_height = source_height;
    m_rectTransformDragState.source_bounds = source_bounds;
    m_rectTransformDragState.target = interaction.target;
    m_rectTransformDragState.start_transform = active_transform;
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

    return updateRectTransformDrag(context, interaction);
}

bool TransformOverlayController::updateRectTransformDrag(
    TransformOverlayContext& context,

    const TransformOverlayRectInteraction& interaction)
{
    if (!m_rectTransformDragState.active) {
        return true;
    }

    Composition* composition = find_composition_by_id(
        context.projectDocument(),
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
    if (!mapOutputPointToComposition(context,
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
    const bool snap_enabled = m_settings.snap_enabled != 0u;

    switch (m_rectTransformDragState.target) {
        case TransformOverlayRectTarget::MoveRegion: {
            next.position[0] =
                start.position[0] +
                (composition_x - m_rectTransformDragState.start_composition_x);
            next.position[1] =
                start.position[1] +
                (composition_y - m_rectTransformDragState.start_composition_y);
            if (snap_enabled) {
                snapRectMoveToCompositionBounds(context,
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
                    m_rectTransformDragState.cel_target
                        ? &m_rectTransformDragState.start_transform
                        : nullptr,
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
            if (m_settings.pivot_compensation_enabled != 0u) {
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
                snapTransformPointToCompositionBounds(context,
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
            bool next_scale_x_valid = false;
            bool next_scale_y_valid = false;
            if (std::abs(denominator_x) > kScaleEpsilon) {
                next_scale_x = projected_x / denominator_x;
                next_scale_x_valid = std::isfinite(next_scale_x);
            }
            if (std::abs(denominator_y) > kScaleEpsilon) {
                next_scale_y = projected_y / denominator_y;
                next_scale_y_valid = std::isfinite(next_scale_y);
            }
            if (maintain_aspect_ratio_enabled(m_settings)) {
                const float uniform_factor = choose_uniform_scale_factor(
                    start.scale[0],
                    start.scale[1],
                    next_scale_x,
                    next_scale_y,
                    next_scale_x_valid,
                    next_scale_y_valid);
                next_scale_x = start.scale[0] * uniform_factor;
                next_scale_y = start.scale[1] * uniform_factor;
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

    if (!applyResolvedTransform(context,
            *composition,
            *layer,
            m_rectTransformDragState.drawing_id,
            m_rectTransformDragState.cel_target,
            next)) {
        return false;
    }
    return true;
}

bool TransformOverlayController::endRectTransformDrag()
{
    m_rectTransformDragState = RectTransformDragState{};
    return true;
}

bool TransformOverlayController::cancelRectTransformDrag(TransformOverlayContext& context)
{
    if (!m_rectTransformDragState.active) {
        return true;
    }
    Composition* composition = find_composition_by_id(
        context.projectDocument(),
        m_rectTransformDragState.composition_id);
    Layer* layer = composition
        ? find_layer_by_id(*composition, m_rectTransformDragState.layer_id)
        : nullptr;
    if (composition && layer) {
        if (!applyResolvedTransform(context,*composition,
                *layer,
                m_rectTransformDragState.drawing_id,
                m_rectTransformDragState.cel_target,
                m_rectTransformDragState.start_transform)) {
            return false;
        }
    }
    m_rectTransformDragState = RectTransformDragState{};
    return true;
}

bool TransformOverlayController::handleTransformGizmoInteraction(
    TransformOverlayContext& context,

    const TransformOverlayGizmoInteraction& interaction)
{
    if (!interaction.valid ||
        m_settings.enabled == 0u ||
        m_settings.mode ==
            static_cast<std::uint32_t>(ENGINE_TRANSFORM_OVERLAY_MODE_RECT)) {
        return true;
    }

    if (interaction.drag_began) {
        if (!beginGizmoTransformDrag(context)) {
            return false;
        }
    }
    if (m_gizmoTransformDragState.active &&
        (interaction.dragging || interaction.drag_ended)) {
        if (!updateGizmoTransformDrag(context, interaction)) {
            return false;
        }
    }
    if (interaction.drag_ended) {
        return endGizmoTransformDrag();
    }
    return true;
}

bool TransformOverlayController::beginGizmoTransformDrag(TransformOverlayContext& context)
{
    Composition* composition = nullptr;
    Layer* layer = nullptr;
    DrawingId drawing_id = kInvalidDrawingId;
    LayerTransform active_transform = {};
    std::uint32_t source_width = 0u;
    std::uint32_t source_height = 0u;
    if (!resolveActiveTransformLayer(context,
            &composition,
            &layer,
            &drawing_id,
            &active_transform,
            &source_width,
            &source_height)) {
        return true;
    }

    m_gizmoTransformDragState = GizmoTransformDragState{};
    m_gizmoTransformDragState.active = true;
    m_gizmoTransformDragState.composition_id = composition->id;
    m_gizmoTransformDragState.layer_id = layer->id;
    m_gizmoTransformDragState.drawing_id = drawing_id;
    m_gizmoTransformDragState.cel_target = transform_target_is_cel(m_settings);
    m_gizmoTransformDragState.source_width = source_width;
    m_gizmoTransformDragState.source_height = source_height;
    m_gizmoTransformDragState.start_transform = active_transform;
    return true;
}

bool TransformOverlayController::updateGizmoTransformDrag(
    TransformOverlayContext& context,

    const TransformOverlayGizmoInteraction& interaction)
{
    if (!m_gizmoTransformDragState.active) {
        return true;
    }

    Composition* composition = find_composition_by_id(
        context.projectDocument(),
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
    if (!buildCompositionOutputMatrix(context,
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

    const LayerTransform& reference = m_gizmoTransformDragState.start_transform;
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
    if (m_settings.mode ==
            static_cast<std::uint32_t>(ENGINE_TRANSFORM_OVERLAY_MODE_SCALE) &&
        maintain_aspect_ratio_enabled(m_settings)) {
        const float uniform_factor = choose_uniform_scale_factor(
            reference.scale[0],
            reference.scale[1],
            next.scale[0],
            next.scale[1],
            true,
            true);
        next.scale[0] = reference.scale[0] * uniform_factor;
        next.scale[1] = reference.scale[1] * uniform_factor;
    }
    if (!applyResolvedTransform(context,
            *composition,
            *layer,
            m_gizmoTransformDragState.drawing_id,
            m_gizmoTransformDragState.cel_target,
            next)) {
        return false;
    }
    return true;
}

bool TransformOverlayController::endGizmoTransformDrag()
{
    m_gizmoTransformDragState = GizmoTransformDragState{};
    return true;
}

bool TransformOverlayController::cancelGizmoTransformDrag(TransformOverlayContext& context)
{
    if (!m_gizmoTransformDragState.active) {
        return true;
    }
    Composition* composition = find_composition_by_id(
        context.projectDocument(),
        m_gizmoTransformDragState.composition_id);
    Layer* layer = composition
        ? find_layer_by_id(*composition, m_gizmoTransformDragState.layer_id)
        : nullptr;
    if (composition && layer) {
        if (!applyResolvedTransform(context,*composition,
                *layer,
                m_gizmoTransformDragState.drawing_id,
                m_gizmoTransformDragState.cel_target,
                m_gizmoTransformDragState.start_transform)) {
            return false;
        }
    }
    m_gizmoTransformDragState = GizmoTransformDragState{};
    return true;
}

bool TransformOverlayController::buildCompositionOutputMatrix(
    const TransformOverlayContext& context,

    const Composition& composition,
    glm::mat3* out_composition_to_output,
    glm::mat3* out_output_to_composition) const
{
    if (!out_composition_to_output || !out_output_to_composition ||
        composition.width == 0u || composition.height == 0u) {
        return false;
    }

    const int output_width = context.outputWidth();
    const int output_height = context.outputHeight();
    if (output_width <= 0 || output_height <= 0) {
        return false;
    }

    float origin_x = 0.0f;
    float origin_y = 0.0f;
    float x1_x = 0.0f;
    float x1_y = 0.0f;
    float y1_x = 0.0f;
    float y1_y = 0.0f;
    if (!context.cameraController().mapCompositionToOutput(
            0.0,
            0.0,
            composition.width,
            composition.height,
            output_width,
            output_height,
            &origin_x,
            &origin_y) ||
        !context.cameraController().mapCompositionToOutput(
            1.0,
            0.0,
            composition.width,
            composition.height,
            output_width,
            output_height,
            &x1_x,
            &x1_y) ||
        !context.cameraController().mapCompositionToOutput(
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

bool TransformOverlayController::mapOutputPointToComposition(
    const TransformOverlayContext& context,

    float output_x,
    float output_y,
    bool clamp_to_bounds,
    float* out_composition_x,
    float* out_composition_y) const
{
    if (!out_composition_x || !out_composition_y) {
        return false;
    }
    const int output_width = context.outputWidth();
    const int output_height = context.outputHeight();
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
    if (!context.cameraController().mapOutputPointerToComposition(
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

bool TransformOverlayController::snapTransformPointToCompositionBounds(
    const TransformOverlayContext& context,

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
    if (!buildCompositionOutputMatrix(context,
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

bool TransformOverlayController::snapRectMoveToCompositionBounds(
    const TransformOverlayContext& context,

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
            nullptr,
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
    if (!buildCompositionOutputMatrix(context,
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

bool TransformOverlayController::resolveRectHandleLocalPoint(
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

bool TransformOverlayController::resolveActiveTransformLayer(
    TransformOverlayContext& context,

    Composition** out_composition,
    Layer** out_layer,
    DrawingId* out_drawing_id,
    LayerTransform* out_transform,
    std::uint32_t* out_source_width,
    std::uint32_t* out_source_height,
    RasterIntRect* out_source_bounds)
{
    if (!out_composition || !out_layer || !out_drawing_id || !out_transform ||
        !out_source_width || !out_source_height) {
        return false;
    }
    *out_composition = nullptr;
    *out_layer = nullptr;
    *out_drawing_id = kInvalidDrawingId;
    *out_transform = LayerTransform{};
    *out_source_width = 0u;
    *out_source_height = 0u;
    if (out_source_bounds) {
        *out_source_bounds = RasterIntRect{0, 0, 0, 0};
    }

    const std::uint32_t target_composition_id =
        m_settings.active_composition_id != 0u
            ? m_settings.active_composition_id
            : context.projectDocument().active_composition_id;
    Composition* composition = find_composition_by_id(
        context.projectDocument(),
        target_composition_id);
    if (!composition) {
        return false;
    }

    const std::uint32_t target_layer_id =
        m_settings.active_layer_id != 0u
            ? m_settings.active_layer_id
            : composition->active_layer_id;
    if (target_layer_id == 0u) {
        return false;
    }
    Layer* layer = find_layer_by_id(*composition, target_layer_id);
    if (!layer || layer->locked || !layer->visible) {
        return false;
    }

    DrawingId drawing_id = kInvalidDrawingId;
    LayerTransform active_transform = layer->transform;
    std::uint32_t source_width = 0u;
    std::uint32_t source_height = 0u;
    if (const RasterLayer* raster = raster_content(*layer)) {
        source_width = raster->width;
        source_height = raster->height;
        if (transform_target_is_cel(m_settings)) {
            if (!resolve_raster_drawing_for_frame(
                    *raster,
                    composition->active_frame,
                    &drawing_id) ||
                drawing_id == kInvalidDrawingId ||
                !AnimationAPP::get_raster_cel_transform(
                    context.projectDocument(),
                    composition->id,
                    layer->id,
                    drawing_id,
                    &active_transform)) {
                return false;
            }
        }
    } else if (const MediaLayerContent* media = media_content(*layer)) {
        if (transform_target_is_cel(m_settings)) {
            return false;
        }
        source_width = media->width;
        source_height = media->height;
    } else if (const CompositionLayerContent* content = composition_content(*layer)) {
        if (transform_target_is_cel(m_settings)) {
            return false;
        }
        const Composition* source = find_composition_by_id(
            context.projectDocument(),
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
        if (!resolveTransformOverlaySourceBounds(context,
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
    *out_drawing_id = drawing_id;
    *out_transform = active_transform;
    *out_source_width = source_width;
    *out_source_height = source_height;
    return true;
}

bool TransformOverlayController::buildLayerToCompositionMatrixForSource(
    const Layer& layer,
    const Composition& composition,
    std::uint32_t source_width,
    std::uint32_t source_height,
    const LayerTransform* source_transform,
    glm::mat3* out_matrix)
{
    return build_source_to_composition_matrix(
        layer,
        composition,
        composition.active_frame,
        source_width,
        source_height,
        source_transform,
        out_matrix);
}

bool TransformOverlayController::decomposeLayerToCompositionMatrix(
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

bool TransformOverlayController::applyResolvedTransform(
    TransformOverlayContext& context,
    Composition& composition,
    Layer& layer,
    DrawingId drawing_id,
    bool cel_target,
    const LayerTransform& transform)
{
    const std::uint64_t before_revision = composition.render_revision;
    const bool applied = cel_target
        ? AnimationAPP::set_raster_cel_transform(
            context.projectDocument(),
            composition.id,
            layer.id,
            drawing_id,
            transform)
        : AnimationAPP::set_layer_properties(
            context.projectDocument(),
            composition.id,
            layer.id,
            transform,
            layer.opacity);
    if (!applied) {
        return false;
    }
    if (composition.render_revision != before_revision) {
        context.requestCompositionRender();
    }
    return true;
}
bool TransformOverlayController::renderOverlayFrame(TransformOverlayContext& context)
{
    if (!context.outputValid()) {
        return false;
    }

    const bool overlay_enabled = m_settings.enabled != 0u;

    BrushTipPreview brush_preview;
    if (!overlay_enabled) {
        RendererBrushInputDeps brush_input_deps = context.renderer->makeBrushInputDeps();
        if (context.renderer->m_brushInput.buildActiveBrushTipPreview(brush_input_deps, &brush_preview)) {
            context.renderer->m_viewportOverlay.setBrushTipPreview(brush_preview);
        } else {
            context.renderer->m_viewportOverlay.clearBrushTipPreview();
        }
    } else {
        context.renderer->m_viewportOverlay.clearBrushTipPreview();
    }

    TransformOverlayRectGeometry rect_geometry = {};
    rect_geometry.visible = false;
    rect_geometry.handle_size_px = 10.0f;
    TransformOverlayGizmoGeometry gizmo_geometry = {};
    gizmo_geometry.visible = false;

    const bool overlay_rect_mode =
        m_settings.mode ==
        static_cast<std::uint32_t>(ENGINE_TRANSFORM_OVERLAY_MODE_RECT);
    if (overlay_enabled) {
        Composition* active_composition = nullptr;
        Layer* active_layer = nullptr;
        DrawingId active_drawing_id = kInvalidDrawingId;
        LayerTransform active_transform = {};
        std::uint32_t source_width = 0u;
        std::uint32_t source_height = 0u;
        RasterIntRect source_bounds{0, 0, 0, 0};
        if (resolveActiveTransformLayer(context,
                &active_composition,
                &active_layer,
                &active_drawing_id,
                &active_transform,
                &source_width,
                &source_height,
                &source_bounds)) {
            glm::mat3 layer_to_composition(1.0f);
            if (buildLayerToCompositionMatrixForSource(
                    *active_layer,
                    *active_composition,
                    source_width,
                    source_height,
                    transform_target_is_cel(m_settings) ? &active_transform : nullptr,
                    &layer_to_composition)) {
                glm::mat3 composition_to_output(1.0f);
                glm::mat3 output_to_composition(1.0f);
                if (buildCompositionOutputMatrix(context,
                        *active_composition,
                        &composition_to_output,
                        &output_to_composition)) {
                    const auto map_point = [&](const glm::vec3& composition_point,
                                               float* out_x,
                                               float* out_y) -> bool {
                        const glm::vec3 output_point =
                            composition_to_output * composition_point;
                        if (!std::isfinite(output_point.x) ||
                            !std::isfinite(output_point.y)) {
                            return false;
                        }
                        *out_x = output_point.x;
                        *out_y = output_point.y;
                        return true;
                    };

                    {
                        const float min_x =
                            static_cast<float>(source_bounds.x);
                        const float min_y =
                            static_cast<float>(source_bounds.y);
                        const float max_x =
                            static_cast<float>(source_bounds.x + source_bounds.width);
                        const float max_y =
                            static_cast<float>(source_bounds.y + source_bounds.height);

                        const glm::vec3 top_left =
                            layer_to_composition * glm::vec3(min_x, min_y, 1.0f);
                        const glm::vec3 top_right =
                            layer_to_composition * glm::vec3(max_x, min_y, 1.0f);
                        const glm::vec3 bottom_right =
                            layer_to_composition * glm::vec3(max_x, max_y, 1.0f);
                        const glm::vec3 bottom_left =
                            layer_to_composition * glm::vec3(min_x, max_y, 1.0f);
                        const glm::vec3 pivot =
                            layer_to_composition *
                            glm::vec3(
                                active_transform.anchor[0],
                                active_transform.anchor[1],
                                1.0f);
                        const glm::vec3 center =
                            layer_to_composition *
                            glm::vec3(
                                0.5f * (min_x + max_x),
                                0.5f * (min_y + max_y),
                                1.0f);
                        float output_x = 0.0f;
                        float output_y = 0.0f;
                        if (map_point(top_left, &output_x, &output_y)) {
                            rect_geometry.corners_xy[0] = output_x;
                            rect_geometry.corners_xy[1] = output_y;
                            if (map_point(top_right, &output_x, &output_y)) {
                                rect_geometry.corners_xy[2] = output_x;
                                rect_geometry.corners_xy[3] = output_y;
                                if (map_point(bottom_right, &output_x, &output_y)) {
                                    rect_geometry.corners_xy[4] = output_x;
                                    rect_geometry.corners_xy[5] = output_y;
                                    if (map_point(bottom_left, &output_x, &output_y)) {
                                        rect_geometry.corners_xy[6] = output_x;
                                        rect_geometry.corners_xy[7] = output_y;
                                        if (map_point(pivot, &output_x, &output_y)) {
                                            rect_geometry.pivot_x = output_x;
                                            rect_geometry.pivot_y = output_y;
                                            if (map_point(center, &output_x, &output_y)) {
                                                rect_geometry.center_x = output_x;
                                                rect_geometry.center_y = output_y;
                                                rect_geometry.visible = true;
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                    if (!overlay_rect_mode) {
                        const glm::mat3 layer_to_output =
                            composition_to_output * layer_to_composition;
                        const glm::vec3 pivot_to_output =
                            layer_to_output *
                            glm::vec3(
                                active_transform.anchor[0],
                                active_transform.anchor[1],
                                1.0f);
                        gizmo_geometry.visible = true;
                        gizmo_geometry.model = {
                            layer_to_output[0][0], layer_to_output[0][1], 0.0f, 0.0f,
                            layer_to_output[1][0], layer_to_output[1][1], 0.0f, 0.0f,
                            0.0f,                 0.0f,                 1.0f, 0.0f,
                            pivot_to_output.x,     pivot_to_output.y,     0.0f, 1.0f,
                        };
                        const float output_width =
                            static_cast<float>(context.outputWidth());
                        const float output_height =
                            static_cast<float>(context.outputHeight());
                        if (output_width > 0.0f && output_height > 0.0f) {
                            gizmo_geometry.projection = {
                                2.0f / output_width, 0.0f, 0.0f, 0.0f,
                                0.0f, -2.0f / output_height, 0.0f, 0.0f,
                                0.0f, 0.0f, -1.0f, 0.0f,
                                -1.0f, 1.0f, 0.0f, 1.0f,
                            };
                        }
                        gizmo_geometry.local_space =
                            m_settings.space ==
                                static_cast<std::uint32_t>(
                                    ENGINE_TRANSFORM_OVERLAY_SPACE_LOCAL);
                        gizmo_geometry.snap_enabled =
                            m_settings.snap_enabled != 0u;
                        gizmo_geometry.translate_snap =
                            std::max(0.0f, m_settings.translate_snap);
                        gizmo_geometry.rotate_snap_degrees =
                            std::max(0.0f, m_settings.rotate_snap_degrees);
                        gizmo_geometry.scale_snap =
                            std::max(0.0f, m_settings.scale_snap);
                    }
                }
            }
        }
    }
    context.renderer->m_viewportOverlay.setTransformRectGeometry(rect_geometry);
    context.renderer->m_viewportOverlay.setTransformGizmoGeometry(gizmo_geometry);
    context.renderer->m_viewportOverlay.render(context.renderer->m_presentation.outputFramebuffer(), nullptr);
    const TransformOverlayGizmoInteraction gizmo_interaction =
        context.renderer->m_viewportOverlay.consumeTransformGizmoInteraction();
    if (!handleTransformGizmoInteraction(context, gizmo_interaction)) {
        return false;
    }
    return true;
}
bool TransformOverlayController::resolveTransformOverlaySourceBounds(
    TransformOverlayContext& context,

    const Composition& composition,
    const Layer& layer,
    std::uint32_t source_width,
    std::uint32_t source_height,
    RasterIntRect* out_source_bounds)
{
    if (!out_source_bounds || source_width == 0u || source_height == 0u) {
        return false;
    }

    const RasterIntRect source_bounds = {
        0,
        0,
        static_cast<int>(source_width),
        static_cast<int>(source_height),
    };
    *out_source_bounds = source_bounds;
    if (m_settings.bounds_policy !=
        static_cast<std::uint32_t>(ENGINE_TRANSFORM_OVERLAY_BOUNDS_CONTENT)) {
        return true;
    }

    TransformContentBoundsCacheKey key = {};
    key.layer_identity = reinterpret_cast<std::uintptr_t>(&layer);
    key.composition_id = composition.id;
    key.layer_id = layer.id;
    key.source_width = source_width;
    key.source_height = source_height;
    key.source_frame_units = composition.active_frame.to_frame_units();
    key.layer_content_revision = layer.content_revision;
    key.layer_effect_revision = layer.effect_stack.revision;
    key.layer_mask_revision = layer.mask_stack_revision;
    const auto cache_resolved_bounds = [&](const RasterIntRect& bounds,
                                           bool has_content_pixels) {
        m_transformContentBoundsCache.valid = true;
        m_transformContentBoundsCache.key = key;
        m_transformContentBoundsCache.bounds = bounds;
        m_transformContentBoundsCache.has_content_pixels = has_content_pixels;
    };

    const Framebuffer* source_framebuffer = nullptr;
    if (const RasterLayer* raster = raster_content(layer)) {
        DrawingId drawing_id = kInvalidDrawingId;
        if (!resolve_raster_drawing_for_frame(
                *raster,
                composition.active_frame,
                &drawing_id) ||
            drawing_id == kInvalidDrawingId) {
            return true;
        }
        const RasterLayerRuntimeState* source_state =
            context.renderer->m_projectSession.rasterLayerRuntimes().findByDrawingId(drawing_id);
        if (!source_state) {
            return true;
        }
        key.source_kind = kTransformBoundsSourceRaster;
        key.source_id = drawing_id;
        key.source_revision =
            source_state->tiled_runtime
                ? source_state->tiled_runtime->revision()
                : 0u;
        if (m_transformContentBoundsCache.valid &&
            m_transformContentBoundsCache.key.layer_identity ==
                key.layer_identity &&
            m_transformContentBoundsCache.key.composition_id ==
                key.composition_id &&
            m_transformContentBoundsCache.key.layer_id ==
                key.layer_id &&
            m_transformContentBoundsCache.key.source_width ==
                key.source_width &&
            m_transformContentBoundsCache.key.source_height ==
                key.source_height &&
            m_transformContentBoundsCache.key.source_kind ==
                key.source_kind &&
            m_transformContentBoundsCache.key.source_id ==
                key.source_id &&
            m_transformContentBoundsCache.key.source_frame_units ==
                key.source_frame_units &&
            m_transformContentBoundsCache.key.source_revision ==
                key.source_revision &&
            m_transformContentBoundsCache.key.layer_content_revision ==
                key.layer_content_revision &&
            m_transformContentBoundsCache.key.layer_effect_revision ==
                key.layer_effect_revision &&
            m_transformContentBoundsCache.key.layer_mask_revision ==
                key.layer_mask_revision) {
            *out_source_bounds = m_transformContentBoundsCache.bounds;
            return true;
        }
        source_framebuffer = context.renderer->m_thumbnailRenderer.renderRasterPayloadSource(
            *source_state,
            &context.renderer->m_layerCompositePass);
    } else if (const CompositionLayerContent* content = composition_content(layer)) {
        const Composition* source = find_composition_by_id(
            context.projectDocument(),
            content->source_composition_id);
        if (!source || source->width == 0u || source->height == 0u) {
            return true;
        }
        const std::int64_t source_frame_units =
            std::clamp<std::int64_t>(
                composition.active_frame.to_frame_units(),
                0,
                std::max<std::int64_t>(
                    0,
                    static_cast<std::int64_t>(source->duration_frames) *
                            static_cast<std::int64_t>(
                                FrameTime::kSubframeResolution) -
                        1));
        const FrameTime source_frame =
            FrameTime::from_frame_units(source_frame_units);

        key.source_kind = kTransformBoundsSourceComposition;
        key.source_id = source->id;
        key.source_frame_units = source_frame.to_frame_units();
        key.source_revision = source->render_revision;
        if (m_transformContentBoundsCache.valid &&
            m_transformContentBoundsCache.key.layer_identity ==
                key.layer_identity &&
            m_transformContentBoundsCache.key.composition_id ==
                key.composition_id &&
            m_transformContentBoundsCache.key.layer_id ==
                key.layer_id &&
            m_transformContentBoundsCache.key.source_width ==
                key.source_width &&
            m_transformContentBoundsCache.key.source_height ==
                key.source_height &&
            m_transformContentBoundsCache.key.source_kind ==
                key.source_kind &&
            m_transformContentBoundsCache.key.source_id ==
                key.source_id &&
            m_transformContentBoundsCache.key.source_frame_units ==
                key.source_frame_units &&
            m_transformContentBoundsCache.key.source_revision ==
                key.source_revision &&
            m_transformContentBoundsCache.key.layer_content_revision ==
                key.layer_content_revision &&
            m_transformContentBoundsCache.key.layer_effect_revision ==
                key.layer_effect_revision &&
            m_transformContentBoundsCache.key.layer_mask_revision ==
                key.layer_mask_revision) {
            *out_source_bounds = m_transformContentBoundsCache.bounds;
            return true;
        }
        const RasterLayerRuntimeLookup lookup =
            context.renderer->m_projectSession.rasterLayerRuntimes().lookup();
        if (!context.compositionRenderer().renderComposition(
                context.projectDocument(),
                source->id,
                source_frame,
                lookup)) {
            cache_resolved_bounds(source_bounds, false);
            return true;
        }
        source_framebuffer = context.compositionRenderer().currentOutput();
    } else {
        return true;
    }

    if (!source_framebuffer ||
        !source_framebuffer->isValid()) {
        ENGINE_LOG(
            "TransformOverlayController::resolveTransformOverlaySourceBounds - source framebuffer unavailable for layer %u; using source bounds fallback",
            layer.id);
        cache_resolved_bounds(source_bounds, false);
        return true;
    }

    AlphaBoundsRect content_bounds;
    if (!m_transformBoundsReducer.findAlphaBounds(*source_framebuffer, &content_bounds)) {
        ENGINE_LOG(
            "TransformOverlayController::resolveTransformOverlaySourceBounds - alpha bounds reduction failed for layer %u; using source bounds fallback",
            layer.id);
        cache_resolved_bounds(source_bounds, false);
        return true;
    }

    RasterIntRect resolved_bounds = source_bounds;
    if (content_bounds.has_pixels) {
        const int min_x = std::clamp(content_bounds.min_x, 0, source_bounds.width);
        const int max_x = std::clamp(content_bounds.max_x_exclusive, 0, source_bounds.width);
        const int gl_min_y = std::clamp(content_bounds.min_y, 0, source_bounds.height);
        const int gl_max_y =
            std::clamp(content_bounds.max_y_exclusive, 0, source_bounds.height);
        const int min_y = source_bounds.height - gl_max_y;
        const int max_y = source_bounds.height - gl_min_y;
        resolved_bounds.x = min_x;
        resolved_bounds.y = min_y;
        resolved_bounds.width = std::max(1, max_x - min_x);
        resolved_bounds.height = std::max(1, max_y - min_y);
    } else {
        ENGINE_LOG(
            "TransformOverlayController::resolveTransformOverlaySourceBounds - empty alpha content for layer %u; using source bounds fallback",
            layer.id);
    }

    cache_resolved_bounds(resolved_bounds, content_bounds.has_pixels);
    *out_source_bounds = resolved_bounds;
    return true;
}

} // namespace AnimationAPP
