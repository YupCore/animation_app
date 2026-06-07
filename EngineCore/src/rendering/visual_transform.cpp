#include "rendering/visual_transform.h"

#include "gpu/framebuffer.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace AnimationAPP {

bool visual_transform_target_is_source_instance(TransformTargetKind target_kind) {
    return target_kind == TransformTargetKind::SourceInstance;
}

std::uint64_t visual_transform_source_instance_id_from_drawing(DrawingId drawing_id) {
    return drawing_id == kInvalidDrawingId
        ? 0u
        : static_cast<std::uint64_t>(drawing_id);
}

ResolvedSourceGeometry make_full_source_geometry(
    std::uint32_t source_width,
    std::uint32_t source_height,
    std::uint64_t source_revision) {
    ResolvedSourceGeometry source_geometry;
    source_geometry.full_local_rect = RasterIntRect{
        0,
        0,
        static_cast<int>(source_width),
        static_cast<int>(source_height),
    };
    source_geometry.visible_local_rect = source_geometry.full_local_rect;
    source_geometry.sample_local_rect = source_geometry.full_local_rect;
    source_geometry.texture_width = source_width;
    source_geometry.texture_height = source_height;
    source_geometry.source_revision = source_revision;
    source_geometry.has_visible_content = true;
    return source_geometry;
}

const LayerSourceTransformOverride* find_layer_source_transform_override_entry(
    const Layer& layer,
    std::uint64_t source_instance_id) {
    if (source_instance_id == 0u) {
        return nullptr;
    }
    for (const LayerSourceTransformOverride& entry :
         layer.source_transform_overrides) {
        if (entry.source_instance_id == source_instance_id) {
            return &entry;
        }
    }
    return nullptr;
}

SourceTransform resolve_source_transform_override(
    const Layer& layer,
    std::uint64_t source_instance_id) {
    if (const LayerSourceTransformOverride* override_entry =
            find_layer_source_transform_override_entry(layer, source_instance_id)) {
        return override_entry->transform;
    }
    return SourceTransform{};
}

glm::vec2 resolved_source_transform_pivot(
    const ResolvedSourceGeometry& source_geometry) {
    const RasterIntRect pivot_rect =
        source_geometry.visible_local_rect.width > 0 &&
            source_geometry.visible_local_rect.height > 0
        ? source_geometry.visible_local_rect
        : source_geometry.full_local_rect;
    const float min_x = static_cast<float>(pivot_rect.x);
    const float min_y = static_cast<float>(pivot_rect.y);
    const float max_x = static_cast<float>(pivot_rect.x + pivot_rect.width);
    const float max_y = static_cast<float>(pivot_rect.y + pivot_rect.height);
    return glm::vec2((min_x + max_x) * 0.5f, (min_y + max_y) * 0.5f);
}

LayerTransform layer_transform_from_source_transform(
    const SourceTransform& transform,
    const ResolvedSourceGeometry& source_geometry) {
    LayerTransform resolved;
    resolved.position = transform.position;
    resolved.scale = transform.scale;
    resolved.rotation_radians = transform.rotation_radians;
    const glm::vec2 pivot = resolved_source_transform_pivot(source_geometry);
    resolved.anchor = {pivot.x, pivot.y};
    return resolved;
}

bool resolve_authored_transform_for_target(
    const Layer& layer,
    TransformTargetKind target_kind,
    std::uint64_t source_instance_id,
    LayerTransform* out_transform) {
    if (!out_transform) {
        return false;
    }
    *out_transform = layer.transform;
    if (!visual_transform_target_is_source_instance(target_kind)) {
        return true;
    }
    *out_transform = LayerTransform{};
    return true;
}

bool build_visual_local_matrix(
    const LayerTransform& transform,
    std::uint32_t parent_width,
    std::uint32_t parent_height,
    std::uint32_t source_width,
    std::uint32_t source_height,
    glm::mat3* out_matrix) {
    if (!out_matrix || parent_width == 0u || parent_height == 0u ||
        source_width == 0u || source_height == 0u) {
        return false;
    }

    glm::mat3 translation_to_position(1.0f);
    translation_to_position[2][0] = transform.position[0];
    translation_to_position[2][1] = transform.position[1];

    glm::mat3 translation_to_center(1.0f);
    translation_to_center[2][0] =
        (static_cast<float>(parent_width) - static_cast<float>(source_width)) * 0.5f;
    translation_to_center[2][1] =
        (static_cast<float>(parent_height) - static_cast<float>(source_height)) * 0.5f;

    glm::mat3 translation_to_anchor(1.0f);
    translation_to_anchor[2][0] = transform.anchor[0];
    translation_to_anchor[2][1] = transform.anchor[1];

    const float c = std::cos(transform.rotation_radians);
    const float s = std::sin(transform.rotation_radians);
    glm::mat3 rotation(1.0f);
    rotation[0][0] = c;
    rotation[1][0] = -s;
    rotation[0][1] = s;
    rotation[1][1] = c;

    glm::mat3 scale(1.0f);
    scale[0][0] = transform.scale[0];
    scale[1][1] = transform.scale[1];

    glm::mat3 translation_from_anchor(1.0f);
    translation_from_anchor[2][0] = -transform.anchor[0];
    translation_from_anchor[2][1] = -transform.anchor[1];

    const glm::mat3 local_to_parent =
        translation_to_center *
        translation_to_position *
        translation_to_anchor *
        rotation *
        scale *
        translation_from_anchor;
    const float determinant = glm::determinant(local_to_parent);
    if (std::abs(determinant) <= std::numeric_limits<float>::epsilon()) {
        return false;
    }

    *out_matrix = local_to_parent;
    return true;
}

bool build_visual_transform_matrices(
    const Composition& composition,
    const LayerTransform& transform,
    std::uint32_t source_width,
    std::uint32_t source_height,
    glm::mat3* out_local_to_composition,
    glm::mat3* out_composition_to_local) {
    if (!out_local_to_composition || !out_composition_to_local ||
        composition.width == 0u || composition.height == 0u) {
        return false;
    }
    glm::mat3 local_to_composition(1.0f);
    if (!build_visual_local_matrix(
            transform,
            composition.width,
            composition.height,
            source_width,
            source_height,
            &local_to_composition)) {
        return false;
    }
    *out_local_to_composition = local_to_composition;
    *out_composition_to_local = glm::inverse(local_to_composition);
    return true;
}

bool build_nested_visual_transform_matrices(
    const Composition& composition,
    const LayerTransform& parent_transform,
    std::uint32_t parent_width,
    std::uint32_t parent_height,
    const LayerTransform* local_transform,
    std::uint32_t source_width,
    std::uint32_t source_height,
    glm::mat3* out_local_to_composition,
    glm::mat3* out_composition_to_local) {
    if (!out_local_to_composition ||
        !out_composition_to_local ||
        source_width == 0u ||
        source_height == 0u) {
        return false;
    }
    if (!local_transform) {
        return build_visual_transform_matrices(
            composition,
            parent_transform,
            source_width,
            source_height,
            out_local_to_composition,
            out_composition_to_local);
    }

    glm::mat3 parent_to_composition(1.0f);
    glm::mat3 composition_to_parent(1.0f);
    if (!build_visual_transform_matrices(
            composition,
            parent_transform,
            parent_width,
            parent_height,
            &parent_to_composition,
            &composition_to_parent)) {
        return false;
    }
    glm::mat3 local_to_parent(1.0f);
    if (!build_visual_local_matrix(
            *local_transform,
            parent_width,
            parent_height,
            source_width,
            source_height,
            &local_to_parent)) {
        return false;
    }
    *out_local_to_composition = parent_to_composition * local_to_parent;
    *out_composition_to_local = glm::inverse(*out_local_to_composition);
    return true;
}

bool build_resolved_visual_transform(
    const Composition& composition,
    const Layer& layer,
    TransformTargetKind target_kind,
    std::uint64_t source_instance_id,
    const LayerTransform& authored_transform,
    float opacity,
    const ResolvedSourceGeometry& source_geometry,
    ResolvedVisualTransform* out_transform) {
    if (!out_transform ||
        source_geometry.full_local_rect.width <= 0 ||
        source_geometry.full_local_rect.height <= 0) {
        return false;
    }

    glm::mat3 local_to_composition(1.0f);
    glm::mat3 composition_to_local(1.0f);
    if (!build_visual_transform_matrices(
            composition,
            authored_transform,
            static_cast<std::uint32_t>(source_geometry.full_local_rect.width),
            static_cast<std::uint32_t>(source_geometry.full_local_rect.height),
            &local_to_composition,
            &composition_to_local)) {
        return false;
    }

    ResolvedVisualTransform resolved;
    resolved.composition_id = composition.id;
    resolved.layer_id = layer.id;
    resolved.target_kind = target_kind;
    resolved.source_instance_id = source_instance_id;
    resolved.authored_transform = authored_transform;
    resolved.local_to_composition = local_to_composition;
    resolved.composition_to_local = composition_to_local;
    resolved.opacity = opacity;
    resolved.source_geometry = source_geometry;
    *out_transform = resolved;
    return true;
}

bool build_layer_render_transform(
    const Composition& composition,
    const Layer& layer,
    FrameTime frame,
    TransformTargetKind target_kind,
    std::uint64_t source_instance_id,
    const ResolvedSourceGeometry& source_geometry,
    LayerRenderTransform* out_transform) {
    if (!out_transform ||
        source_geometry.full_local_rect.width <= 0 ||
        source_geometry.full_local_rect.height <= 0) {
        return false;
    }

    const EvaluatedLayerProperties properties =
        evaluate_layer_properties(layer, frame);
    LayerTransform authored_transform = properties.transform;

    glm::mat3 local_to_composition(1.0f);
    glm::mat3 composition_to_local(1.0f);
    const std::uint32_t source_width =
        resolved_geometry_full_width(source_geometry);
    const std::uint32_t source_height =
        resolved_geometry_full_height(source_geometry);
    if (visual_transform_target_is_source_instance(target_kind)) {
        const SourceTransform source_transform =
            resolve_source_transform_override(layer, source_instance_id);
        authored_transform = layer_transform_from_source_transform(
            source_transform,
            source_geometry);
        const RasterLayer* raster = raster_content(layer);
        const std::uint32_t parent_width = raster ? raster->width : source_width;
        const std::uint32_t parent_height = raster ? raster->height : source_height;
        glm::mat3 layer_to_composition(1.0f);
        glm::mat3 composition_to_layer(1.0f);
        if (!build_visual_transform_matrices(
                composition,
                properties.transform,
                parent_width,
                parent_height,
                &layer_to_composition,
                &composition_to_layer)) {
            return false;
        }
        glm::mat3 local_to_layer(1.0f);
        if (!build_visual_local_matrix(
                authored_transform,
                parent_width,
                parent_height,
                parent_width,
                parent_height,
                &local_to_layer)) {
            return false;
        }
        local_to_composition = layer_to_composition * local_to_layer;
        composition_to_local = glm::inverse(local_to_composition);
    } else if (!resolve_authored_transform_for_target(
                   layer,
                   target_kind,
                   source_instance_id,
                   &authored_transform)) {
        return false;
    } else if (!build_visual_transform_matrices(
                   composition,
                   authored_transform,
                   source_width,
                   source_height,
                   &local_to_composition,
                   &composition_to_local)) {
        return false;
    }

    ResolvedVisualTransform resolved_transform;
    resolved_transform.composition_id = composition.id;
    resolved_transform.layer_id = layer.id;
    resolved_transform.target_kind = target_kind;
    resolved_transform.source_instance_id = source_instance_id;
    resolved_transform.authored_transform = authored_transform;
    resolved_transform.local_to_composition = local_to_composition;
    resolved_transform.composition_to_local = composition_to_local;
    resolved_transform.opacity = std::clamp(properties.opacity, 0.0f, 1.0f);
    resolved_transform.source_geometry = source_geometry;
    if (std::abs(glm::determinant(local_to_composition)) <=
        std::numeric_limits<float>::epsilon()) {
        return false;
    }

    *out_transform = make_layer_render_transform(resolved_transform);
    return true;
}

bool build_raster_layer_render_transform(
    const Composition& composition,
    const Layer& layer,
    FrameTime frame,
    DrawingId drawing_id,
    LayerRenderTransform* out_transform) {
    if (!out_transform) {
        return false;
    }
    const RasterLayer* raster = raster_content(layer);
    if (!raster || raster->width == 0u || raster->height == 0u) {
        return false;
    }
    return build_layer_render_transform(
        composition,
        layer,
        frame,
        drawing_id == kInvalidDrawingId
            ? TransformTargetKind::Layer
            : TransformTargetKind::SourceInstance,
        visual_transform_source_instance_id_from_drawing(drawing_id),
        make_full_source_geometry(
            raster->width,
            raster->height,
            layer.content_revision),
        out_transform);
}

bool build_media_layer_render_transform(
    const Composition& composition,
    const Layer& layer,
    FrameTime frame,
    const MediaLayerContent& content,
    LayerRenderTransform* out_transform) {
    if (!out_transform || content.width == 0u || content.height == 0u) {
        return false;
    }
    return build_layer_render_transform(
        composition,
        layer,
        frame,
        TransformTargetKind::Layer,
        0u,
        make_full_source_geometry(
            content.width,
            content.height,
            content.source_revision),
        out_transform);
}

bool build_composition_layer_render_transform(
    const Composition& parent_composition,
    const Layer& layer,
    const Composition& source_composition,
    FrameTime frame,
    LayerRenderTransform* out_transform) {
    if (!out_transform ||
        layer.kind != LayerKind::Composition ||
        source_composition.width == 0u ||
        source_composition.height == 0u) {
        return false;
    }
    return build_layer_render_transform(
        parent_composition,
        layer,
        frame,
        TransformTargetKind::Layer,
        0u,
        make_full_source_geometry(
            source_composition.width,
            source_composition.height,
            source_composition.render_revision),
        out_transform);
}

LayerRenderTransform make_layer_render_transform(
    const ResolvedVisualTransform& resolved_transform) {
    LayerRenderTransform render_transform;
    render_transform.composition_id = resolved_transform.composition_id;
    render_transform.layer_id = resolved_transform.layer_id;
    render_transform.target_kind = resolved_transform.target_kind;
    render_transform.source_instance_id = resolved_transform.source_instance_id;
    render_transform.authored_transform = resolved_transform.authored_transform;
    render_transform.local_to_composition = resolved_transform.local_to_composition;
    render_transform.composition_to_local = resolved_transform.composition_to_local;
    render_transform.opacity = resolved_transform.opacity;
    render_transform.source_geometry = resolved_transform.source_geometry;
    return render_transform;
}

LayerRenderTransform render_transform_for_source_framebuffer(
    LayerRenderTransform render_transform,
    const Framebuffer& source_framebuffer) {
    render_transform.source_geometry.sample_local_rect =
        render_transform.source_geometry.full_local_rect;
    render_transform.source_geometry.texture_width =
        static_cast<std::uint32_t>(source_framebuffer.getWidth());
    render_transform.source_geometry.texture_height =
        static_cast<std::uint32_t>(source_framebuffer.getHeight());
    render_transform.source_geometry.clip_local_rect = RasterIntRect{0, 0, 0, 0};
    return render_transform;
}

std::uint32_t resolved_geometry_full_width(
    const ResolvedSourceGeometry& source_geometry) {
    return static_cast<std::uint32_t>(
        std::max(0, source_geometry.full_local_rect.width));
}

std::uint32_t resolved_geometry_full_height(
    const ResolvedSourceGeometry& source_geometry) {
    return static_cast<std::uint32_t>(
        std::max(0, source_geometry.full_local_rect.height));
}

RasterIntRect resolved_geometry_visible_rect(
    const ResolvedSourceGeometry& source_geometry) {
    if (source_geometry.visible_local_rect.width > 0 &&
        source_geometry.visible_local_rect.height > 0) {
        return source_geometry.visible_local_rect;
    }
    return source_geometry.full_local_rect;
}

RasterIntRect resolved_geometry_sample_rect(
    const ResolvedSourceGeometry& source_geometry) {
    if (source_geometry.sample_local_rect.width > 0 &&
        source_geometry.sample_local_rect.height > 0) {
        return source_geometry.sample_local_rect;
    }
    return source_geometry.full_local_rect;
}

std::uint32_t resolved_geometry_sample_width(
    const ResolvedSourceGeometry& source_geometry) {
    return static_cast<std::uint32_t>(
        std::max(0, resolved_geometry_sample_rect(source_geometry).width));
}

std::uint32_t resolved_geometry_sample_height(
    const ResolvedSourceGeometry& source_geometry) {
    return static_cast<std::uint32_t>(
        std::max(0, resolved_geometry_sample_rect(source_geometry).height));
}

std::uint32_t resolved_geometry_texture_width(
    const ResolvedSourceGeometry& source_geometry) {
    return source_geometry.texture_width == 0u
        ? resolved_geometry_sample_width(source_geometry)
        : source_geometry.texture_width;
}

std::uint32_t resolved_geometry_texture_height(
    const ResolvedSourceGeometry& source_geometry) {
    return source_geometry.texture_height == 0u
        ? resolved_geometry_sample_height(source_geometry)
        : source_geometry.texture_height;
}

bool decompose_visual_transform_matrix(
    const glm::mat3& local_to_composition,
    const LayerTransform& reference_transform,
    const Composition& composition,
    std::uint32_t source_width,
    std::uint32_t source_height,
    LayerTransform* out_transform) {
    if (!out_transform || source_width == 0u || source_height == 0u) {
        return false;
    }

    const glm::vec2 x_axis(
        local_to_composition[0][0],
        local_to_composition[0][1]);
    const glm::vec2 y_axis(
        local_to_composition[1][0],
        local_to_composition[1][1]);
    const glm::vec2 translation(
        local_to_composition[2][0],
        local_to_composition[2][1]);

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

bool build_visual_rect(
    const glm::mat3& local_to_composition,
    const RasterIntRect& local_rect,
    VisualRect* out_rect) {
    if (!out_rect || local_rect.width <= 0 || local_rect.height <= 0) {
        return false;
    }

    const float min_x = static_cast<float>(local_rect.x);
    const float min_y = static_cast<float>(local_rect.y);
    const float max_x = static_cast<float>(local_rect.x + local_rect.width);
    const float max_y = static_cast<float>(local_rect.y + local_rect.height);

    const glm::vec3 top_left =
        local_to_composition * glm::vec3(min_x, min_y, 1.0f);
    const glm::vec3 top_right =
        local_to_composition * glm::vec3(max_x, min_y, 1.0f);
    const glm::vec3 bottom_right =
        local_to_composition * glm::vec3(max_x, max_y, 1.0f);
    const glm::vec3 bottom_left =
        local_to_composition * glm::vec3(min_x, max_y, 1.0f);
    const glm::vec3 center =
        local_to_composition *
        glm::vec3(0.5f * (min_x + max_x), 0.5f * (min_y + max_y), 1.0f);

    if (!std::isfinite(top_left.x) ||
        !std::isfinite(top_left.y) ||
        !std::isfinite(top_right.x) ||
        !std::isfinite(top_right.y) ||
        !std::isfinite(bottom_right.x) ||
        !std::isfinite(bottom_right.y) ||
        !std::isfinite(bottom_left.x) ||
        !std::isfinite(bottom_left.y) ||
        !std::isfinite(center.x) ||
        !std::isfinite(center.y)) {
        return false;
    }

    out_rect->top_left = glm::vec2(top_left.x, top_left.y);
    out_rect->top_right = glm::vec2(top_right.x, top_right.y);
    out_rect->bottom_right = glm::vec2(bottom_right.x, bottom_right.y);
    out_rect->bottom_left = glm::vec2(bottom_left.x, bottom_left.y);
    out_rect->center = glm::vec2(center.x, center.y);
    return true;
}

} // namespace AnimationAPP
