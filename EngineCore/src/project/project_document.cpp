#include "project/project_document.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace AnimationAPP {

namespace {

constexpr std::uint32_t kRootCompositionId = 1u;
constexpr std::uint32_t kFirstPayloadId = 0u;

bool composition_params_valid(const CompositionCreateParams& params) {
  return params.width > 0u &&
         params.height > 0u &&
         params.fps_num > 0u &&
         params.fps_den > 0u &&
         params.duration_frames > 0u;
}

bool composition_name_valid(const std::string& name) {
  if (name.empty()) {
    return false;
  }
  for (unsigned char ch : name) {
    if (!std::isspace(ch)) {
      return true;
    }
  }
  return false;
}

bool has_composition_id(
    const ProjectDocument& document,
    std::uint32_t composition_id) {
  return find_composition_by_id(document, composition_id) != nullptr;
}

bool payload_id_exists(
    const ProjectDocument& document,
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    std::uint32_t payload_id) {
  if (payload_id == kInvalidRasterPayloadId) {
    return true;
  }
  const Composition* composition =
      find_composition_by_id(document, composition_id);
  if (!composition) {
    return false;
  }
  const RasterLayer* raster =
      find_raster_layer_by_layer_id(*composition, layer_id);
  if (!raster) {
    return false;
  }
  for (const RasterLayer::RasterFrameExposure& exposure : raster->exposures) {
    if (exposure.payload_id == payload_id) {
      return true;
    }
  }
  return false;
}

bool composition_reaches(
    const ProjectDocument& document,
    std::uint32_t current_id,
    std::uint32_t target_id,
    std::vector<std::uint32_t>* stack) {
  if (current_id == target_id) {
    return true;
  }
  if (!stack) {
    return false;
  }
  if (std::find(stack->begin(), stack->end(), current_id) != stack->end()) {
    return false;
  }
  stack->push_back(current_id);

  const Composition* current = find_composition_by_id(document, current_id);
  if (!current) {
    stack->pop_back();
    return false;
  }
  for (const Layer& layer : current->layers) {
    if (layer.kind != LayerKind::Composition ||
        layer.source_composition_id == 0u) {
      continue;
    }
    if (composition_reaches(
            document,
            layer.source_composition_id,
            target_id,
            stack)) {
      stack->pop_back();
      return true;
    }
  }
  stack->pop_back();
  return false;
}

}  // namespace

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

ProjectDocument make_project_document(const ProjectSettings& settings) {
  ProjectDocument document;
  document.settings = settings;

  CompositionCreateParams params;
  params.width = settings.width;
  params.height = settings.height;
  params.fps_num = settings.fps_num;
  params.fps_den = settings.fps_den;
  params.duration_frames = settings.duration_frames;
  params.bg_rgba = settings.bg_rgba;
  if (!composition_params_valid(params)) {
    return document;
  }

  Composition composition;
  composition.id = kRootCompositionId;
  composition.name = "Composition " + std::to_string(kRootCompositionId);
  composition.width = params.width;
  composition.height = params.height;
  composition.fps_num = params.fps_num;
  composition.fps_den = params.fps_den;
  composition.duration_frames = params.duration_frames;
  composition.bg_rgba = params.bg_rgba;
  composition.active_frame.frame_index = 0;
  composition.active_layer_id = 0u;
  composition.render_revision = 1u;
  composition.structure_revision = 1u;

  document.compositions.push_back(composition);
  document.default_composition_id = kRootCompositionId;
  document.active_composition_id = kRootCompositionId;
  return document;
}

ProjectDocument make_default_project_document() {
  ProjectSettings settings;
  return make_project_document(settings);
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

Composition* find_default_composition(ProjectDocument& document) {
  return find_composition_by_id(document, document.default_composition_id);
}

const Composition* find_default_composition(const ProjectDocument& document) {
  return find_composition_by_id(document, document.default_composition_id);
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

RasterLayer* find_raster_layer_by_layer_id(
    Composition& composition,
    std::uint32_t layer_id) {
  for (RasterLayer& raster_layer : composition.raster_layers) {
    if (raster_layer.layer_id == layer_id) {
      return &raster_layer;
    }
  }
  return nullptr;
}

const RasterLayer* find_raster_layer_by_layer_id(
    const Composition& composition,
    std::uint32_t layer_id) {
  for (const RasterLayer& raster_layer : composition.raster_layers) {
    if (raster_layer.layer_id == layer_id) {
      return &raster_layer;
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
  if (layer->raster_layer_index >= composition->raster_layers.size()) {
    return nullptr;
  }

  RasterLayer& raster = composition->raster_layers[layer->raster_layer_index];
  if (raster.layer_id != layer->id || raster.width == 0u || raster.height == 0u) {
    return nullptr;
  }

  std::uint32_t payload_id = kInvalidRasterPayloadId;
  if (!resolve_raster_payload_for_frame(
          raster,
          composition->active_frame,
          raster.exposure_mode,
          &payload_id)) {
    return nullptr;
  }
  if (payload_id == kInvalidRasterPayloadId) {
    return nullptr;
  }
  return &raster;
}

std::uint32_t next_composition_id(const ProjectDocument& document) {
  std::uint32_t next_id = 0u;
  for (const Composition& composition : document.compositions) {
    if (composition.id >= next_id) {
      next_id = composition.id + 1u;
    }
  }
  return next_id;
}

std::uint32_t next_layer_id(const Composition& composition) {
  std::uint32_t next_id = 1u;
  for (const Layer& layer : composition.layers) {
    if (layer.id >= next_id) {
      next_id = layer.id + 1u;
    }
  }
  return next_id;
}

std::uint32_t next_raster_payload_id(
    const ProjectDocument& document,
    std::uint32_t composition_id,
    std::uint32_t layer_id) {
  std::uint32_t next_id = 1u;
  const Composition* composition = find_composition_by_id(document, composition_id);
  if (!composition) {
    return next_id;
  }
  const RasterLayer* raster =
      find_raster_layer_by_layer_id(*composition, layer_id);
  if (!raster) {
    return next_id;
  }
  for (const RasterLayer::RasterFrameExposure& exposure : raster->exposures) {
    if (exposure.payload_id != kInvalidRasterPayloadId &&
        exposure.payload_id >= next_id) {
      next_id = exposure.payload_id + 1u;
    }
  }
  return next_id;
}

Composition* create_composition(
    ProjectDocument& document,
    const CompositionCreateParams& params) {
  if (!composition_params_valid(params)) {
    return nullptr;
  }

  Composition composition;
  composition.id = next_composition_id(document);
  composition.name = "Composition " + std::to_string(composition.id);
  composition.width = params.width;
  composition.height = params.height;
  composition.fps_num = params.fps_num;
  composition.fps_den = params.fps_den;
  composition.duration_frames = params.duration_frames;
  composition.bg_rgba = params.bg_rgba;
  composition.active_frame.frame_index = 0;
  composition.active_layer_id = 0u;
  composition.render_revision = 1u;
  composition.structure_revision = 1u;
  document.compositions.push_back(composition);
  return &document.compositions.back();
}

bool set_default_composition(
    ProjectDocument& document,
    std::uint32_t composition_id) {
  if (!has_composition_id(document, composition_id)) {
    return false;
  }
  document.default_composition_id = composition_id;
  return true;
}

bool rename_composition(
    ProjectDocument& document,
    std::uint32_t composition_id,
    const std::string& name) {
  if (!composition_name_valid(name)) {
    return false;
  }
  Composition* composition = find_composition_by_id(document, composition_id);
  if (!composition) {
    return false;
  }
  composition->name = name;
  return true;
}

bool delete_composition(
    ProjectDocument& document,
    std::uint32_t composition_id) {
  if (composition_id == 0u ||
      composition_id == document.default_composition_id ||
      document.compositions.size() <= 1u) {
    return false;
  }

  auto composition_it = std::find_if(
      document.compositions.begin(),
      document.compositions.end(),
      [composition_id](const Composition& composition) {
        return composition.id == composition_id;
      });
  if (composition_it == document.compositions.end()) {
    return false;
  }

  document.compositions.erase(composition_it);
  if (document.active_composition_id == composition_id) {
    document.active_composition_id = document.default_composition_id;
  }

  for (Composition& composition : document.compositions) {
    const std::size_t old_size = composition.layers.size();
    composition.layers.erase(
        std::remove_if(
            composition.layers.begin(),
            composition.layers.end(),
            [composition_id](const Layer& layer) {
              return layer.kind == LayerKind::Composition &&
                     layer.source_composition_id == composition_id;
            }),
        composition.layers.end());
    if (composition.layers.size() == old_size) {
      continue;
    }
    if (composition.active_layer_id != 0u &&
        !find_layer_by_id(composition, composition.active_layer_id)) {
      composition.active_layer_id = 0u;
    }
    ++composition.render_revision;
    ++composition.structure_revision;
  }

  return true;
}

bool rename_layer(
    ProjectDocument& document,
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    const std::string& name) {
  if (!composition_name_valid(name) || layer_id == 0u) {
    return false;
  }
  Composition* composition = find_composition_by_id(document, composition_id);
  if (!composition) {
    return false;
  }
  Layer* layer = find_layer_by_id(*composition, layer_id);
  if (!layer) {
    return false;
  }
  layer->name = name;
  return true;
}

bool set_layer_visible(
    ProjectDocument& document,
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    bool visible) {
  if (layer_id == 0u) {
    return false;
  }
  Composition* composition = find_composition_by_id(document, composition_id);
  if (!composition) {
    return false;
  }
  Layer* layer = find_layer_by_id(*composition, layer_id);
  if (!layer) {
    return false;
  }
  if (layer->visible == visible) {
    return true;
  }
  layer->visible = visible;
  ++layer->render_revision;
  ++composition->render_revision;
  return true;
}

bool delete_layer(
    ProjectDocument& document,
    std::uint32_t composition_id,
    std::uint32_t layer_id) {
  if (layer_id == 0u) {
    return false;
  }
  Composition* composition = find_composition_by_id(document, composition_id);
  if (!composition) {
    return false;
  }

  auto layer_it = std::find_if(
      composition->layers.begin(),
      composition->layers.end(),
      [layer_id](const Layer& layer) { return layer.id == layer_id; });
  if (layer_it == composition->layers.end()) {
    return false;
  }

  if (layer_it->kind == LayerKind::Raster) {
    const std::uint32_t raster_index = layer_it->raster_layer_index;
    if (raster_index >= composition->raster_layers.size()) {
      return false;
    }
    composition->raster_layers.erase(
        composition->raster_layers.begin() + raster_index);
    for (Layer& layer : composition->layers) {
      if (layer.kind == LayerKind::Raster &&
          layer.raster_layer_index > raster_index &&
          layer.raster_layer_index != kInvalidRasterPayloadId) {
        --layer.raster_layer_index;
      }
    }
  }

  composition->layers.erase(layer_it);
  if (composition->active_layer_id == layer_id) {
    composition->active_layer_id = 0u;
  }
  ++composition->render_revision;
  ++composition->structure_revision;
  return true;
}

bool move_layer(
    ProjectDocument& document,
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    std::uint32_t before_layer_id) {
  if (layer_id == 0u) {
    return false;
  }
  Composition* composition = find_composition_by_id(document, composition_id);
  if (!composition) {
    return false;
  }

  std::size_t layer_index = composition->layers.size();
  std::size_t before_index = composition->layers.size();
  for (std::size_t index = 0u; index < composition->layers.size(); ++index) {
    const std::uint32_t current_id = composition->layers[index].id;
    if (current_id == layer_id) {
      layer_index = index;
    }
    if (before_layer_id != 0u && current_id == before_layer_id) {
      before_index = index;
    }
  }
  if (layer_index == composition->layers.size()) {
    return false;
  }
  if (before_layer_id != 0u && before_index == composition->layers.size()) {
    return false;
  }
  if (before_layer_id == layer_id ||
      layer_index == before_index ||
      layer_index + 1u == before_index) {
    return true;
  }
  if (before_layer_id == 0u && layer_index + 1u == composition->layers.size()) {
    return true;
  }

  Layer moving = std::move(composition->layers[layer_index]);
  composition->layers.erase(composition->layers.begin() + layer_index);
  if (before_layer_id != 0u && layer_index < before_index) {
    --before_index;
  }
  const std::size_t insert_index =
      before_layer_id == 0u ? composition->layers.size() : before_index;
  composition->layers.insert(
      composition->layers.begin() + insert_index,
      std::move(moving));
  ++composition->render_revision;
  ++composition->structure_revision;
  return true;
}

Layer* create_raster_layer(
    ProjectDocument& document,
    std::uint32_t composition_id,
    RasterExposureMode exposure_mode) {
  Composition* composition = find_composition_by_id(document, composition_id);
  if (!composition || composition->width == 0u || composition->height == 0u) {
    return nullptr;
  }

  const std::uint32_t layer_id = next_layer_id(*composition);
  Layer layer;
  layer.id = layer_id;
  layer.name = "Raster " + std::to_string(layer_id);
  layer.kind = LayerKind::Raster;
  layer.visible = true;
  layer.opacity = 1.0f;
  layer.frame_range.start_frame = 0;
  layer.frame_range.end_frame_exclusive =
      static_cast<std::int64_t>(composition->duration_frames);
  layer.raster_layer_index = static_cast<std::uint32_t>(composition->raster_layers.size());
  layer.source_composition_id = 0u;
  layer.transform.anchor = {
      static_cast<float>(composition->width) * 0.5f,
      static_cast<float>(composition->height) * 0.5f};
  layer.render_revision = 1u;
  layer.transform_revision = 1u;
  layer.content_revision = 1u;
  layer.mask_stack_revision = 1u;

  RasterLayer raster_layer;
  raster_layer.layer_id = layer_id;
  raster_layer.width = composition->width;
  raster_layer.height = composition->height;
  raster_layer.exposure_mode = exposure_mode;
  raster_layer.payload_token = 1u;
  raster_layer.exposures.push_back(
      {composition->active_frame.frame_index, kFirstPayloadId});

  composition->layers.push_back(layer);
  composition->raster_layers.push_back(raster_layer);
  composition->active_layer_id = layer_id;
  ++composition->render_revision;
  ++composition->structure_revision;
  return &composition->layers.back();
}

bool composition_reference_would_cycle(
    const ProjectDocument& document,
    std::uint32_t parent_composition_id,
    std::uint32_t source_composition_id) {
  if (parent_composition_id == source_composition_id) {
    return true;
  }
  std::vector<std::uint32_t> stack;
  return composition_reaches(
      document,
      source_composition_id,
      parent_composition_id,
      &stack);
}

Layer* create_composition_layer(
    ProjectDocument& document,
    std::uint32_t parent_composition_id,
    std::uint32_t source_composition_id) {
  Composition* parent = find_composition_by_id(document, parent_composition_id);
  const Composition* source = find_composition_by_id(document, source_composition_id);
  if (!parent || !source) {
    return nullptr;
  }
  if (composition_reference_would_cycle(
          document,
          parent_composition_id,
          source_composition_id)) {
    return nullptr;
  }

  const std::uint32_t layer_id = next_layer_id(*parent);
  Layer layer;
  layer.id = layer_id;
  layer.name = "Composition " + std::to_string(source_composition_id);
  layer.kind = LayerKind::Composition;
  layer.visible = true;
  layer.opacity = 1.0f;
  layer.frame_range.start_frame = 0;
  layer.frame_range.end_frame_exclusive =
      static_cast<std::int64_t>(parent->duration_frames);
  layer.raster_layer_index = kInvalidRasterPayloadId;
  layer.source_composition_id = source_composition_id;
  layer.transform.anchor = {
      static_cast<float>(source->width) * 0.5f,
      static_cast<float>(source->height) * 0.5f};
  layer.render_revision = 1u;
  layer.transform_revision = 1u;
  layer.content_revision = 1u;
  layer.mask_stack_revision = 1u;

  parent->layers.push_back(layer);
  ++parent->render_revision;
  ++parent->structure_revision;
  return &parent->layers.back();
}

bool resolve_raster_payload_for_frame(
    const RasterLayer& raster_layer,
    FrameTime frame,
    RasterExposureMode exposure_mode,
    std::uint32_t* out_payload_id) {
  if (!out_payload_id) {
    return false;
  }
  *out_payload_id = kInvalidRasterPayloadId;

  if (exposure_mode == RasterExposureMode::ExactFrame) {
    const RasterLayer::RasterFrameExposure* exposure =
        find_raster_exposure(raster_layer, frame);
    if (!exposure) {
      return false;
    }
    *out_payload_id = exposure->payload_id;
    return true;
  }

  const RasterLayer::RasterFrameExposure* best = nullptr;
  for (const RasterLayer::RasterFrameExposure& exposure : raster_layer.exposures) {
    if (exposure.frame_index > frame.frame_index) {
      continue;
    }
    if (!best || exposure.frame_index > best->frame_index) {
      best = &exposure;
    }
  }
  if (!best) {
    return false;
  }
  *out_payload_id = best->payload_id;
  return true;
}

bool resolve_raster_payload_for_onion_skin(
    const RasterLayer& raster_layer,
    FrameTime frame,
    std::uint32_t* out_payload_id) {
  if (!out_payload_id) {
    return false;
  }
  *out_payload_id = kInvalidRasterPayloadId;

  const RasterLayer::RasterFrameExposure* exposure =
      find_raster_exposure(raster_layer, frame);
  if (!exposure) {
    return false;
  }
  *out_payload_id = exposure->payload_id;
  return true;
}

bool ensure_raster_payload_for_edit(
    ProjectDocument& document,
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    FrameTime frame,
    std::uint32_t* out_payload_id) {
  if (!out_payload_id) {
    return false;
  }
  *out_payload_id = kInvalidRasterPayloadId;

  Composition* composition = find_composition_by_id(document, composition_id);
  if (!composition) {
    return false;
  }
  Layer* layer = find_layer_by_id(*composition, layer_id);
  if (!layer || layer->kind != LayerKind::Raster) {
    return false;
  }
  if (layer->raster_layer_index >= composition->raster_layers.size()) {
    return false;
  }
  RasterLayer& raster = composition->raster_layers[layer->raster_layer_index];
  if (raster.layer_id != layer_id || raster.width == 0u || raster.height == 0u) {
    return false;
  }
  if (!layer->frame_range.contains(frame)) {
    return false;
  }

  RasterLayer::RasterFrameExposure* exact = nullptr;
  for (RasterLayer::RasterFrameExposure& exposure : raster.exposures) {
    if (exposure.frame_index == frame.frame_index) {
      exact = &exposure;
      break;
    }
  }
  if (exact && exact->payload_id != kInvalidRasterPayloadId) {
    *out_payload_id = exact->payload_id;
    return true;
  }

  std::uint32_t visible_payload_id = kInvalidRasterPayloadId;
  resolve_raster_payload_for_frame(
      raster,
      frame,
      raster.exposure_mode,
      &visible_payload_id);

  if (raster.exposure_mode == RasterExposureMode::HoldUntilNext && !exact) {
    *out_payload_id = visible_payload_id;
    return visible_payload_id != kInvalidRasterPayloadId;
  }

  const std::uint32_t new_payload_id =
      next_raster_payload_id(document, composition_id, layer_id);
  if (exact) {
    exact->payload_id = new_payload_id;
  } else {
    raster.exposures.push_back({frame.frame_index, new_payload_id});
  }

  if (!payload_id_exists(document, composition_id, layer_id, new_payload_id)) {
    return false;
  }
  ++raster.payload_token;
  ++layer->render_revision;
  ++layer->content_revision;
  ++composition->render_revision;
  *out_payload_id = new_payload_id;
  return true;
}

bool validate_raster_layer_schema(const ProjectDocument& document) {
  for (const Composition& composition : document.compositions) {
    for (const Layer& layer : composition.layers) {
      if (layer.kind != LayerKind::Raster) {
        if (layer.raster_layer_index != kInvalidRasterPayloadId) {
          return false;
        }
        continue;
      }
      if (layer.raster_layer_index >= composition.raster_layers.size()) {
        return false;
      }
      const RasterLayer& raster = composition.raster_layers[layer.raster_layer_index];
      if (raster.layer_id != layer.id) {
        return false;
      }
    }

    for (std::size_t raster_index = 0u;
         raster_index < composition.raster_layers.size();
         ++raster_index) {
      const RasterLayer& raster = composition.raster_layers[raster_index];
      if (raster.width == 0u || raster.height == 0u) {
        return false;
      }

      std::uint32_t references = 0u;
      for (const Layer& layer : composition.layers) {
        if (layer.kind != LayerKind::Raster ||
            layer.raster_layer_index != raster_index) {
          continue;
        }
        if (raster.layer_id != layer.id) {
          return false;
        }
        ++references;
      }
      if (references != 1u) {
        return false;
      }

      for (std::size_t exposure_index = 0u;
           exposure_index < raster.exposures.size();
           ++exposure_index) {
        const RasterLayer::RasterFrameExposure& exposure =
            raster.exposures[exposure_index];
        for (std::size_t other_index = exposure_index + 1u;
             other_index < raster.exposures.size();
             ++other_index) {
          if (raster.exposures[other_index].frame_index ==
              exposure.frame_index) {
            return false;
          }
        }
      }
    }
  }
  return true;
}

}  // namespace AnimationAPP
