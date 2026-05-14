#pragma once

#include "project/layer.h"

#include <cstdint>
#include <vector>

namespace zpp::serializer {
class access;
}

namespace AnimationAPP {

struct Composition {
  friend zpp::serializer::access;

  std::uint32_t id = 0u;
  std::uint32_t width = 0u;
  std::uint32_t height = 0u;
  std::vector<Layer> layers;
  std::vector<RasterLayer> raster_layers;

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    archive(
        self.id,
        self.width,
        self.height,
        self.layers,
        self.raster_layers);
  }
};

}  // namespace AnimationAPP
