#pragma once
#include "common/blend_mode.h"
#include "parameter_curve.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cmath>
#include <glm.hpp>
#include <string>
#include <type_traits>
#include <vector>

namespace zpp::serializer {
class access;
}

namespace AnimationAPP {

enum class BrushType {
  Standard, // Procedural Circle (current)
  Texture,  // Bitmap tip as coverage mask or source color
  Smudge,   // Canvas-sampling smudge brush
  Blur,     // Canvas-sampling local blur brush
  Eraser,   // Alpha-removing coverage brush
  Liquify,  // Canvas-sampling liquify deformation brush
  Fill,     // One-shot bucket fill on pointer down (no stroke pipeline)
};

enum class BrushTipColorMode : int {
  BrushColor = 0,
  SourceImage = 1,
};

enum class SmudgeMode : int {
  Smear = 0,   // Directional live smear from behind the dab
  Blender = 2,     // Soft short-trail blend for low-contrast smudging
  KritaSmear = 3,  // Previous-dab source smear with independent color rate
  KritaDull = 4,   // Weighted average source color with independent color rate
};

enum class LiquifyMode : int {
  Push = 0,
  TwirlClockwise,
  TwirlCounterClockwise,
  Pucker,
  Bloat,
};

/**
 * @brief Brush settings for painting operations
 */
enum class InputSource : int { Constant = 0, Pressure, Speed, Tilt, Random };

enum class DabShape : int { Ellipse = 0, Rect, Superellipse, Spikes };

enum class RotationMode : int {
  Fixed = 0,
  Random,
  StrokeDirection,
  DrawingAngle,
  Ascension
};

// Layer selection mode for animated brushes (texture arrays)
enum class LayerSelectionMode : int {
  Random,      // Random layer per stamp
  Incremental, // Cycle through layers sequentially
  Pressure,    // Layer based on pressure value
  Velocity,    // Layer based on stroke speed
  Angular      // Layer based on stroke angle
};

/**
 * @brief Dimension info for GIH (GIMP Image Hose) brushes
 */
struct GIHDimensionInfo {
  int rank = 0; // Number of cells in this dimension (size)
  LayerSelectionMode selection = LayerSelectionMode::Random;
};

// Internal scratch buffer accumulation mode
enum class AccumulationMode : int {
  Normal = 0,    // GL_ONE, GL_ONE; GL_FUNC_ADD; coverage clamped
  SmoothAdditive, // LogSumExp - allows colors to slightly accumulate; no
                 // clamping
  SweptSoftMask  // Analytic swept scalar coverage mask; max-composited in R16F scratch
};

// Masking brush composite operations (matches Krita)
enum class MaskCompositeOp : int {
  Multiply = 0, // Default: mask multiplies main brush
  Subtract,     // Mask subtracts from main brush
  Intersect,    // Only where both brushes overlap
};

/**
 * @brief Defines how a parameter reacts to input
 */
struct ParameterSettings {
  friend zpp::serializer::access;

  float baseValue;      // The "slider" value
  InputSource source;   // What controls it
  float minFactor;      // Minimal multiplier (e.g., 0.0 to 1.0) when input is 0
  ParameterCurve curve; // Custom curve mapping input to output

  ParameterSettings(float val = 0.0f, InputSource src = InputSource::Constant)
      : baseValue(val), source(src), minFactor(0.0f),
        curve(ParameterCurve::linear()) {}

  // Helper to calculate final value
  float compute(float inputNormalized) const {
    if (source == InputSource::Constant)
      return baseValue;

    // Ensure input is valid [0, 1] range
    float safeInput = (inputNormalized < 0.0f)
                          ? 0.0f
                          : ((inputNormalized > 1.0f) ? 1.0f : inputNormalized);

    // Apply curve transformation
    float inputCurved = curve.evaluate(safeInput);

    float factor = minFactor + (1.0f - minFactor) * inputCurved;

    return baseValue * factor;
  }

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    archive(self.baseValue);
    std::uint32_t source = static_cast<std::uint32_t>(self.source);
    archive(source);
    if constexpr (!std::is_const_v<std::remove_reference_t<Self>>) {
      self.source = static_cast<InputSource>(source);
    }
    archive(self.minFactor, self.curve);
  }
};

struct FadeSettings {
  friend zpp::serializer::access;

  float start;
  float end;
  float fadeDistance;
  bool forceFadeOut;

  FadeSettings()
      : start(1.0f), end(1.0f),
        fadeDistance(3.0f) // Default: fade over 3x brush diameter
        ,
        forceFadeOut(false) {}
  /**
   * @brief Constructor with parameters
   * @param s Start multiplier (0.01-2.0)
   * @param e End multiplier (0.01-2.0)
   * @param distMult Fade distance as multiplier of brush size
   * @param force Whether to force fade out at stroke end
   */
  FadeSettings(float s, float e, float distMult, bool force)
      : start(s), end(e), fadeDistance(distMult), forceFadeOut(force) {}

  bool isDefault() const {
    return std::abs(start - 1.0f) < 0.001f && std::abs(end - 1.0f) < 0.001f &&
           std::abs(fadeDistance - 3.0f) < 0.001f && !forceFadeOut;
  }

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    archive(self.start, self.end, self.fadeDistance);
    std::uint8_t force_fade_out = self.forceFadeOut ? 1u : 0u;
    archive(force_fade_out);
    if constexpr (!std::is_const_v<std::remove_reference_t<Self>>) {
      self.forceFadeOut = force_fade_out != 0u;
    }
  }
};

/**
 * @brief Mirror settings for brush stamp flipping (Krita-style)
 */
struct MirrorSettings {
  friend zpp::serializer::access;

  bool horizontalEnabled = false; // Enable horizontal flip
  bool verticalEnabled = false;   // Enable vertical flip
  ParameterSettings sensor;       // Dynamic mirror probability (0-1)

  MirrorSettings() : sensor(1.0f, InputSource::Constant) {}

  bool isDefault() const { return !horizontalEnabled && !verticalEnabled; }

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    std::uint8_t horizontal_enabled = self.horizontalEnabled ? 1u : 0u;
    std::uint8_t vertical_enabled = self.verticalEnabled ? 1u : 0u;
    archive(horizontal_enabled, vertical_enabled);
    if constexpr (!std::is_const_v<std::remove_reference_t<Self>>) {
      self.horizontalEnabled = horizontal_enabled != 0u;
      self.verticalEnabled = vertical_enabled != 0u;
    }
    archive(self.sensor);
  }
};

/**
 * @brief Scatter settings for brush stamp displacement (Krita-style)
 */
struct ScatterSettings {
  friend zpp::serializer::access;

  bool axisX = true;        // Scatter along X axis
  bool axisY = true;        // Scatter along Y axis
  ParameterSettings amount; // Scatter amount as factor of brush size

  ScatterSettings() : amount(0.0f, InputSource::Constant) {}

  bool isDefault() const {
    // Default if amount is 0 (no scatter)
    return std::abs(amount.baseValue) < 0.001f;
  }

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    std::uint8_t axis_x = self.axisX ? 1u : 0u;
    std::uint8_t axis_y = self.axisY ? 1u : 0u;
    archive(axis_x, axis_y);
    if constexpr (!std::is_const_v<std::remove_reference_t<Self>>) {
      self.axisX = axis_x != 0u;
      self.axisY = axis_y != 0u;
    }
    archive(self.amount);
  }
};

/**
 * @brief HSV color dynamics for brush strokes (Krita-style)
 */
struct ColorDynamics {
  friend zpp::serializer::access;

  ParameterSettings hue;        // Hue shift (-1 to 1, wraps)
  ParameterSettings saturation; // Saturation shift (-1 to 1)
  ParameterSettings value;      // Value/brightness shift (-1 to 1)

  bool pressureHue = false;        // Use pressure for hue
  bool pressureSaturation = false; // Use pressure for saturation
  bool pressureValue = false;      // Use pressure for value

  ColorDynamics()
      : hue(0.0f, InputSource::Constant),
        saturation(0.0f, InputSource::Constant),
        value(0.0f, InputSource::Constant) {}

  bool isDefault() const {
    return std::abs(hue.baseValue) < 0.001f &&
           std::abs(saturation.baseValue) < 0.001f &&
           std::abs(value.baseValue) < 0.001f && !pressureHue &&
           !pressureSaturation && !pressureValue;
  }

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    archive(self.hue, self.saturation, self.value);
    std::uint8_t pressure_hue = self.pressureHue ? 1u : 0u;
    std::uint8_t pressure_saturation = self.pressureSaturation ? 1u : 0u;
    std::uint8_t pressure_value = self.pressureValue ? 1u : 0u;
    archive(pressure_hue, pressure_saturation, pressure_value);
    if constexpr (!std::is_const_v<std::remove_reference_t<Self>>) {
      self.pressureHue = pressure_hue != 0u;
      self.pressureSaturation = pressure_saturation != 0u;
      self.pressureValue = pressure_value != 0u;
    }
  }
};

/**
 * @brief Color mixing settings for canvas interaction (Krita-style)
 */
struct ColorMixSettings {
  friend zpp::serializer::access;

  ParameterSettings darken; // Darken stroke based on canvas value
  ParameterSettings mix;    // Mix brush color with canvas color

  bool pressureDarken = false; // Use pressure for darkening
  bool pressureMix = false;    // Use pressure for mixing

  ColorMixSettings()
      : darken(0.0f, InputSource::Constant), mix(0.0f, InputSource::Constant) {}

  bool isDefault() const {
    return std::abs(darken.baseValue) < 0.001f &&
           std::abs(mix.baseValue) < 0.001f && !pressureDarken && !pressureMix;
  }

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    archive(self.darken, self.mix);
    std::uint8_t pressure_darken = self.pressureDarken ? 1u : 0u;
    std::uint8_t pressure_mix = self.pressureMix ? 1u : 0u;
    archive(pressure_darken, pressure_mix);
    if constexpr (!std::is_const_v<std::remove_reference_t<Self>>) {
      self.pressureDarken = pressure_darken != 0u;
      self.pressureMix = pressure_mix != 0u;
    }
  }
};

/**
 * @brief Smudge settings for canvas pickup and smear behavior
 */
struct SmudgeSettings {
  friend zpp::serializer::access;

  SmudgeMode mode = SmudgeMode::Smear;
  ParameterSettings pickup;     // Canvas contamination amount
  ParameterSettings length;     // Backward sampling distance
  ParameterSettings radius;     // Local sample footprint
  ParameterSettings colorBlend; // Blend sampled color with brush color

  SmudgeSettings()
      : pickup(0.0f, InputSource::Constant),
        length(0.35f, InputSource::Constant),
        radius(0.45f, InputSource::Constant),
        colorBlend(0.0f, InputSource::Constant) {}

  bool isDefault() const {
    return mode == SmudgeMode::Smear &&
           std::abs(pickup.baseValue) < 0.001f &&
           std::abs(length.baseValue - 0.35f) < 0.001f &&
           std::abs(radius.baseValue - 0.45f) < 0.001f &&
           std::abs(colorBlend.baseValue) < 0.001f;
  }

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    std::uint32_t mode = static_cast<std::uint32_t>(self.mode);
    archive(mode);
    if constexpr (!std::is_const_v<std::remove_reference_t<Self>>) {
      switch (static_cast<SmudgeMode>(mode)) {
        case SmudgeMode::Smear:
        case SmudgeMode::Blender:
        case SmudgeMode::KritaSmear:
        case SmudgeMode::KritaDull:
          self.mode = static_cast<SmudgeMode>(mode);
          break;
        default:
          self.mode = SmudgeMode::Smear;
          break;
      }
    }
    archive(self.pickup, self.length, self.radius, self.colorBlend);
  }
};

/**
 * @brief Blur settings for invisible canvas-filter brush behavior
 */
struct BlurSettings {
  friend zpp::serializer::access;

  ParameterSettings strength; // Blend amount from source color to blurred color
  ParameterSettings radius;   // Local blur footprint relative to dab size

  BlurSettings()
      : strength(0.75f, InputSource::Constant),
        radius(0.45f, InputSource::Constant) {}

  bool isDefault() const {
    return std::abs(strength.baseValue - 0.75f) < 0.001f &&
           std::abs(radius.baseValue - 0.45f) < 0.001f;
  }

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    archive(self.strength, self.radius);
  }
};

struct LiquifySettings {
  friend zpp::serializer::access;

  LiquifyMode mode = LiquifyMode::Push;
  ParameterSettings strength;
  ParameterSettings radius;

  LiquifySettings()
      : strength(0.75f, InputSource::Constant),
        radius(0.45f, InputSource::Constant) {}

  bool isDefault() const {
    return mode == LiquifyMode::Push &&
           std::abs(strength.baseValue - 0.75f) < 0.001f &&
           std::abs(radius.baseValue - 0.45f) < 0.001f;
  }

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    std::uint32_t mode = static_cast<std::uint32_t>(self.mode);
    archive(mode, self.strength, self.radius);
    if constexpr (!std::is_const_v<std::remove_reference_t<Self>>) {
      switch (static_cast<LiquifyMode>(mode)) {
        case LiquifyMode::Push:
        case LiquifyMode::TwirlClockwise:
        case LiquifyMode::TwirlCounterClockwise:
        case LiquifyMode::Pucker:
        case LiquifyMode::Bloat:
          self.mode = static_cast<LiquifyMode>(mode);
          break;
        default:
          self.mode = LiquifyMode::Push;
          break;
      }
    }
  }
};

/**
 * @brief Bucket fill settings for one-shot click-to-fill pointer behavior.
 *
 * `Fill` is not a stroke. Pointer DOWN triggers a single flood-fill on the
 * active raster layer; MOVE/UP/CANCEL are ignored. The matched region is
 * replaced with `BrushSettings.color`.
 */
struct FillSettings {
  friend zpp::serializer::access;

  // 0.0 = exact RGBA match, 1.0 = match anything. Compared as
  // sum of squared per-channel differences against tolerance*4.
  float tolerance = 0.0f;
  // true = 4-connected region under the seed pixel; false = replace every
  // matching pixel on the layer.
  bool contiguous = true;

  FillSettings() = default;

  bool isDefault() const {
    return std::abs(tolerance) < 0.001f && contiguous;
  }

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    archive(self.tolerance);
    std::uint8_t contiguous = self.contiguous ? 1u : 0u;
    archive(contiguous);
    if constexpr (!std::is_const_v<std::remove_reference_t<Self>>) {
      self.contiguous = contiguous != 0u;
    }
  }
};

/**
 * @brief Airbrush settings for time-based accumulation (Krita-style)
 */
struct AirbrushSettings {
  friend zpp::serializer::access;

  bool enabled = false;       // Enable airbrush mode
  float rate = 20.0f;         // Stamps per second when stationary
  bool ignoreSpacing = false; // Continue adding stamps without movement

  AirbrushSettings() = default;

  bool isDefault() const {
    return !enabled; // If disabled, treat as default
  }

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    std::uint8_t enabled = self.enabled ? 1u : 0u;
    std::uint8_t ignore_spacing = self.ignoreSpacing ? 1u : 0u;
    archive(enabled, self.rate, ignore_spacing);
    if constexpr (!std::is_const_v<std::remove_reference_t<Self>>) {
      self.enabled = enabled != 0u;
      self.ignoreSpacing = ignore_spacing != 0u;
    }
  }
};

/**
 * @brief Precision settings for fine-grained brush behavior control
 * (Krita-style)
 *
 * Controls how the brush engine handles rapid input changes to produce
 * smoother, more predictable results.
 */
struct PrecisionSettings {
  friend zpp::serializer::access;

  // Maximum pressure delta per stamp (0-1 range)
  // When pressure changes rapidly, this limits how much it can change per stamp
  // Lower values = smoother pressure transitions
  float maxPressureDelta = 1.0f;

  // Automatic spacing mode: add extra stamps in areas with rapid direction
  // changes
  bool autoSmoothing = false;

  // Anti-aliasing level for stamp edges (0 = none, 1 = max)
  float antiAliasing = 0.5f;

  // Weighted smoothing uses position-based smoothing for high-precision tablets
  bool useWeightedSmoothing = false;

  PrecisionSettings() = default;

  bool isDefault() const {
    return std::abs(maxPressureDelta - 1.0f) < 0.001f && !autoSmoothing &&
           std::abs(antiAliasing - 0.5f) < 0.001f && !useWeightedSmoothing;
  }

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    std::uint8_t auto_smoothing = self.autoSmoothing ? 1u : 0u;
    std::uint8_t use_weighted_smoothing = self.useWeightedSmoothing ? 1u : 0u;
    archive(
        self.maxPressureDelta,
        auto_smoothing,
        self.antiAliasing,
        use_weighted_smoothing);
    if constexpr (!std::is_const_v<std::remove_reference_t<Self>>) {
      self.autoSmoothing = auto_smoothing != 0u;
      self.useWeightedSmoothing = use_weighted_smoothing != 0u;
    }
  }
};

/**
 * @brief Masking brush settings (Krita's "Brush Tip: Masked Brush" feature)
 *
 * A masking brush is a secondary texture that modulates the main brush tip,
 * adding organic edge variation or texture effects.
 */
struct MaskingBrushSettings {
  friend zpp::serializer::access;

  bool enabled = false; // Enable masking brush
  MaskCompositeOp compositeOp =
      MaskCompositeOp::Multiply; // How mask combines with main brush
  float masterSizeCoeff = 1.0f;  // Size relative to main brush
  bool useMasterSize = true;     // Scale with main brush size
  LayerSelectionMode maskLayerSelection = LayerSelectionMode::Random;

  // Independent dynamics for masking brush
  ParameterSettings maskSize;
  ParameterSettings maskOpacity;
  ParameterSettings maskFlow;
  ParameterSettings maskRotation;
  ParameterSettings maskScatter;
  ParameterSettings maskRatio;

  float maskAngle = 0.0f;    // Base angle in radians
  // Serialized for UI/preset parity. Current renderer modulates each main
  // stamp with the mask, so separate mask-stamp cadence is deferred.
  float maskSpacing = 0.25f;

  // Pressure flags for mask dynamics
  bool pressureSize = false;
  bool pressureRotation = false;
  bool pressureScatter = false;
  bool pressureRatio = false;
  bool pressureMirror = false;

  MirrorSettings maskMirror;

  MaskingBrushSettings()
      : maskSize(1.0f, InputSource::Constant),
        maskOpacity(1.0f, InputSource::Constant),
        maskFlow(1.0f, InputSource::Constant),
        maskRotation(0.0f, InputSource::Constant),
        maskScatter(0.0f, InputSource::Constant),
        maskRatio(1.0f, InputSource::Constant) {}

  bool isDefault() const {
    return !enabled; // If disabled, treat as default
  }

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    std::uint8_t enabled = self.enabled ? 1u : 0u;
    std::uint32_t composite_op = static_cast<std::uint32_t>(self.compositeOp);
    std::uint8_t use_master_size = self.useMasterSize ? 1u : 0u;
    std::uint32_t mask_layer_selection =
        static_cast<std::uint32_t>(self.maskLayerSelection);
    archive(
        enabled,
        composite_op,
        self.masterSizeCoeff,
        use_master_size,
        mask_layer_selection);
    archive(
        self.maskSize,
        self.maskOpacity,
        self.maskFlow,
        self.maskRotation,
        self.maskScatter,
        self.maskRatio,
        self.maskAngle,
        self.maskSpacing);
    std::uint8_t pressure_size = self.pressureSize ? 1u : 0u;
    std::uint8_t pressure_rotation = self.pressureRotation ? 1u : 0u;
    std::uint8_t pressure_scatter = self.pressureScatter ? 1u : 0u;
    std::uint8_t pressure_ratio = self.pressureRatio ? 1u : 0u;
    std::uint8_t pressure_mirror = self.pressureMirror ? 1u : 0u;
    archive(
        pressure_size,
        pressure_rotation,
        pressure_scatter,
        pressure_ratio,
        pressure_mirror);
    if constexpr (!std::is_const_v<std::remove_reference_t<Self>>) {
      self.enabled = enabled != 0u;
      self.compositeOp = static_cast<MaskCompositeOp>(composite_op);
      self.useMasterSize = use_master_size != 0u;
      self.maskLayerSelection =
          static_cast<LayerSelectionMode>(mask_layer_selection);
      self.pressureSize = pressure_size != 0u;
      self.pressureRotation = pressure_rotation != 0u;
      self.pressureScatter = pressure_scatter != 0u;
      self.pressureRatio = pressure_ratio != 0u;
      self.pressureMirror = pressure_mirror != 0u;
    }
    archive(self.maskMirror);
  }
};

/**
 * @brief Extended UBO layout for brush settings passed to shaders
 */
struct alignas(16) BrushSettingsLayout {
  glm::vec4 bufferUniformColor;      // Offset 0  (16 bytes)
  float bufferUniformStrokeOpacity;  // Offset 16 (4 bytes)
  float bufferUniformSharpness;      // Offset 20 (4 bytes)
  float bufferUniformHardness;       // Offset 24 (4 bytes)
  int bufferUniformMode;             // Offset 28 (4 bytes)
  int bufferUniformAccumulationMode; // Offset 32 (4 bytes)

  // Extended parameters
  float bufferUniformSoftness;           // Offset 36 (4 bytes)
  float bufferUniformSharpnessThreshold; // Offset 40 (4 bytes)
  float bufferUniformAntiAliasing;       // Offset 44 (4 bytes)
  alignas(16) glm::vec4 bufferUniformTipShape0; // x=hfade,y=vfade,z=density,w=randomness
  alignas(16) glm::vec4 bufferUniformTipShape1; // x=superellipsePower,y=spikeCount,z=spikeDepth,w=dabShape

  bool operator==(const BrushSettingsLayout &other) const {
    return bufferUniformColor == other.bufferUniformColor &&
           std::abs(bufferUniformStrokeOpacity -
                    other.bufferUniformStrokeOpacity) < 0.001f &&
           std::abs(bufferUniformSharpness - other.bufferUniformSharpness) <
               0.001f &&
           std::abs(bufferUniformHardness - other.bufferUniformHardness) <
               0.001f &&
           bufferUniformMode == other.bufferUniformMode &&
           bufferUniformAccumulationMode ==
               other.bufferUniformAccumulationMode &&
           std::abs(bufferUniformSoftness - other.bufferUniformSoftness) <
               0.001f &&
           std::abs(bufferUniformSharpnessThreshold -
                    other.bufferUniformSharpnessThreshold) < 0.001f &&
           std::abs(bufferUniformAntiAliasing -
                    other.bufferUniformAntiAliasing) < 0.001f &&
           glm::all(glm::lessThan(
               glm::abs(bufferUniformTipShape0 - other.bufferUniformTipShape0),
               glm::vec4(0.001f))) &&
           glm::all(glm::lessThan(
               glm::abs(bufferUniformTipShape1 - other.bufferUniformTipShape1),
               glm::vec4(0.001f)));
  }

  bool operator!=(const BrushSettingsLayout &other) const {
    return !(*this == other);
  }
};

static_assert(alignof(BrushSettingsLayout) == 16,
              "BrushSettingsLayout must keep std140 block alignment");
static_assert(sizeof(BrushSettingsLayout) == 80,
              "BrushSettingsLayout must match the std140 shader block size");
static_assert(offsetof(BrushSettingsLayout, bufferUniformColor) == 0);
static_assert(offsetof(BrushSettingsLayout, bufferUniformStrokeOpacity) == 16);
static_assert(offsetof(BrushSettingsLayout, bufferUniformSharpness) == 20);
static_assert(offsetof(BrushSettingsLayout, bufferUniformHardness) == 24);
static_assert(offsetof(BrushSettingsLayout, bufferUniformMode) == 28);
static_assert(offsetof(BrushSettingsLayout, bufferUniformAccumulationMode) == 32);
static_assert(offsetof(BrushSettingsLayout, bufferUniformSoftness) == 36);
static_assert(offsetof(BrushSettingsLayout, bufferUniformSharpnessThreshold) == 40);
static_assert(offsetof(BrushSettingsLayout, bufferUniformAntiAliasing) == 44);
static_assert(offsetof(BrushSettingsLayout, bufferUniformTipShape0) == 48);
static_assert(offsetof(BrushSettingsLayout, bufferUniformTipShape1) == 64);

/**
 * @brief Complete brush settings for painting operations
 *
 * Extended to support Krita-style brush parameters including:
 * - Dynamic parameters with curves (size, opacity, flow, hardness, spacing,
 * etc.)
 * - Masking brush system
 * - Color dynamics (HSV shifts, darken, mix)
 * - Scatter and mirror effects
 * - Airbrush mode
 */
struct BrushSettings {
  friend zpp::serializer::access;

  std::string name;
  BlendMode blendMode; // Brush blend mode
  BrushType type;      // Procedural or texture

  float textureScale = 1.0f; // Texture scale factor (Krita: 0.1 - 10.0)

  // === Asset URIs (for URI-based loading) ===
  std::string
      brushTipURI;     // e.g., "resources://graphite_grain" or "uid://abc123"
  std::string maskURI; // Same format, for masking brush texture
  BrushTipColorMode tipColorMode = BrushTipColorMode::BrushColor;

  // === Core Dynamic Parameters ===
  ParameterSettings size;
  ParameterSettings opacity;
  ParameterSettings flow;
  ParameterSettings hardness;  // Dynamic edge hardness (was static float)
  ParameterSettings sharpness; // Dynamic sharpness (was static float)
  ParameterSettings spacing;   // Dynamic spacing (was static float)
  ParameterSettings ratio;     // Dynamic aspect ratio (replaces roundness)
  ParameterSettings softness;  // Brush softness/falloff
  DabShape dabShape = DabShape::Ellipse;
  float hfade = 1.0f;
  float vfade = 1.0f;
  float density = 1.0f;
  float randomness = 0.0f;
  float superellipsePower = 2.0f;
  float spikeCount = 5.0f;
  float spikeDepth = 0.5f;
  float dabsPerBasicRadius = 0.0f;
  float dabsPerActualRadius = 0.0f;
  float dabsPerSecond = 0.0f;
  float rotationSmoothingSeconds = 0.0f;

  float sharpnessThreshold = 0.0f; // Edge cutoff threshold (Krita: 0-100)

  // === Rotation ===
  float angle; // Base rotation angle in radians
  RotationMode rotationMode;
  ParameterSettings rotationAmount; // Dynamic rotation multiplier

  // === Scatter (replaces dynamics.positionJitter) ===
  ScatterSettings scatter;

  // === Mirror ===
  MirrorSettings mirror;

  // === Accumulation ===
  AccumulationMode accumulationMode;

  // === Masking Brush ===
  MaskingBrushSettings maskingBrush;

  // === Color Dynamics ===
  ColorDynamics colorDynamics;
  ColorMixSettings colorMix;
  SmudgeSettings smudge;
  BlurSettings blur;
  LiquifySettings liquify;

  // === Airbrush ===
  AirbrushSettings airbrush;

  // === Precision ===
  PrecisionSettings precision;

  // === Stroke Appearance ===
  glm::vec4 color;
  float smoothing;

  // === Stroke Fade (IbisPaint-style) ===
  FadeSettings sizeFade;
  FadeSettings opacityFade;

  // === Fill (bucket tool) ===
  FillSettings fill;

  BrushSettings()
      : name("Default Brush"), blendMode(BlendMode::Normal),
        type(BrushType::Standard), textureScale(1.0f),
        tipColorMode(BrushTipColorMode::BrushColor),
        // Core parameters
        size(20.0f, InputSource::Pressure),
        opacity(1.0f, InputSource::Constant), flow(1.0f, InputSource::Constant),
        hardness(1.0f, InputSource::Constant),
        sharpness(8.0f, InputSource::Constant),
        spacing(0.1f, InputSource::Constant),
        ratio(1.0f, InputSource::Constant),
        softness(0.0f, InputSource::Constant), dabShape(DabShape::Ellipse),
        hfade(1.0f), vfade(1.0f), density(1.0f), randomness(0.0f),
        superellipsePower(2.0f), spikeCount(5.0f), spikeDepth(0.5f),
        dabsPerBasicRadius(0.0f), dabsPerActualRadius(0.0f),
        dabsPerSecond(0.0f), rotationSmoothingSeconds(0.0f),
        sharpnessThreshold(0.0f)
        // Rotation
        ,
        angle(0.0f), rotationMode(RotationMode::Fixed),
        rotationAmount(1.0f, InputSource::Constant)
        // Accumulation
        ,
        accumulationMode(AccumulationMode::Normal)
        ,
        liquify()
        // Appearance
        ,
        color(0.0f, 0.0f, 0.0f, 1.0f), smoothing(0.0f) {
    // Default pressure sensitivity for size
    size.minFactor = 0.0f;
  }

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    archive(self.name);
    std::uint32_t blend_mode = static_cast<std::uint32_t>(self.blendMode);
    std::uint32_t brush_type = static_cast<std::uint32_t>(self.type);
    archive(blend_mode, brush_type);
    std::uint32_t tip_color_mode =
        static_cast<std::uint32_t>(self.tipColorMode);
    archive(self.textureScale, self.brushTipURI, self.maskURI, tip_color_mode);
    archive(
        self.size,
        self.opacity,
        self.flow,
        self.hardness,
        self.sharpness,
        self.spacing,
        self.ratio,
        self.softness);
    std::uint32_t dab_shape = static_cast<std::uint32_t>(self.dabShape);
    archive(
        dab_shape,
        self.hfade,
        self.vfade,
        self.density,
        self.randomness,
        self.superellipsePower,
        self.spikeCount,
        self.spikeDepth,
        self.dabsPerBasicRadius,
        self.dabsPerActualRadius,
        self.dabsPerSecond,
        self.rotationSmoothingSeconds,
        self.sharpnessThreshold,
        self.angle);
    std::uint32_t rotation_mode = static_cast<std::uint32_t>(self.rotationMode);
    archive(rotation_mode);
    archive(self.rotationAmount);
    archive(self.scatter, self.mirror);
    std::uint32_t accumulation_mode =
        static_cast<std::uint32_t>(self.accumulationMode);
    archive(accumulation_mode);
    archive(
        self.maskingBrush,
        self.colorDynamics,
        self.colorMix,
        self.smudge,
        self.blur,
        self.liquify,
        self.airbrush,
        self.precision);

    // Field order here MUST match Dart `BrushSettings.writeTo`
    // (lib/shared/engine/brush_settings/brush_settings.dart): color, smoothing,
    // sizeFade, opacityFade, fill. Mismatching this makes the brush color
    // deserialize into garbage and produces a permanently black brush.
    std::array<float, 4> color_values = {
        self.color.x,
        self.color.y,
        self.color.z,
        self.color.w,
    };
    archive(color_values);
    if constexpr (!std::is_const_v<std::remove_reference_t<Self>>) {
      self.blendMode = static_cast<BlendMode>(blend_mode);
      self.type = static_cast<BrushType>(brush_type);
      self.tipColorMode = static_cast<BrushTipColorMode>(tip_color_mode);
      self.rotationMode = static_cast<RotationMode>(rotation_mode);
      self.dabShape = static_cast<DabShape>(dab_shape);
      self.accumulationMode =
          static_cast<AccumulationMode>(accumulation_mode);
      self.color = glm::vec4(
          color_values[0], color_values[1], color_values[2], color_values[3]);
    }

    archive(self.smoothing, self.sizeFade, self.opacityFade, self.fill);
  }
};

/**
 * @brief Stroke segment for brush painting
 */
struct StrokePoint {
  glm::vec2 position;
  float pressure;   // 0.0 to 1.0
  glm::vec2 tilt;   // Tilt angles in degrees (X, Y)
  float orientationRadians; // stylus orientation/ascension direction
  float tiltRadians; // stylus tilt inclination in radians
  std::uint32_t inputFlags;
  double timestamp; // Added for speed calc

  StrokePoint(glm::vec2 pos = glm::vec2(0.0f), float p = 1.0f,
              glm::vec2 t = glm::vec2(0.0f, 0.0f),
              float orientation = 0.0f,
              float tilt_rad = 0.0f,
              std::uint32_t flags = 0u,
              double time = 0.0)
      : position(pos),
        pressure(p),
        tilt(t),
        orientationRadians(orientation),
        tiltRadians(tilt_rad),
        inputFlags(flags),
        timestamp(time) {}
};

inline bool uses_source_image_tip_color(const BrushSettings& settings) {
  return settings.type == BrushType::Texture &&
         settings.tipColorMode == BrushTipColorMode::SourceImage;
}

} // namespace AnimationAPP
