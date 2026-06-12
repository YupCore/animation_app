#pragma once

#include "common/engine_defaults.h"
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

  bool enabled = EngineDefaults::kOnionEnabled;
  std::uint32_t previous_count = EngineDefaults::kOnionPreviousCount;
  std::uint32_t next_count = EngineDefaults::kOnionNextCount;
  OnionSkinColorMode color_mode =
      static_cast<OnionSkinColorMode>(EngineDefaults::kOnionColorMode);
  bool opacity_levels_enabled = EngineDefaults::kOnionOpacityLevelsEnabled;
  float opacity_start = EngineDefaults::kOnionOpacityStart;
  float opacity_step = EngineDefaults::kOnionOpacityStep;
  std::array<float, 4> previous_tint_rgba =
      EngineDefaults::kOnionPreviousTintRgba;
  std::array<float, 4> next_tint_rgba =
      EngineDefaults::kOnionNextTintRgba;
  OnionSkinSampling sampling =
      static_cast<OnionSkinSampling>(EngineDefaults::kOnionSampling);

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    std::uint8_t sampling_value = static_cast<std::uint8_t>(self.sampling);
    std::uint8_t color_mode_value =
        static_cast<std::uint8_t>(self.color_mode);
    std::uint8_t opacity_levels_enabled =
        self.opacity_levels_enabled ? 1u : 0u;
    archive(self.enabled,
            self.previous_count,
            self.next_count,
            color_mode_value,
            opacity_levels_enabled,
            self.opacity_start,
            self.opacity_step,
            self.previous_tint_rgba,
            self.next_tint_rgba,
            sampling_value);
    if constexpr (!std::is_const_v<std::remove_reference_t<Self>>) {
      self.sampling = static_cast<OnionSkinSampling>(sampling_value);
      self.color_mode = static_cast<OnionSkinColorMode>(color_mode_value);
      self.opacity_levels_enabled = opacity_levels_enabled != 0u;
    }
  }
};

struct Composition {
  friend zpp::serializer::access;

  std::uint32_t id = 0u;
  std::string name;
  std::uint32_t width = 0u;
  std::uint32_t height = 0u;
  std::uint32_t fps_num = EngineDefaults::kCompositionFpsNumerator;
  std::uint32_t fps_den = EngineDefaults::kCompositionFpsDenominator;
  std::uint32_t duration_frames = EngineDefaults::kCompositionDurationFrames;
  std::array<float, 4> bg_rgba = EngineDefaults::kProjectBackgroundRgba;
  FrameTime active_frame;
  std::uint32_t active_layer_id = 0u;
  OnionSkinSettings onion_skin;
  std::uint64_t render_revision = 0u;
  std::uint64_t structure_revision = 0u;
  std::vector<Layer> layers;

  // Cached structural layer-stack hash. The frame-independent part of the
  // layer_stack_revision is memoized here; only the per-frame overlay
  // (evaluated effects and frame_units for composition layer children) is
  // recomputed per render. The cache auto-invalidates through the signature
  // check, so edit functions do not need to bump anything extra.
  mutable std::uint64_t cached_layer_stack_structural_hash = 0u;
  mutable std::uint64_t cached_layer_stack_structural_signature = 0u;
  mutable bool cached_layer_stack_structural_valid = false;

  bool set_active_frame(FrameTime frame) {
    if (duration_frames == 0u) {
      return false;
    }
    const std::int64_t frame_units = frame.to_frame_units();
    if (frame_units < 0 ||
        frame_units >=
            static_cast<std::int64_t>(duration_frames) *
                static_cast<std::int64_t>(FrameTime::kSubframeResolution)) {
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
        self.active_frame.subframe,
        self.active_layer_id,
        self.onion_skin,
        self.render_revision,
        self.structure_revision,
        self.layers);
  }
};

inline double composition_fps(const Composition& composition) {
  if (composition.fps_num == 0u || composition.fps_den == 0u) {
    return 0.0;
  }
  return static_cast<double>(composition.fps_num) /
         static_cast<double>(composition.fps_den);
}

inline std::uint64_t composition_frame_interval_us(
    const Composition& composition) {
  if (composition.fps_num == 0u || composition.fps_den == 0u) {
    return 0u;
  }
  constexpr std::uint64_t kMicrosecondsPerSecond = 1'000'000ull;
  return (kMicrosecondsPerSecond *
              static_cast<std::uint64_t>(composition.fps_den) +
          static_cast<std::uint64_t>(composition.fps_num / 2u)) /
         static_cast<std::uint64_t>(composition.fps_num);
}

}  // namespace AnimationAPP
