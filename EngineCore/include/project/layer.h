#pragma once

#include "core/engine_defaults.h"
#include "project/effect.h"
#include "project/frame_range.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <type_traits>
#include <vector>

namespace zpp::serializer {
class access;
}

namespace AnimationAPP {

using FrameIndex = std::int64_t;
using DrawingId = std::uint64_t;

constexpr DrawingId kInvalidDrawingId =
    (std::numeric_limits<DrawingId>::max)();

enum class LayerKind : std::uint8_t {
  Raster = 0u,
  Image = 1u,
  Video = 2u,
  Text = 3u,
  Shape = 4u,
  Adjustment = 5u,
  Audio = 6u,
  Composition = 7u,
};

enum class PropertyDomain : std::uint8_t {
  LayerTransform = 0u,
  LayerOpacity = 1u,
  LayerEffectParameter = 2u,
  LayerMaskParameter = 3u,
  PaintPayloadContent = 4u,
};

struct PropertyAddress {
  std::uint32_t composition_id = 0u;
  std::uint32_t layer_id = 0u;
  PropertyDomain domain = PropertyDomain::LayerTransform;
  std::uint32_t slot_index = 0u;
  std::uint32_t component_index = 0u;
};

struct LayerTransform {
  friend zpp::serializer::access;

  std::array<float, 2> position = {0.0f, 0.0f};
  std::array<float, 2> scale = {1.0f, 1.0f};
  float rotation_radians = 0.0f;
  std::array<float, 2> anchor = {0.0f, 0.0f};

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    archive(
        self.position, self.scale, self.rotation_radians, self.anchor);
  }
};

struct ExposureSpan {
  friend zpp::serializer::access;

  FrameIndex start = 0;
  FrameIndex length = 1;
  DrawingId drawing_id = kInvalidDrawingId;

  FrameIndex end_exclusive() const {
    return start + length;
  }

  bool contains(FrameTime frame) const {
    return frame.frame_index >= start && frame.frame_index < end_exclusive();
  }

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    archive(self.start, self.length, self.drawing_id);
  }
};

enum class PrePostBehavior : std::uint8_t {
  None = 0u,
  Hold = 1u,
  Loop = 2u,
  PingPong = 3u,
};

enum class ExposureCreationMode : std::uint8_t {
  HoldUntilNext = 0u,
  SingleFrame = 1u,
  FixedExposure = 2u,
  ShiftReplace = 3u,
};

enum class OnionSkinSampling : std::uint8_t {
  ByTimelineFrame = 0u,
  ByDistinctDrawing = 1u,
};

enum class OnionSkinColorMode : std::uint8_t {
  Color = 0u,
  HalfColor = 1u,
  Monochrome = 2u,
};

struct RasterLayerContent {
  friend zpp::serializer::access;

  std::uint32_t width = 0u;
  std::uint32_t height = 0u;
  ExposureCreationMode creation_mode =
      static_cast<ExposureCreationMode>(EngineDefaults::kExposureCreationMode);
  std::uint32_t fixed_exposure_length =
      EngineDefaults::kFixedExposureLength;
  PrePostBehavior pre_behavior =
      static_cast<PrePostBehavior>(EngineDefaults::kPreBehavior);
  PrePostBehavior post_behavior =
      static_cast<PrePostBehavior>(EngineDefaults::kPostBehavior);
  std::uint64_t drawing_token = 1u;
  std::vector<ExposureSpan> exposures;

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    std::uint8_t creation_mode_value =
        static_cast<std::uint8_t>(self.creation_mode);
    std::uint8_t pre_behavior_value =
        static_cast<std::uint8_t>(self.pre_behavior);
    std::uint8_t post_behavior_value =
        static_cast<std::uint8_t>(self.post_behavior);
    archive(
        self.width,
        self.height,
        creation_mode_value,
        self.fixed_exposure_length,
        pre_behavior_value,
        post_behavior_value,
        self.drawing_token,
        self.exposures);
    if constexpr (!std::is_const_v<std::remove_reference_t<Self>>) {
      self.creation_mode =
          static_cast<ExposureCreationMode>(creation_mode_value);
      self.pre_behavior = static_cast<PrePostBehavior>(pre_behavior_value);
      self.post_behavior = static_cast<PrePostBehavior>(post_behavior_value);
    }
  }
};

using RasterLayer = RasterLayerContent;

struct CompositionLayerContent {
  friend zpp::serializer::access;

  std::uint32_t source_composition_id = 0u;

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    archive(self.source_composition_id);
  }
};

struct LayerContent {
  friend zpp::serializer::access;

  RasterLayerContent raster;
  CompositionLayerContent composition;

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    archive(self.raster, self.composition);
  }
};

struct Layer {
  friend zpp::serializer::access;

  std::uint32_t id = 0u;
  std::string name;
  std::uint32_t label_slot = 0u;
  LayerKind kind = LayerKind::Raster;
  bool visible = true;
  bool locked = false;
  float opacity = 1.0f;
  LayerTransform transform;
  FrameRange frame_range;
  LayerContent content;
  std::uint64_t render_revision = 0u;
  std::uint64_t transform_revision = 0u;
  std::uint64_t content_revision = 0u;
  std::uint64_t mask_stack_revision = 0u;
  EffectStack effect_stack;

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    archive(self.id, self.name, self.label_slot);

    std::uint8_t kind = static_cast<std::uint8_t>(self.kind);
    std::uint8_t visible = self.visible ? 1u : 0u;
    archive(
        kind,
        visible,
        self.locked,
        self.opacity,
        self.transform,
        self.frame_range,
        self.content,
        self.render_revision,
        self.transform_revision,
        self.content_revision,
        self.mask_stack_revision,
        self.effect_stack);

    if constexpr (!std::is_const_v<std::remove_reference_t<Self>>) {
      self.kind = static_cast<LayerKind>(kind);
      self.visible = visible != 0u;
    }
  }
};

inline RasterLayerContent* raster_content(Layer& layer) {
  return layer.kind == LayerKind::Raster ? &layer.content.raster : nullptr;
}

inline const RasterLayerContent* raster_content(const Layer& layer) {
  return layer.kind == LayerKind::Raster ? &layer.content.raster : nullptr;
}

inline CompositionLayerContent* composition_content(Layer& layer) {
  return layer.kind == LayerKind::Composition ? &layer.content.composition : nullptr;
}

inline const CompositionLayerContent* composition_content(const Layer& layer) {
  return layer.kind == LayerKind::Composition ? &layer.content.composition : nullptr;
}

enum class ExposureResolveState : std::uint8_t {
  InRange = 0u,
  BeforeRange = 1u,
  AfterRange = 2u,
  NoExposure = 3u,
};

struct RasterDrawingResolveResult {
  DrawingId drawing_id = kInvalidDrawingId;
  std::size_t span_index = (std::numeric_limits<std::size_t>::max)();
  ExposureResolveState state = ExposureResolveState::NoExposure;
};

const ExposureSpan* find_exposure_span(
    const RasterLayer& layer,
    FrameTime frame);
const ExposureSpan* find_raster_exposure(
    const RasterLayer& layer,
    FrameTime frame);
bool resolve_drawing_for_frame(
    const RasterLayer& raster_layer,
    FrameTime frame,
    RasterDrawingResolveResult* out_result);

}  // namespace AnimationAPP
