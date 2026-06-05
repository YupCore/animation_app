#pragma once

#include "project/composition.h"

#include <cmath>
#include <cstdint>
#include <limits>

#include <glm.hpp>

namespace AnimationAPP {

struct LayerRect {
  glm::vec2 top_left = glm::vec2(0.0f, 0.0f);
  glm::vec2 top_right = glm::vec2(0.0f, 0.0f);
  glm::vec2 bottom_right = glm::vec2(0.0f, 0.0f);
  glm::vec2 bottom_left = glm::vec2(0.0f, 0.0f);
  glm::vec2 center = glm::vec2(0.0f, 0.0f);
};

inline bool build_local_transform_matrix(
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

inline bool build_layer_to_composition_matrix(
    const Layer& layer,
    const Composition& composition,
    FrameTime frame,
    glm::mat3* out_matrix) {
  if (!out_matrix) {
    return false;
  }
  const RasterLayer* raster = raster_content(layer);
  if (!raster || raster->width == 0u || raster->height == 0u) {
    return false;
  }
  const EvaluatedLayerProperties properties =
      evaluate_layer_properties(layer, frame);
  return build_local_transform_matrix(
      properties.transform,
      composition.width,
      composition.height,
      raster->width,
      raster->height,
      out_matrix);
}

inline bool build_source_to_composition_matrix(
    const Layer& layer,
    const Composition& composition,
    FrameTime frame,
    std::uint32_t source_width,
    std::uint32_t source_height,
    const LayerTransform* source_transform,
    glm::mat3* out_matrix) {
  if (!out_matrix) {
    return false;
  }
  const RasterLayer* raster = raster_content(layer);
  if (!raster || raster->width == 0u || raster->height == 0u ||
      source_width == 0u || source_height == 0u) {
    return false;
  }

  glm::mat3 layer_to_composition(1.0f);
  if (!build_layer_to_composition_matrix(
          layer,
          composition,
          frame,
          &layer_to_composition)) {
    return false;
  }

  glm::mat3 source_to_layer(1.0f);
  if (source_transform) {
    if (!build_local_transform_matrix(
            *source_transform,
            raster->width,
            raster->height,
            source_width,
            source_height,
            &source_to_layer)) {
      return false;
    }
  }

  const glm::mat3 source_to_composition =
      layer_to_composition * source_to_layer;
  const float determinant = glm::determinant(source_to_composition);
  if (std::abs(determinant) <= std::numeric_limits<float>::epsilon()) {
    return false;
  }

  *out_matrix = source_to_composition;
  return true;
}

inline bool build_layer_rect(
    const Layer& layer,
    const Composition& composition,
    FrameTime frame,
    LayerRect* out_rect) {
  if (!out_rect) {
    return false;
  }
  const RasterLayer* raster = raster_content(layer);
  if (!raster) {
    return false;
  }

  glm::mat3 layer_to_composition(1.0f);
  if (!build_layer_to_composition_matrix(
          layer,
          composition,
          frame,
          &layer_to_composition)) {
    return false;
  }

  const float width = static_cast<float>(raster->width);
  const float height = static_cast<float>(raster->height);

  const glm::vec3 top_left = layer_to_composition * glm::vec3(0.0f, 0.0f, 1.0f);
  const glm::vec3 top_right = layer_to_composition * glm::vec3(width, 0.0f, 1.0f);
  const glm::vec3 bottom_right =
      layer_to_composition * glm::vec3(width, height, 1.0f);
  const glm::vec3 bottom_left = layer_to_composition * glm::vec3(0.0f, height, 1.0f);
  const glm::vec3 center =
      layer_to_composition * glm::vec3(width * 0.5f, height * 0.5f, 1.0f);

  out_rect->top_left = glm::vec2(top_left.x, top_left.y);
  out_rect->top_right = glm::vec2(top_right.x, top_right.y);
  out_rect->bottom_right = glm::vec2(bottom_right.x, bottom_right.y);
  out_rect->bottom_left = glm::vec2(bottom_left.x, bottom_left.y);
  out_rect->center = glm::vec2(center.x, center.y);
  return true;
}

}  // namespace AnimationAPP
