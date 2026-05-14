#include "project/project_document.h"

namespace AnimationAPP {

ProjectDocument make_default_project_document() {
  constexpr std::uint32_t kDefaultCompositionId = 1u;
  constexpr std::uint32_t kDefaultLayerId = 1u;

  ProjectDocument document;

  Composition composition;
  composition.id = kDefaultCompositionId;
  composition.width = document.settings.width;
  composition.height = document.settings.height;

  Layer layer;
  layer.id = kDefaultLayerId;
  layer.name = "Raster 1";
  layer.kind = LayerKind::Raster;
  layer.visible = true;
  layer.opacity = 1.0f;
  layer.payload_index = 0u;

  RasterLayer raster_layer;
  raster_layer.layer_id = kDefaultLayerId;
  raster_layer.width = composition.width;
  raster_layer.height = composition.height;
  raster_layer.payload_token = 0u;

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

Layer* find_layer_by_id(Composition& composition, std::uint32_t id) {
  for (Layer& layer : composition.layers) {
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
  if (layer->payload_index >= composition->raster_layers.size()) {
    return nullptr;
  }

  RasterLayer& raster = composition->raster_layers[layer->payload_index];
  if (raster.layer_id != layer->id) {
    return nullptr;
  }
  if (raster.width == 0u || raster.height == 0u) {
    return nullptr;
  }
  return &raster;
}

}  // namespace AnimationAPP
