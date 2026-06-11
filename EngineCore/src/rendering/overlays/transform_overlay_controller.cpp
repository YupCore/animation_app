#include "rendering/overlays/transform_overlay_controller.h"

#include "common/log.h"
#include "common/time.h"
#include "rendering/composition/composition_renderer.h"
#include "rendering/renderer.h"
#include "rendering/overlays/viewport_overlay.h"
#include "rendering/presentation/thumbnail_renderer.h"
#include "rendering/raster/raster_layer_runtime.h"
#include "rendering/renderer_brush_input.h"
#include "rendering/visual_transform.h"
#include "rendering/viewport_camera_controller.h"
#include "rendering/render_debug.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <vector>

namespace AnimationAPP {

namespace {

constexpr std::uint32_t kPrimaryButtonMask = 1u;

bool transform_target_is_source_instance(
    const EngineTransformOverlaySettings& settings) {
    return settings.target_kind ==
        static_cast<std::uint32_t>(ENGINE_TRANSFORM_TARGET_SOURCE_INSTANCE);
}

bool maintain_aspect_ratio_enabled(const EngineTransformOverlaySettings& settings) {
    return settings.maintain_aspect_ratio_enabled != 0u;
}

TransformTargetKind overlay_target_kind(
    const EngineTransformOverlaySettings& settings) {
    return transform_target_is_source_instance(settings)
        ? TransformTargetKind::SourceInstance
        : TransformTargetKind::Layer;
}

RasterIntRect interaction_local_rect(
    const LayerRenderTransform& render_transform,
    bool source_instance_target) {
    return source_instance_target
        ? resolved_geometry_visible_rect(render_transform.source_geometry)
        : render_transform.source_geometry.full_local_rect;
}

enum class ViewportPickScope : std::uint8_t {
    Frame = 0u,
    Artwork = 1u,
};

void clear_pick_result(EngineViewportTransformPickResult* out_result) {
    if (!out_result) {
        return;
    }
    *out_result = engine_viewport_transform_pick_result_defaults_v1();
}

bool local_rect_contains_point(
    const RasterIntRect& rect,
    const glm::vec3& local_point) {
    if (!std::isfinite(local_point.x) ||
        !std::isfinite(local_point.y) ||
        rect.width <= 0 ||
        rect.height <= 0) {
        return false;
    }
    const float min_x = static_cast<float>(rect.x);
    const float min_y = static_cast<float>(rect.y);
    const float max_x = static_cast<float>(rect.x + rect.width);
    const float max_y = static_cast<float>(rect.y + rect.height);
    return local_point.x >= min_x &&
        local_point.x <= max_x &&
        local_point.y >= min_y &&
        local_point.y <= max_y;
}

bool build_frame_only_layer_render_transform(
    const Composition& composition,
    const Layer& layer,
    FrameTime frame,
    LayerRenderTransform* out_render_transform) {
    if (!out_render_transform ||
        composition.width == 0u ||
        composition.height == 0u) {
        return false;
    }
    return build_layer_render_transform(
        composition,
        layer,
        frame,
        TransformTargetKind::Layer,
        0u,
        make_full_source_geometry(
            composition.width,
            composition.height,
            layer.content_revision),
        out_render_transform);
}

void apply_probe_target_transform(
    Layer* probe_layer,
    bool source_instance_target,
    DrawingId drawing_id,
    const LayerTransform& transform) {
    if (!probe_layer) {
        return;
    }
    if (!source_instance_target) {
        probe_layer->transform = transform;
        return;
    }

    const std::uint64_t source_instance_id =
        visual_transform_source_instance_id_from_drawing(drawing_id);
    probe_layer->source_instance_transforms[source_instance_id] = transform;
}

bool build_probe_render_transform(
    const Composition& composition,
    const Layer& layer,
    FrameTime frame,
    DrawingId drawing_id,
    bool source_instance_target,
    const LayerTransform& transform,
    const ResolvedSourceGeometry& source_geometry,
    LayerRenderTransform* out_render_transform) {
    if (!out_render_transform) {
        return false;
    }
    Layer probe_layer = layer;
    apply_probe_target_transform(
        &probe_layer,
        source_instance_target,
        drawing_id,
        transform);
    return build_layer_render_transform(
        composition,
        probe_layer,
        frame,
        source_instance_target
            ? TransformTargetKind::SourceInstance
            : TransformTargetKind::Layer,
        source_instance_target
            ? visual_transform_source_instance_id_from_drawing(drawing_id)
            : 0u,
        source_geometry,
        out_render_transform);
}

bool overlay_rects_differ(
    const std::array<float, 8>& first,
    const std::array<float, 8>& second) {
    constexpr float kCornerEpsilon = 0.01f;
    for (std::size_t index = 0; index < first.size(); ++index) {
        if (std::abs(first[index] - second[index]) > kCornerEpsilon) {
            return true;
        }
    }
    return false;
}

bool update_visible_source_geometry_for_target(
    TransformOverlayContext& context,
    const Composition& composition,
    const Layer& layer,
    DrawingId drawing_id,
    LayerRenderTransform* render_transform);

bool map_composition_point_to_output(
    const glm::mat3& composition_to_output,
    const glm::vec2& composition_point,
    float* out_x,
    float* out_y) {
    if (!out_x || !out_y) {
        return false;
    }
    const glm::vec3 output_point =
        composition_to_output *
        glm::vec3(composition_point.x, composition_point.y, 1.0f);
    if (!std::isfinite(output_point.x) ||
        !std::isfinite(output_point.y)) {
        return false;
    }
    *out_x = output_point.x;
    *out_y = output_point.y;
    return true;
}

bool write_visual_rect_geometry(
    const glm::mat3& composition_to_output,
    const VisualRect& visual_rect,
    std::array<float, 8>* out_corners_xy,
    float* out_center_x,
    float* out_center_y) {
    if (!out_corners_xy || !out_center_x || !out_center_y) {
        return false;
    }

    float output_x = 0.0f;
    float output_y = 0.0f;
    if (!map_composition_point_to_output(
            composition_to_output,
            visual_rect.top_left,
            &output_x,
            &output_y)) {
        return false;
    }
    (*out_corners_xy)[0] = output_x;
    (*out_corners_xy)[1] = output_y;
    if (!map_composition_point_to_output(
            composition_to_output,
            visual_rect.top_right,
            &output_x,
            &output_y)) {
        return false;
    }
    (*out_corners_xy)[2] = output_x;
    (*out_corners_xy)[3] = output_y;
    if (!map_composition_point_to_output(
            composition_to_output,
            visual_rect.bottom_right,
            &output_x,
            &output_y)) {
        return false;
    }
    (*out_corners_xy)[4] = output_x;
    (*out_corners_xy)[5] = output_y;
    if (!map_composition_point_to_output(
            composition_to_output,
            visual_rect.bottom_left,
            &output_x,
            &output_y)) {
        return false;
    }
    (*out_corners_xy)[6] = output_x;
    (*out_corners_xy)[7] = output_y;
    if (!map_composition_point_to_output(
            composition_to_output,
            visual_rect.center,
            &output_x,
            &output_y)) {
        return false;
    }
    *out_center_x = output_x;
    *out_center_y = output_y;
    return true;
}

bool build_transform_overlay_rect_geometry(
    TransformOverlayContext& context,
    const Composition& composition,
    const Layer& layer,
    DrawingId drawing_id,
    const LayerRenderTransform& render_transform,
    bool source_instance_target,
    const glm::mat3& composition_to_output,
    TransformOverlayRectGeometry* out_geometry) {
    if (!out_geometry) {
        return false;
    }

    *out_geometry = TransformOverlayRectGeometry{};
    out_geometry->handle_size_px = 10.0f;

    const RasterIntRect local_rect =
        interaction_local_rect(render_transform, source_instance_target);
    VisualRect visual_rect;
    if (!build_visual_rect(
            render_transform.local_to_composition,
            local_rect,
            &visual_rect)) {
        return false;
    }

    const glm::vec3 pivot_composition =
        render_transform.local_to_composition *
        glm::vec3(
            render_transform.authored_transform.anchor[0],
            render_transform.authored_transform.anchor[1],
            1.0f);
    float pivot_output_x = 0.0f;
    float pivot_output_y = 0.0f;
    if (!write_visual_rect_geometry(
            composition_to_output,
            visual_rect,
            &out_geometry->corners_xy,
            &out_geometry->center_x,
            &out_geometry->center_y) ||
        !map_composition_point_to_output(
            composition_to_output,
            glm::vec2(pivot_composition.x, pivot_composition.y),
            &pivot_output_x,
            &pivot_output_y)) {
        return false;
    }

    out_geometry->pivot_x = pivot_output_x;
    out_geometry->pivot_y = pivot_output_y;
    out_geometry->visible = true;
    out_geometry->pivot_visible = !source_instance_target;

    if (const RasterLayer* raster = raster_content(layer);
        raster != nullptr &&
        drawing_id != kInvalidDrawingId) {
        const bool secondary_source_instance_target = !source_instance_target;
        const std::uint64_t secondary_source_instance_id =
            secondary_source_instance_target
            ? visual_transform_source_instance_id_from_drawing(drawing_id)
            : 0u;
        LayerRenderTransform secondary_render_transform;
        if (build_layer_render_transform(
                composition,
                layer,
                composition.active_frame,
                secondary_source_instance_target
                    ? TransformTargetKind::SourceInstance
                    : TransformTargetKind::Layer,
                secondary_source_instance_id,
                make_full_source_geometry(
                    raster->width,
                    raster->height,
                    layer.content_revision),
                &secondary_render_transform) &&
            update_visible_source_geometry_for_target(
                context,
                composition,
                layer,
                drawing_id,
                &secondary_render_transform)) {
            const RasterIntRect secondary_local_rect =
                interaction_local_rect(
                    secondary_render_transform,
                    secondary_source_instance_target);
            VisualRect secondary_visual_rect;
            if (build_visual_rect(
                    secondary_render_transform.local_to_composition,
                    secondary_local_rect,
                    &secondary_visual_rect)) {
                float secondary_center_x = 0.0f;
                float secondary_center_y = 0.0f;
                if (write_visual_rect_geometry(
                        composition_to_output,
                        secondary_visual_rect,
                        &out_geometry->secondary_corners_xy,
                        &secondary_center_x,
                        &secondary_center_y) &&
                    overlay_rects_differ(
                        out_geometry->corners_xy,
                        out_geometry->secondary_corners_xy)) {
                    out_geometry->secondary_visible = true;
                }
            }
        }
    }

    return true;
}

bool update_visible_source_geometry_for_target(
    TransformOverlayContext& context,
    const Composition& composition,
    const Layer& layer,
    DrawingId drawing_id,
    LayerRenderTransform* render_transform) {
    if (!render_transform) {
        return false;
    }

    const Framebuffer* source_framebuffer = nullptr;
    std::uint64_t source_revision = render_transform->source_geometry.source_revision;

    if (const RasterLayer* raster = raster_content(layer)) {
        DrawingId visible_drawing_id = drawing_id;
        if (visible_drawing_id == kInvalidDrawingId &&
            !resolve_raster_drawing_for_frame(
                *raster,
                composition.active_frame,
                &visible_drawing_id)) {
            return true;
        }
        if (visible_drawing_id == kInvalidDrawingId) {
            return true;
        }
        const RasterLayerRuntimeState* source_state =
            context.rasterLayerRuntimes().findByDrawingId(visible_drawing_id);
        if (!source_state) {
            return true;
        }
        source_framebuffer = context.thumbnailRenderer().renderRasterPayloadSource(
            *source_state,
            &context.layerCompositePass());
        if (source_state->tiled_runtime &&
            source_state->tiled_runtime->isInitialized()) {
            source_revision = source_state->tiled_runtime->revision();
        }
    } else if (const MediaLayerContent* media = media_content(layer)) {
        MediaLayerSourceResult source_result;
        MediaSourceResolver& media_source_resolver =
            context.compositionRenderer().mediaSourceResolver();
        if (!media_source_resolver.resolveLayer(
                composition,
                layer,
                composition.active_frame,
                &source_result) ||
            source_result.status != MediaLayerRuntimeStatus::Ready ||
            !media_source_resolver.resolveCurrentFramebuffer(
                source_result,
                0u,
                &source_framebuffer)) {
            return true;
        }
        source_revision = source_result.sample_source_revision != 0u
            ? source_result.sample_source_revision
            : media->source_revision;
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
        const RasterLayerRuntimeLookup lookup =
            context.rasterLayerRuntimes().lookup();
        if (!context.compositionRenderer().renderComposition(
                context.projectDocument(),
                source->id,
                source_frame,
                lookup)) {
            return true;
        }
        source_framebuffer = context.compositionRenderer().currentOutput();
        source_revision = source->render_revision;
    }

    if (!source_framebuffer || !source_framebuffer->isValid()) {
        return true;
    }

    *render_transform = render_transform_for_source_framebuffer(
        *render_transform,
        *source_framebuffer);
    return context.thumbnailRenderer().updateVisibleSourceGeometry(
        source_revision,
        *source_framebuffer,
        &render_transform->source_geometry);
}

bool build_transform_render_transform_for_scope(
    TransformOverlayContext& context,
    const Composition& composition,
    const Layer& layer,
    ViewportPickScope scope,
    DrawingId* out_drawing_id,
    LayerRenderTransform* out_render_transform) {
    if (!out_drawing_id || !out_render_transform) {
        return false;
    }
    *out_drawing_id = kInvalidDrawingId;
    *out_render_transform = LayerRenderTransform{};

    if (const RasterLayer* raster = raster_content(layer)) {
        DrawingId drawing_id = kInvalidDrawingId;
        if (!resolve_raster_drawing_for_frame(
                *raster,
                composition.active_frame,
                &drawing_id)) {
            drawing_id = kInvalidDrawingId;
        }
        *out_drawing_id = drawing_id;
        if (scope == ViewportPickScope::Artwork &&
            drawing_id == kInvalidDrawingId) {
            return false;
        }
        if (!build_raster_layer_render_transform(
                composition,
                layer,
                composition.active_frame,
                scope == ViewportPickScope::Artwork
                    ? drawing_id
                    : kInvalidDrawingId,
                out_render_transform)) {
            return false;
        }
    } else if (const MediaLayerContent* media = media_content(layer)) {
        if (scope != ViewportPickScope::Frame ||
            !build_media_layer_render_transform(
                composition,
                layer,
                composition.active_frame,
                *media,
                out_render_transform)) {
            return false;
        }
    } else if (const CompositionLayerContent* content = composition_content(layer)) {
        if (scope != ViewportPickScope::Frame) {
            return false;
        }
        const Composition* source = find_composition_by_id(
            context.projectDocument(),
            content->source_composition_id);
        if (!source ||
            !build_composition_layer_render_transform(
                composition,
                layer,
                *source,
                composition.active_frame,
                out_render_transform)) {
            return false;
        }
    } else if (scope != ViewportPickScope::Frame ||
               !build_frame_only_layer_render_transform(
                   composition,
                   layer,
                   composition.active_frame,
                   out_render_transform)) {
        return false;
    }

    return update_visible_source_geometry_for_target(
        context,
        composition,
        layer,
        *out_drawing_id,
        out_render_transform);
}

void write_pick_result(
    const Composition& composition,
    const Layer& layer,
    ViewportPickScope scope,
    DrawingId drawing_id,
    EngineViewportTransformPickResult* out_result) {
    if (!out_result) {
        return;
    }
    *out_result = engine_viewport_transform_pick_result_defaults_v1();
    out_result->hit = 1u;
    out_result->composition_id = composition.id;
    out_result->layer_id = layer.id;
    out_result->layer_kind = static_cast<std::uint32_t>(layer.kind);
    out_result->scope = scope == ViewportPickScope::Artwork
        ? static_cast<std::uint32_t>(ENGINE_VIEWPORT_TRANSFORM_PICK_SCOPE_ARTWORK)
        : static_cast<std::uint32_t>(ENGINE_VIEWPORT_TRANSFORM_PICK_SCOPE_FRAME);
    out_result->target_kind = scope == ViewportPickScope::Artwork
        ? static_cast<std::uint32_t>(ENGINE_TRANSFORM_TARGET_SOURCE_INSTANCE)
        : static_cast<std::uint32_t>(ENGINE_TRANSFORM_TARGET_LAYER);
    out_result->source_instance_id = scope == ViewportPickScope::Artwork
        ? visual_transform_source_instance_id_from_drawing(drawing_id)
        : 0u;
    out_result->drawing_id = scope == ViewportPickScope::Artwork
        ? drawing_id
        : 0u;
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
         transform_target_is_source_instance(settings) !=
             m_rectTransformDragState.source_instance_target ||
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
         transform_target_is_source_instance(settings) !=
             m_gizmoTransformDragState.source_instance_target ||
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

    if (m_settings.enabled != 0u &&
        !renderOverlayFrame(context)) {
        return false;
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

bool TransformOverlayController::pickTransformTarget(
    TransformOverlayContext& context,
    std::uint32_t coordinate_space,
    float x,
    float y,
    EngineViewportTransformPickResult* out_result)
{
    clear_pick_result(out_result);
    if (!out_result) {
        return false;
    }

    Composition* composition = find_composition_by_id(
        context.projectDocument(),
        context.projectDocument().active_composition_id);
    if (!composition ||
        composition->width == 0u ||
        composition->height == 0u) {
        return true;
    }

    float composition_x = x;
    float composition_y = y;
    if (coordinate_space ==
        static_cast<std::uint32_t>(ENGINE_POINTER_SPACE_ENGINE_OUTPUT_PIXELS)) {
        if (!mapOutputPointToComposition(
                context,
                x,
                y,
                false,
                &composition_x,
                &composition_y)) {
            return true;
        }
    } else if (coordinate_space !=
               static_cast<std::uint32_t>(ENGINE_POINTER_SPACE_CANVAS_DOCUMENT_PIXELS)) {
        return true;
    }
    if (!std::isfinite(composition_x) || !std::isfinite(composition_y)) {
        return true;
    }

    float output_x = x;
    float output_y = y;
    bool output_point_available =
        coordinate_space ==
        static_cast<std::uint32_t>(ENGINE_POINTER_SPACE_ENGINE_OUTPUT_PIXELS);
    if (!output_point_available &&
        context.outputWidth() > 0 &&
        context.outputHeight() > 0 &&
        context.cameraController().mapCompositionToOutput(
            composition_x,
            composition_y,
            composition->width,
            composition->height,
            context.outputWidth(),
            context.outputHeight(),
            &output_x,
            &output_y)) {
        output_point_available = true;
    }

    const bool overlay_rect_mode =
        m_settings.enabled != 0u &&
        m_settings.mode ==
            static_cast<std::uint32_t>(ENGINE_TRANSFORM_OVERLAY_MODE_RECT);
    if (overlay_rect_mode && output_point_available) {
        Composition* active_composition = nullptr;
        Layer* active_layer = nullptr;
        DrawingId active_drawing_id = kInvalidDrawingId;
        LayerRenderTransform active_render_transform;
        if (resolveActiveTransformLayer(
                context,
                &active_composition,
                &active_layer,
                &active_drawing_id,
                &active_render_transform)) {
            glm::mat3 composition_to_output(1.0f);
            glm::mat3 output_to_composition(1.0f);
            if (context.cameraController().buildCompositionOutputTransform(
                    active_composition->width,
                    active_composition->height,
                    context.outputWidth(),
                    context.outputHeight(),
                    &composition_to_output,
                    &output_to_composition)) {
                TransformOverlayRectGeometry rect_geometry;
                const bool source_instance_target =
                    transform_target_is_source_instance(m_settings);
                if (build_transform_overlay_rect_geometry(
                        context,
                        *active_composition,
                        *active_layer,
                        active_drawing_id,
                        active_render_transform,
                        source_instance_target,
                        composition_to_output,
                        &rect_geometry)) {
                    bool secondary_hit = false;
                    const TransformOverlayRectTarget rect_hit =
                        AnimationAPP::hit_test_transform_overlay_rect(
                        rect_geometry,
                        output_x,
                        output_y,
                        true,
                        &secondary_hit);
                    if (rect_hit != TransformOverlayRectTarget::None) {
                        const ViewportPickScope scope = secondary_hit
                            ? (source_instance_target
                                   ? ViewportPickScope::Frame
                                   : ViewportPickScope::Artwork)
                            : (source_instance_target
                                   ? ViewportPickScope::Artwork
                                   : ViewportPickScope::Frame);
                        if (scope != ViewportPickScope::Artwork ||
                            active_drawing_id != kInvalidDrawingId) {
                            write_pick_result(
                                *active_composition,
                                *active_layer,
                                scope,
                                active_drawing_id,
                                out_result);
                            return true;
                        }
                    }
                }
            }
        }
    }

    for (auto it = composition->layers.rbegin();
         it != composition->layers.rend();
         ++it) {
        Layer& layer = *it;
        if (!layer.visible ||
            layer.locked ||
            !layer.frame_range.contains(composition->active_frame)) {
            continue;
        }

        const auto try_scope = [&](ViewportPickScope scope) -> bool {
            DrawingId drawing_id = kInvalidDrawingId;
            LayerRenderTransform render_transform;
            if (!build_transform_render_transform_for_scope(
                    context,
                    *composition,
                    layer,
                    scope,
                    &drawing_id,
                    &render_transform)) {
                return false;
            }
            const glm::vec3 local_point =
                render_transform.composition_to_local *
                glm::vec3(composition_x, composition_y, 1.0f);
            if (!local_rect_contains_point(
                    interaction_local_rect(
                        render_transform,
                        scope == ViewportPickScope::Artwork),
                    local_point)) {
                return false;
            }
            write_pick_result(
                *composition,
                layer,
                scope,
                drawing_id,
                out_result);
            return true;
        };

        if (layer.kind == LayerKind::Raster) {
            if (try_scope(ViewportPickScope::Artwork) ||
                try_scope(ViewportPickScope::Frame)) {
                return true;
            }
            continue;
        }

        if (try_scope(ViewportPickScope::Frame)) {
            return true;
        }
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
    LayerRenderTransform render_transform;
    if (!resolveActiveTransformLayer(context,
            &composition,
            &layer,
            &drawing_id,
            &render_transform)) {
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

    const glm::vec3 local_pointer =
        render_transform.composition_to_local *
        glm::vec3(composition_x, composition_y, 1.0f);
    if (!std::isfinite(local_pointer.x) || !std::isfinite(local_pointer.y)) {
        return true;
    }

    const bool source_instance_target =
        transform_target_is_source_instance(m_settings);
    if (source_instance_target &&
        interaction.target == TransformOverlayRectTarget::Pivot) {
        return true;
    }

    const LayerTransform& active_transform = render_transform.authored_transform;
    const RasterIntRect local_rect =
        interaction_local_rect(render_transform, source_instance_target);

    m_rectTransformDragState = RectTransformDragState{};
    m_rectTransformDragState.active = true;
    m_rectTransformDragState.composition_id = composition->id;
    m_rectTransformDragState.layer_id = layer->id;
    m_rectTransformDragState.drawing_id = drawing_id;
    m_rectTransformDragState.source_instance_target = source_instance_target;
    m_rectTransformDragState.render_transform = render_transform;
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
                local_rect,
                &handle_local_x,
                &handle_local_y) ||
            !resolveRectHandleLocalPoint(
                static_cast<TransformOverlayRectTarget>(
                    static_cast<std::uint8_t>(TransformOverlayRectTarget::Handle0) +
                    opposite_index),
                local_rect,
                &fixed_local_x,
                &fixed_local_y)) {
            m_rectTransformDragState = RectTransformDragState{};
            return true;
        }
        m_rectTransformDragState.dragged_local_x = handle_local_x;
        m_rectTransformDragState.dragged_local_y = handle_local_y;
        m_rectTransformDragState.fixed_local_x = fixed_local_x;
        m_rectTransformDragState.fixed_local_y = fixed_local_y;

        const glm::vec3 fixed_composition =
            render_transform.local_to_composition *
            glm::vec3(fixed_local_x, fixed_local_y, 1.0f);
        if (!std::isfinite(fixed_composition.x) ||
            !std::isfinite(fixed_composition.y)) {
            m_rectTransformDragState = RectTransformDragState{};
            return true;
        }
        m_rectTransformDragState.fixed_composition_x = fixed_composition.x;
        m_rectTransformDragState.fixed_composition_y = fixed_composition.y;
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
    const float source_width = static_cast<float>(resolved_geometry_full_width(
        m_rectTransformDragState.render_transform.source_geometry));
    const float source_height = static_cast<float>(resolved_geometry_full_height(
        m_rectTransformDragState.render_transform.source_geometry));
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
                    *layer,
                    next,
                    &next);
            }
            break;
        }
        case TransformOverlayRectTarget::Pivot: {
            const glm::vec3 local_pointer =
                m_rectTransformDragState.render_transform.composition_to_local *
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
            m_rectTransformDragState.source_instance_target,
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
                m_rectTransformDragState.source_instance_target,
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
    LayerRenderTransform render_transform;
    if (!resolveActiveTransformLayer(context,
            &composition,
            &layer,
            &drawing_id,
            &render_transform)) {
        return true;
    }

    m_gizmoTransformDragState = GizmoTransformDragState{};
    m_gizmoTransformDragState.active = true;
    m_gizmoTransformDragState.composition_id = composition->id;
    m_gizmoTransformDragState.layer_id = layer->id;
    m_gizmoTransformDragState.drawing_id = drawing_id;
    m_gizmoTransformDragState.source_instance_target =
        transform_target_is_source_instance(m_settings);
    m_gizmoTransformDragState.render_transform = render_transform;
    m_gizmoTransformDragState.start_transform =
        render_transform.authored_transform;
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
    if (!context.cameraController().buildCompositionOutputTransform(
            composition->width,
            composition->height,
            context.outputWidth(),
            context.outputHeight(),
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
    if (!decompose_visual_transform_matrix(
            layer_to_composition,
            reference,
            *composition,
            resolved_geometry_full_width(
                m_gizmoTransformDragState.render_transform.source_geometry),
            resolved_geometry_full_height(
                m_gizmoTransformDragState.render_transform.source_geometry),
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
            m_gizmoTransformDragState.source_instance_target,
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
                m_gizmoTransformDragState.source_instance_target,
                m_gizmoTransformDragState.start_transform)) {
            return false;
        }
    }
    m_gizmoTransformDragState = GizmoTransformDragState{};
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
    if (!context.cameraController().buildCompositionOutputTransform(
            composition.width,
            composition.height,
            context.outputWidth(),
            context.outputHeight(),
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
    const Layer& layer,
    const LayerTransform& transform,
    LayerTransform* in_out_transform) const
{
    const RasterIntRect local_rect = interaction_local_rect(
        m_rectTransformDragState.render_transform,
        m_rectTransformDragState.source_instance_target);
    if (!in_out_transform ||
        local_rect.width <= 0 ||
        local_rect.height <= 0) {
        return false;
    }

    LayerRenderTransform probe_render_transform;
    if (!build_probe_render_transform(
            composition,
            layer,
            composition.active_frame,
            m_rectTransformDragState.drawing_id,
            m_rectTransformDragState.source_instance_target,
            transform,
            m_rectTransformDragState.render_transform.source_geometry,
            &probe_render_transform)) {
        return false;
    }

    VisualRect visual_rect;
    if (!build_visual_rect(
            probe_render_transform.local_to_composition,
            local_rect,
            &visual_rect)) {
        return false;
    }

    const float bounds_min_x = std::min(
        std::min(visual_rect.top_left.x, visual_rect.top_right.x),
        std::min(visual_rect.bottom_right.x, visual_rect.bottom_left.x));
    const float bounds_max_x = std::max(
        std::max(visual_rect.top_left.x, visual_rect.top_right.x),
        std::max(visual_rect.bottom_right.x, visual_rect.bottom_left.x));
    const float bounds_min_y = std::min(
        std::min(visual_rect.top_left.y, visual_rect.top_right.y),
        std::min(visual_rect.bottom_right.y, visual_rect.bottom_left.y));
    const float bounds_max_y = std::max(
        std::max(visual_rect.top_left.y, visual_rect.top_right.y),
        std::max(visual_rect.bottom_right.y, visual_rect.bottom_left.y));

    glm::mat3 composition_to_output(1.0f);
    glm::mat3 output_to_composition(1.0f);
    if (!context.cameraController().buildCompositionOutputTransform(
            composition.width,
            composition.height,
            context.outputWidth(),
            context.outputHeight(),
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
    LayerRenderTransform* out_render_transform)
{
    if (!out_composition || !out_layer || !out_drawing_id ||
        !out_render_transform) {
        return false;
    }
    *out_composition = nullptr;
    *out_layer = nullptr;
    *out_drawing_id = kInvalidDrawingId;
    *out_render_transform = LayerRenderTransform{};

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
    if (!layer ||
        layer->locked ||
        !layer->visible ||
        !layer->frame_range.contains(composition->active_frame)) {
        return false;
    }

    const bool source_instance_target =
        transform_target_is_source_instance(m_settings);
    DrawingId drawing_id = kInvalidDrawingId;
    LayerRenderTransform render_transform;
    if (!build_transform_render_transform_for_scope(
            context,
            *composition,
            *layer,
            source_instance_target
                ? ViewportPickScope::Artwork
                : ViewportPickScope::Frame,
            &drawing_id,
            &render_transform)) {
        return false;
    }

    *out_composition = composition;
    *out_layer = layer;
    *out_drawing_id = drawing_id;
    *out_render_transform = render_transform;
    return true;
}

bool TransformOverlayController::applyResolvedTransform(
    TransformOverlayContext& context,
    Composition& composition,
    Layer& layer,
    DrawingId drawing_id,
    bool source_instance_target,
    const LayerTransform& transform)
{
    const std::uint64_t before_revision = composition.render_revision;
    const bool applied = source_instance_target
        ? AnimationAPP::set_layer_source_instance_transform(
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
        LayerRenderTransform render_transform;
        if (resolveActiveTransformLayer(context,
                &active_composition,
                &active_layer,
                &active_drawing_id,
                &render_transform)) {
            glm::mat3 composition_to_output(1.0f);
            glm::mat3 output_to_composition(1.0f);
            if (context.cameraController().buildCompositionOutputTransform(
                    active_composition->width,
                    active_composition->height,
                    context.outputWidth(),
                    context.outputHeight(),
                    &composition_to_output,
                    &output_to_composition)) {
                const bool source_instance_target =
                    transform_target_is_source_instance(m_settings);
                build_transform_overlay_rect_geometry(
                    context,
                    *active_composition,
                    *active_layer,
                    active_drawing_id,
                    render_transform,
                    source_instance_target,
                    composition_to_output,
                    &rect_geometry);
                if (!overlay_rect_mode) {
                    const glm::mat3 local_to_output =
                        composition_to_output *
                        render_transform.local_to_composition;
                    const glm::vec3 pivot_to_output =
                        local_to_output *
                        glm::vec3(
                            render_transform.authored_transform.anchor[0],
                            render_transform.authored_transform.anchor[1],
                            1.0f);
                    gizmo_geometry.visible = true;
                    gizmo_geometry.pivot_visible = !source_instance_target;
                    gizmo_geometry.model = {
                        local_to_output[0][0], local_to_output[0][1], 0.0f, 0.0f,
                        local_to_output[1][0], local_to_output[1][1], 0.0f, 0.0f,
                        0.0f,                 0.0f,                 1.0f, 0.0f,
                        pivot_to_output.x,    pivot_to_output.y,    0.0f, 1.0f,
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
                        source_instance_target ||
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

} // namespace AnimationAPP
