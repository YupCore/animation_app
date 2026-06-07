#pragma once

#include "project/composition.h"
#include "rendering/raster/raster_tile.h"

#include <cstdint>

#include <glm.hpp>

namespace AnimationAPP {

class Framebuffer;

enum class TransformTargetKind : std::uint8_t {
    Layer = 0u,
    SourceInstance = 1u,
};

struct ResolvedSourceGeometry {
    RasterIntRect full_local_rect = {0, 0, 0, 0};
    RasterIntRect visible_local_rect = {0, 0, 0, 0};
    RasterIntRect sample_local_rect = {0, 0, 0, 0};
    RasterIntRect clip_local_rect = {0, 0, 0, 0};
    std::uint32_t texture_width = 0u;
    std::uint32_t texture_height = 0u;
    std::uint64_t source_revision = 0u;
    bool has_visible_content = false;
};

struct VisualRect {
    glm::vec2 top_left = glm::vec2(0.0f);
    glm::vec2 top_right = glm::vec2(0.0f);
    glm::vec2 bottom_right = glm::vec2(0.0f);
    glm::vec2 bottom_left = glm::vec2(0.0f);
    glm::vec2 center = glm::vec2(0.0f);
};

struct ResolvedVisualTransform {
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    TransformTargetKind target_kind = TransformTargetKind::Layer;
    std::uint64_t source_instance_id = 0u;
    LayerTransform authored_transform;
    glm::mat3 local_to_composition = glm::mat3(1.0f);
    glm::mat3 composition_to_local = glm::mat3(1.0f);
    float opacity = 1.0f;
    ResolvedSourceGeometry source_geometry;
};

struct LayerRenderTransform {
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    TransformTargetKind target_kind = TransformTargetKind::Layer;
    std::uint64_t source_instance_id = 0u;
    LayerTransform authored_transform;
    glm::mat3 composition_to_local = glm::mat3(1.0f);
    glm::mat3 local_to_composition = glm::mat3(1.0f);
    float opacity = 1.0f;
    ResolvedSourceGeometry source_geometry;
};

bool visual_transform_target_is_source_instance(TransformTargetKind target_kind);
std::uint64_t visual_transform_source_instance_id_from_drawing(DrawingId drawing_id);
ResolvedSourceGeometry make_full_source_geometry(
    std::uint32_t source_width,
    std::uint32_t source_height,
    std::uint64_t source_revision);

const LayerSourceTransformOverride* find_layer_source_transform_override_entry(
    const Layer& layer,
    std::uint64_t source_instance_id);
bool resolve_authored_transform_for_target(
    const Layer& layer,
    TransformTargetKind target_kind,
    std::uint64_t source_instance_id,
    LayerTransform* out_transform);

bool build_visual_local_matrix(
    const LayerTransform& transform,
    std::uint32_t parent_width,
    std::uint32_t parent_height,
    std::uint32_t source_width,
    std::uint32_t source_height,
    glm::mat3* out_matrix);
bool build_visual_transform_matrices(
    const Composition& composition,
    const LayerTransform& transform,
    std::uint32_t source_width,
    std::uint32_t source_height,
    glm::mat3* out_local_to_composition,
    glm::mat3* out_composition_to_local);
bool build_nested_visual_transform_matrices(
    const Composition& composition,
    const LayerTransform& parent_transform,
    std::uint32_t parent_width,
    std::uint32_t parent_height,
    const LayerTransform* local_transform,
    std::uint32_t source_width,
    std::uint32_t source_height,
    glm::mat3* out_local_to_composition,
    glm::mat3* out_composition_to_local);
bool build_resolved_visual_transform(
    const Composition& composition,
    const Layer& layer,
    TransformTargetKind target_kind,
    std::uint64_t source_instance_id,
    const LayerTransform& authored_transform,
    float opacity,
    const ResolvedSourceGeometry& source_geometry,
    ResolvedVisualTransform* out_transform);
bool build_layer_render_transform(
    const Composition& composition,
    const Layer& layer,
    FrameTime frame,
    TransformTargetKind target_kind,
    std::uint64_t source_instance_id,
    const ResolvedSourceGeometry& source_geometry,
    LayerRenderTransform* out_transform);
bool build_raster_layer_render_transform(
    const Composition& composition,
    const Layer& layer,
    FrameTime frame,
    DrawingId drawing_id,
    LayerRenderTransform* out_transform);
bool build_media_layer_render_transform(
    const Composition& composition,
    const Layer& layer,
    FrameTime frame,
    const MediaLayerContent& content,
    LayerRenderTransform* out_transform);
bool build_composition_layer_render_transform(
    const Composition& parent_composition,
    const Layer& layer,
    const Composition& source_composition,
    FrameTime frame,
    LayerRenderTransform* out_transform);
LayerRenderTransform make_layer_render_transform(
    const ResolvedVisualTransform& resolved_transform);
LayerRenderTransform render_transform_for_source_framebuffer(
    LayerRenderTransform render_transform,
    const Framebuffer& source_framebuffer);
std::uint32_t resolved_geometry_full_width(
    const ResolvedSourceGeometry& source_geometry);
std::uint32_t resolved_geometry_full_height(
    const ResolvedSourceGeometry& source_geometry);
RasterIntRect resolved_geometry_visible_rect(
    const ResolvedSourceGeometry& source_geometry);
RasterIntRect resolved_geometry_sample_rect(
    const ResolvedSourceGeometry& source_geometry);
std::uint32_t resolved_geometry_sample_width(
    const ResolvedSourceGeometry& source_geometry);
std::uint32_t resolved_geometry_sample_height(
    const ResolvedSourceGeometry& source_geometry);
std::uint32_t resolved_geometry_texture_width(
    const ResolvedSourceGeometry& source_geometry);
std::uint32_t resolved_geometry_texture_height(
    const ResolvedSourceGeometry& source_geometry);
bool decompose_visual_transform_matrix(
    const glm::mat3& local_to_composition,
    const LayerTransform& reference_transform,
    const Composition& composition,
    std::uint32_t source_width,
    std::uint32_t source_height,
    LayerTransform* out_transform);
bool build_visual_rect(
    const glm::mat3& local_to_composition,
    const RasterIntRect& local_rect,
    VisualRect* out_rect);

} // namespace AnimationAPP
