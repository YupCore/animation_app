#pragma once

#include <array>
#include <cstdint>
#include <type_traits>

namespace zpp::serializer {
class access;
}

namespace AnimationAPP::EngineDefaults {

inline constexpr std::uint32_t kContractVersion = 2u;

struct CompositionDefaults {
  friend zpp::serializer::access;

  std::uint32_t width = 1920u;
  std::uint32_t height = 1080u;
  std::uint32_t fps_numerator = 60u;
  std::uint32_t fps_denominator = 1u;
  std::uint32_t duration_frames = 600u;
  std::array<float, 4> background_rgba = {0.0f, 0.0f, 0.0f, 0.0f};

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    archive(self.width,
            self.height,
            self.fps_numerator,
            self.fps_denominator,
            self.duration_frames,
            self.background_rgba);
  }
};

struct OnionSkinDefaults {
  friend zpp::serializer::access;

  std::uint32_t enabled = 0u;
  std::uint32_t previous_count = 2u;
  std::uint32_t next_count = 2u;
  std::uint32_t sampling = 1u;
  std::uint32_t color_mode = 2u;
  std::uint32_t opacity_levels_enabled = 1u;
  float opacity_start = 0.8f;
  float opacity_step = 0.4f;
  std::array<float, 4> previous_tint_rgba = {0.0f, 0.0f, 1.0f, 1.0f};
  std::array<float, 4> next_tint_rgba = {1.0f, 0.0f, 0.0f, 1.0f};

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    archive(self.enabled,
            self.previous_count,
            self.next_count,
            self.sampling,
            self.color_mode,
            self.opacity_levels_enabled,
            self.opacity_start,
            self.opacity_step,
            self.previous_tint_rgba,
            self.next_tint_rgba);
  }
};

struct ExposureDefaults {
  friend zpp::serializer::access;

  std::uint32_t creation_mode = 0u;
  std::uint32_t fixed_exposure_length = 2u;
  std::uint32_t pre_behavior = 0u;
  std::uint32_t post_behavior = 0u;

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    archive(self.creation_mode,
            self.fixed_exposure_length,
            self.pre_behavior,
            self.post_behavior);
  }
};

struct SnapshotV2 {
  friend zpp::serializer::access;

  std::uint32_t version = kContractVersion;
  CompositionDefaults new_project_composition;
  std::array<float, 4> new_composition_background_rgba = {
      0.0f,
      0.0f,
      0.0f,
      0.0f,
  };
  OnionSkinDefaults onion_skin;
  ExposureDefaults exposure;

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    archive(self.version,
            self.new_project_composition,
            self.new_composition_background_rgba,
            self.onion_skin,
            self.exposure);
  }
};

inline constexpr SnapshotV2 kDefaultsV2{};

inline constexpr std::uint32_t kCompositionWidth =
    kDefaultsV2.new_project_composition.width;
inline constexpr std::uint32_t kCompositionHeight =
    kDefaultsV2.new_project_composition.height;
inline constexpr std::uint32_t kCompositionFpsNumerator =
    kDefaultsV2.new_project_composition.fps_numerator;
inline constexpr std::uint32_t kCompositionFpsDenominator =
    kDefaultsV2.new_project_composition.fps_denominator;
inline constexpr std::uint32_t kCompositionDurationFrames =
    kDefaultsV2.new_project_composition.duration_frames;

inline constexpr std::array<float, 4> kProjectBackgroundRgba =
    kDefaultsV2.new_project_composition.background_rgba;
inline constexpr std::array<float, 4> kNewCompositionBackgroundRgba =
    kDefaultsV2.new_composition_background_rgba;

inline constexpr bool kOnionEnabled = kDefaultsV2.onion_skin.enabled != 0u;
inline constexpr std::uint32_t kOnionPreviousCount =
    kDefaultsV2.onion_skin.previous_count;
inline constexpr std::uint32_t kOnionNextCount =
    kDefaultsV2.onion_skin.next_count;
inline constexpr std::uint32_t kOnionSampling =
    kDefaultsV2.onion_skin.sampling;
inline constexpr std::uint32_t kOnionColorMode =
    kDefaultsV2.onion_skin.color_mode;
inline constexpr bool kOnionOpacityLevelsEnabled =
    kDefaultsV2.onion_skin.opacity_levels_enabled != 0u;
inline constexpr float kOnionOpacityStart = kDefaultsV2.onion_skin.opacity_start;
inline constexpr float kOnionOpacityStep = kDefaultsV2.onion_skin.opacity_step;
inline constexpr std::array<float, 4> kOnionPreviousTintRgba =
    kDefaultsV2.onion_skin.previous_tint_rgba;
inline constexpr std::array<float, 4> kOnionNextTintRgba =
    kDefaultsV2.onion_skin.next_tint_rgba;

inline constexpr std::uint32_t kExposureCreationMode =
    kDefaultsV2.exposure.creation_mode;
inline constexpr std::uint32_t kFixedExposureLength =
    kDefaultsV2.exposure.fixed_exposure_length;
inline constexpr std::uint32_t kPreBehavior = kDefaultsV2.exposure.pre_behavior;
inline constexpr std::uint32_t kPostBehavior = kDefaultsV2.exposure.post_behavior;

}  // namespace AnimationAPP::EngineDefaults
