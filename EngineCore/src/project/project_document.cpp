#include "project/project_document.h"

namespace AnimationAPP {

const RasterLayer::RasterFrameExposure* find_raster_exposure(
    const RasterLayer& layer,
    FrameTime frame) {
  for (const RasterLayer::RasterFrameExposure& exposure : layer.exposures) {
    if (exposure.frame_index == frame.frame_index) {
      return &exposure;
    }
  }
  return nullptr;
}

ProjectDocument make_default_project_document() {
  constexpr std::uint32_t kDefaultCompositionId = 1u;
  constexpr std::uint32_t kDefaultLayerId = 1u;

  ProjectDocument document;

  Composition composition;
  composition.id = kDefaultCompositionId;
  composition.width = document.settings.width;
  composition.height = document.settings.height;
  composition.duration_frames = document.settings.duration_frames;
  composition.active_frame.frame_index = 0;
  composition.render_revision = 1u;
  composition.structure_revision = 1u;

  Layer layer;
  layer.id = kDefaultLayerId;
  layer.name = "Raster 1";
  layer.kind = LayerKind::Raster;
  layer.visible = true;
  layer.opacity = 1.0f;
  layer.frame_range.start_frame = 0;
  layer.frame_range.end_frame_exclusive =
      static_cast<std::int64_t>(document.settings.duration_frames);
  layer.payload_index = 0u;
  layer.transform.anchor = {
      static_cast<float>(composition.width) * 0.5f,
      static_cast<float>(composition.height) * 0.5f};
  layer.render_revision = 1u;
  layer.transform_revision = 1u;
  layer.content_revision = 1u;
  layer.mask_stack_revision = 1u;

  RasterLayer raster_layer;
  raster_layer.layer_id = kDefaultLayerId;
  raster_layer.width = composition.width;
  raster_layer.height = composition.height;
  raster_layer.payload_token = 0u;
  raster_layer.exposures.push_back({0, 0u});

  composition.layers.push_back(layer);
  composition.raster_layers.push_back(raster_layer);

  document.compositions.push_back(composition);
  document.active_composition_id = kDefaultCompositionId;
  document.active_layer_id = kDefaultLayerId;

  return document;
}

Composition* find_composition_by_id(ProjectDocument& document, std::uint32_t id) {
  for (Composition& composition : document.compositions) {
    if (composition.id == id) {
      return &composition;
    }
  }
  return nullptr;
}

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

Layer* find_layer_by_id(Composition& composition, std::uint32_t id) {
  for (Layer& layer : composition.layers) {
    if (layer.id == id) {
      return &layer;
    }
  }
  return nullptr;
}

const Layer* find_layer_by_id(const Composition& composition, std::uint32_t id) {
  for (const Layer& layer : composition.layers) {
    if (layer.id == id) {
      return &layer;
    }
  }
  return nullptr;
}

RasterLayer* find_editable_raster_layer(
    ProjectDocument& document,
    std::uint32_t composition_id,
    std::uint32_t layer_id) {
  Composition* composition = find_composition_by_id(document, composition_id);
  if (!composition) {
    return nullptr;
  }

  Layer* layer = find_layer_by_id(*composition, layer_id);
  if (!layer) {
    return nullptr;
  }
  if (layer->kind != LayerKind::Raster || !layer->visible) {
    return nullptr;
  }
  if (!layer->frame_range.contains(composition->active_frame)) {
    return nullptr;
  }

  if (layer->payload_index >= composition->raster_layers.size()) {
    return nullptr;
  }

  RasterLayer& canonical_raster = composition->raster_layers[layer->payload_index];
  if (canonical_raster.layer_id != layer->id) {
    return nullptr;
  }

  const RasterLayer::RasterFrameExposure* exposure =
      find_raster_exposure(canonical_raster, composition->active_frame);
  if (!exposure) {
    return nullptr;
  }
  if (exposure->raster_payload_index >= composition->raster_layers.size()) {
    return nullptr;
  }

  RasterLayer& raster = composition->raster_layers[exposure->raster_payload_index];
  if (raster.layer_id != layer->id) {
    return nullptr;
  }
  if (raster.width == 0u || raster.height == 0u) {
    return nullptr;
  }
  return &raster;
}

}  // namespace AnimationAPP
