#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace AnimationAPP {

enum class BlendMode : std::uint32_t {
  Normal = 0u,
  Dissolve,
  Darken,
  Multiply,
  ColorBurn,
  LinearBurn,
  DarkerColor,
  Lighten,
  Screen,
  ColorDodge,
  LinearDodge,
  LighterColor,
  Overlay,
  SoftLight,
  HardLight,
  VividLight,
  LinearLight,
  PinLight,
  HardMix,
  Difference,
  Exclusion,
  Subtract,
  Divide,
  Hue,
  Saturation,
  Color,
  Luminosity,
  Count,
};

inline constexpr std::array<const char*, static_cast<std::size_t>(BlendMode::Count)>
    kBlendModeNames = {
        "Normal",
        "Dissolve",
        "Darken",
        "Multiply",
        "Color Burn",
        "Linear Burn",
        "Darker Color",
        "Lighten",
        "Screen",
        "Color Dodge",
        "Linear Dodge (Add)",
        "Lighter Color",
        "Overlay",
        "Soft Light",
        "Hard Light",
        "Vivid Light",
        "Linear Light",
        "Pin Light",
        "Hard Mix",
        "Difference",
        "Exclusion",
        "Subtract",
        "Divide",
        "Hue",
        "Saturation",
        "Color",
        "Luminosity",
    };

inline constexpr std::size_t blend_mode_count() {
  return kBlendModeNames.size();
}

inline constexpr bool is_supported_blend_mode(BlendMode mode) {
  return static_cast<std::size_t>(mode) < blend_mode_count();
}

inline constexpr const char* blend_mode_name(BlendMode mode) {
  return is_supported_blend_mode(mode)
      ? kBlendModeNames[static_cast<std::size_t>(mode)]
      : "Unknown";
}

}  // namespace AnimationAPP
