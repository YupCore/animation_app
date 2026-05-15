#pragma once

#include "project/composition.h"
#include "project/project_settings.h"

#include <cstdint>
#include <vector>

namespace zpp::serializer {
class access;
}

namespace AnimationAPP {

struct ProjectDocument {
  friend zpp::serializer::access;

  ProjectSettings settings;
  std::vector<Composition> compositions;
  std::uint32_t active_composition_id = 0u;
  std::uint32_t active_layer_id = 0u;

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    archive(self.settings,
            self.compositions,
            self.active_composition_id,
            self.active_layer_id);
  }
};

ProjectDocument make_default_project_document();
Composition* find_composition_by_id(ProjectDocument& document, std::uint32_t id);
const Composition* find_composition_by_id(
    const ProjectDocument& document,
    std::uint32_t id);
Layer* find_layer_by_id(Composition& composition, std::uint32_t id);
const Layer* find_layer_by_id(const Composition& composition, std::uint32_t id);
RasterLayer* find_editable_raster_layer(
    ProjectDocument& document,
    std::uint32_t composition_id,
    std::uint32_t layer_id);

}  // namespace AnimationAPP
