#pragma once

#include "project/effect.h"
#include "project/frame_range.h"

#include <array>
#include <cstdint>
#include <limits>
#include <string>
#include <type_traits>
#include <vector>

namespace zpp::serializer {
class access;
}

namespace AnimationAPP {

enum class LayerKind : std::uint8_t {
  Raster = 0u,
  Image = 1u,
  Video = 2u,
  Text = 3u,
  Shape = 4u,
  Adjustment = 5u,
  Audio = 6u,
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

struct Layer {
  friend zpp::serializer::access;

  std::uint32_t id = 0u;
  std::string name;
  LayerKind kind = LayerKind::Raster;
  bool visible = true;
  float opacity = 1.0f;
  LayerTransform transform;
  FrameRange frame_range;
  std::uint32_t payload_index =
      (std::numeric_limits<std::uint32_t>::max)();
  std::uint64_t render_revision = 0u;
  std::uint64_t transform_revision = 0u;
  std::uint64_t content_revision = 0u;
  std::uint64_t mask_stack_revision = 0u;
  EffectStack effect_stack;

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    archive(self.id, self.name);

    std::uint8_t kind = static_cast<std::uint8_t>(self.kind);
    std::uint8_t visible = self.visible ? 1u : 0u;
    archive(
        kind,
        visible,
        self.opacity,
        self.transform,
        self.frame_range,
        self.payload_index,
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

struct RasterLayer {
  friend zpp::serializer::access;

  struct RasterFrameExposure {
    friend zpp::serializer::access;

    std::int64_t frame_index = 0;
    std::uint32_t raster_payload_index =
        (std::numeric_limits<std::uint32_t>::max)();

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
      archive(self.frame_index, self.raster_payload_index);
    }
  };

  std::uint32_t layer_id = 0u;
  std::uint32_t width = 0u;
  std::uint32_t height = 0u;
  std::uint32_t payload_token =
      (std::numeric_limits<std::uint32_t>::max)();
  std::vector<RasterFrameExposure> exposures;

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    archive(
        self.layer_id,
        self.width,
        self.height,
        self.payload_token,
        self.exposures);
  }
};

const RasterLayer::RasterFrameExposure* find_raster_exposure(
    const RasterLayer& layer,
    FrameTime frame);

}  // namespace AnimationAPP
