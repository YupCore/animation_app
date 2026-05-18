#pragma once

#include "project/frame_time.h"
#include "project/layer.h"

#include <array>
#include <cstdint>
#include <string>
#include <type_traits>
#include <vector>

namespace zpp::serializer {
class access;
}

namespace AnimationAPP {

struct OnionSkinSettings {
  friend zpp::serializer::access;

  bool enabled = false;
  std::uint32_t previous_count = 1u;
  std::uint32_t next_count = 1u;
  float previous_opacity = 0.35f;
  float next_opacity = 0.35f;
  std::array<float, 4> previous_tint_rgba = {1.0f, 0.3f, 0.3f, 1.0f};
  std::array<float, 4> next_tint_rgba = {0.3f, 0.5f, 1.0f, 1.0f};
  OnionSkinSampling sampling = OnionSkinSampling::ByDistinctDrawing;

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    std::uint8_t sampling_value = static_cast<std::uint8_t>(self.sampling);
    archive(self.enabled,
            self.previous_count,
            self.next_count,
            self.previous_opacity,
            self.next_opacity,
            self.previous_tint_rgba,
            self.next_tint_rgba,
            sampling_value);
    if constexpr (!std::is_const_v<std::remove_reference_t<Self>>) {
      self.sampling = static_cast<OnionSkinSampling>(sampling_value);
    }
  }
};

struct Composition {
  friend zpp::serializer::access;

  std::uint32_t id = 0u;
  std::string name;
  std::uint32_t width = 0u;
  std::uint32_t height = 0u;
  std::uint32_t fps_num = 60u;
  std::uint32_t fps_den = 1u;
  std::uint32_t duration_frames = 1u;
  std::array<float, 4> bg_rgba = {1.0f, 1.0f, 1.0f, 1.0f};
  FrameTime active_frame;
  std::uint32_t active_layer_id = 0u;
  OnionSkinSettings onion_skin;
  std::uint64_t render_revision = 0u;
  std::uint64_t structure_revision = 0u;
  std::vector<Layer> layers;
  std::vector<RasterLayer> raster_layers;

  bool set_active_frame(FrameTime frame) {
    if (duration_frames == 0u) {
      return false;
    }
    if (frame.frame_index < 0 ||
        frame.frame_index >= static_cast<std::int64_t>(duration_frames)) {
      return false;
    }
    active_frame = frame;
    return true;
  }

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    archive(
        self.id,
        self.name,
        self.width,
        self.height,
        self.fps_num,
        self.fps_den,
        self.duration_frames,
        self.bg_rgba,
        self.active_frame.frame_index,
        self.active_layer_id,
        self.onion_skin,
        self.render_revision,
        self.structure_revision,
        self.layers,
        self.raster_layers);
  }
};

}  // namespace AnimationAPP
