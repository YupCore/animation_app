#pragma once

#include "common/blend_mode.h"
#include "common/engine_defaults.h"
#include "project/effect.h"
#include "project/frame_range.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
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
  Media = 1u,
  Composition = 2u,
  Audio = 3u,
  Adjustment = 4u,
  Solid = 5u,
};

inline bool is_supported_layer_kind(LayerKind kind) {
  switch (kind) {
    case LayerKind::Raster:
    case LayerKind::Media:
    case LayerKind::Composition:
    case LayerKind::Audio:
    case LayerKind::Adjustment:
    case LayerKind::Solid:
      return true;
  }
  return false;
}

inline const char* layer_kind_name(LayerKind kind) {
  switch (kind) {
    case LayerKind::Raster:
      return "Raster";
    case LayerKind::Media:
      return "Media";
    case LayerKind::Composition:
      return "Composition";
    case LayerKind::Audio:
      return "Audio";
    case LayerKind::Adjustment:
      return "Adjustment";
    case LayerKind::Solid:
      return "Solid";
  }
  return "Unknown";
}

inline bool layer_kind_supports_blend_mode(LayerKind kind) {
  return kind != LayerKind::Audio;
}

enum class MediaSourceType : std::uint8_t {
  StaticImage = 0u,
  ImageSequence = 1u,
  Video = 2u,
  Audio = 3u,
};

inline bool is_supported_media_source_type(MediaSourceType type) {
  switch (type) {
    case MediaSourceType::StaticImage:
    case MediaSourceType::ImageSequence:
    case MediaSourceType::Video:
    case MediaSourceType::Audio:
      return true;
  }
  return false;
}

enum class MediaAlphaMode : std::uint8_t {
  Opaque = 0u,
  Straight = 1u,
  Premultiplied = 2u,
};

inline bool is_supported_media_alpha_mode(MediaAlphaMode mode) {
  switch (mode) {
    case MediaAlphaMode::Opaque:
    case MediaAlphaMode::Straight:
    case MediaAlphaMode::Premultiplied:
      return true;
  }
  return false;
}

enum class MediaTimingMode : std::uint8_t {
  PreserveSourceTiming = 0u,
  UseCompositionFps = 1u,
  InterpretAsFps = 2u,
  StretchToLayerRange = 3u,
};

inline bool is_supported_media_timing_mode(MediaTimingMode mode) {
  switch (mode) {
    case MediaTimingMode::PreserveSourceTiming:
    case MediaTimingMode::UseCompositionFps:
    case MediaTimingMode::InterpretAsFps:
    case MediaTimingMode::StretchToLayerRange:
      return true;
  }
  return false;
}

enum class PropertyDomain : std::uint8_t {
  LayerTransform = 0u,
  LayerOpacity = 1u,
  LayerEffect = 2u,
  LayerAudio = 3u,
  LayerMask = 4u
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

enum class AnimationInterpolationMode : std::uint8_t {
  Hold = 0u,
  Linear = 1u,
  AutoBezier = 2u,
  ContinuousBezier = 3u,
  ManualBezier = 4u,
};

enum class AnimationTangentMode : std::uint8_t {
  Auto = 0u,
  Continuous = 1u,
  Manual = 2u,
  Vector = 3u,
  AutoClamped = 4u,
};

struct AnimationKeyframe {
  friend zpp::serializer::access;

  FrameTime frame;
  float value = 0.0f;
  AnimationInterpolationMode interpolation =
      AnimationInterpolationMode::Linear;
  AnimationTangentMode in_tangent_mode = AnimationTangentMode::Auto;
  AnimationTangentMode out_tangent_mode = AnimationTangentMode::Auto;
  float in_tangent_slope = 0.0f;
  float out_tangent_slope = 0.0f;
  float in_tangent_frame_delta = 0.0f;
  float out_tangent_frame_delta = 0.0f;

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    std::uint8_t interpolation_value =
        static_cast<std::uint8_t>(self.interpolation);
    std::uint8_t in_tangent_mode_value =
        static_cast<std::uint8_t>(self.in_tangent_mode);
    std::uint8_t out_tangent_mode_value =
        static_cast<std::uint8_t>(self.out_tangent_mode);
    archive(
        self.frame.frame_index,
        self.frame.subframe,
        self.value,
        interpolation_value,
        in_tangent_mode_value,
        out_tangent_mode_value,
        self.in_tangent_slope,
        self.out_tangent_slope,
        self.in_tangent_frame_delta,
        self.out_tangent_frame_delta);
    if constexpr (!std::is_const_v<std::remove_reference_t<Self>>) {
      self.interpolation =
          static_cast<AnimationInterpolationMode>(interpolation_value);
      self.in_tangent_mode =
          static_cast<AnimationTangentMode>(in_tangent_mode_value);
      self.out_tangent_mode =
          static_cast<AnimationTangentMode>(out_tangent_mode_value);
    }
  }
};

struct AnimationChannel {
  friend zpp::serializer::access;

  PropertyDomain domain = PropertyDomain::LayerTransform;
  std::uint32_t slot_index = 0u;
  std::uint32_t component_index = 0u;
  std::uint64_t effect_instance_id = 0u;
  std::string parameter_id;
  std::vector<AnimationKeyframe> keyframes;

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    std::uint8_t domain_value = static_cast<std::uint8_t>(self.domain);
    archive(
        domain_value,
        self.slot_index,
        self.component_index,
        self.effect_instance_id,
        self.parameter_id,
        self.keyframes);
    if constexpr (!std::is_const_v<std::remove_reference_t<Self>>) {
      self.domain = static_cast<PropertyDomain>(domain_value);
    }
  }
};

struct LayerAnimation {
  friend zpp::serializer::access;

  std::vector<AnimationChannel> channels;

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    archive(self.channels);
  }
};

enum class LayerAnimationChannelId : std::uint8_t {
  AnchorX = 0u,
  AnchorY = 1u,
  PositionX = 2u,
  PositionY = 3u,
  ScaleX = 4u,
  ScaleY = 5u,
  Rotation = 6u,
  Opacity = 7u,
  AudioGain = 8u,
  AudioPan = 9u,
  AudioMuted = 10u,
  AudioSolo = 11u,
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
    const std::int64_t frame_units = frame.to_frame_units();
    const std::int64_t start_units =
        start * static_cast<std::int64_t>(FrameTime::kSubframeResolution);
    const std::int64_t end_units =
        end_exclusive() *
        static_cast<std::int64_t>(FrameTime::kSubframeResolution);
    return frame_units >= start_units && frame_units < end_units;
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

struct MediaLayerContent {
  friend zpp::serializer::access;

  MediaSourceType source_type = MediaSourceType::StaticImage;
  std::string primary_uri;
  std::string sequence_pattern;
  std::vector<std::string> sequence_entries;
  std::uint32_t stream_index = 0u;
  std::uint32_t width = 0u;
  std::uint32_t height = 0u;
  std::uint32_t source_fps_num = 0u;
  std::uint32_t source_fps_den = 0u;
  std::uint32_t interpret_fps_num = 0u;
  std::uint32_t interpret_fps_den = 0u;
  std::uint32_t duration_frames = 0u;
  std::int64_t source_in_frame = 0;
  std::int64_t source_out_frame_exclusive = 0;
  double source_in_seconds = 0.0;
  double source_out_seconds = 0.0;
  float playback_rate = 1.0f;
  MediaTimingMode timing_mode = MediaTimingMode::UseCompositionFps;
  std::uint64_t source_revision = 0u;
  MediaAlphaMode alpha_mode = MediaAlphaMode::Straight;

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    std::uint8_t source_type_value =
        static_cast<std::uint8_t>(self.source_type);
    std::uint8_t timing_mode_value =
        static_cast<std::uint8_t>(self.timing_mode);
    std::uint8_t alpha_mode_value =
        static_cast<std::uint8_t>(self.alpha_mode);
    archive(
        source_type_value,
        self.primary_uri,
        self.sequence_pattern,
        self.sequence_entries,
        self.stream_index,
        self.width,
        self.height,
        self.source_fps_num,
        self.source_fps_den,
        self.interpret_fps_num,
        self.interpret_fps_den,
        self.duration_frames,
        self.source_in_frame,
        self.source_out_frame_exclusive,
        self.source_in_seconds,
        self.source_out_seconds,
        self.playback_rate,
        timing_mode_value,
        self.source_revision,
        alpha_mode_value);
    if constexpr (!std::is_const_v<std::remove_reference_t<Self>>) {
      self.source_type = static_cast<MediaSourceType>(source_type_value);
      self.timing_mode = static_cast<MediaTimingMode>(timing_mode_value);
      self.alpha_mode = static_cast<MediaAlphaMode>(alpha_mode_value);
    }
    if (!is_supported_media_source_type(self.source_type)) {
      throw std::runtime_error("unsupported media source type");
    }
    if (!is_supported_media_timing_mode(self.timing_mode)) {
      throw std::runtime_error("unsupported media timing mode");
    }
    if (!is_supported_media_alpha_mode(self.alpha_mode)) {
      throw std::runtime_error("unsupported media alpha mode");
    }
    if (!std::isfinite(self.source_in_seconds) ||
        !std::isfinite(self.source_out_seconds) ||
        !std::isfinite(self.playback_rate)) {
      throw std::runtime_error("media timing values must be finite");
    }
  }
};

struct AudioLayerContent {
  friend zpp::serializer::access;

  std::uint64_t imported_source_id = 0u;
  std::uint32_t stream_index = 0u;
  std::int64_t source_start_sample = 0;
  std::int64_t source_length_samples = 0;
  float gain = 1.0f;
  float pan = 0.0f;
  bool solo = false;

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    archive(
        self.imported_source_id,
        self.stream_index,
        self.source_start_sample,
        self.source_length_samples,
        self.gain,
        self.pan,
        self.solo);
    if (!std::isfinite(self.gain) || !std::isfinite(self.pan)) {
      throw std::runtime_error("audio layer values must be finite");
    }
  }
};

struct LayerContent {
  friend zpp::serializer::access;

  RasterLayerContent raster;
  MediaLayerContent media;
  CompositionLayerContent composition;
  AudioLayerContent audio;

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    archive(self.raster, self.media, self.composition, self.audio);
  }
};

// MASK SYSTEM SEAM — native model owner for layer-owned mask slots.
// Phase 2 adds a single `LayerMaskSlot` here. Phase 8 lifts it to an
// ordered stack. No separate mask document. See
// docs/mask_system_phase1_seams.md and docs/mask_system_implementation_plan.md.

// One target layer owns an ordered mask stack. Source layer id == 0 means
// the slot is empty. Phase 2 started with size <= 1 on the owning vector;
// Phase 8 lifts the size limit and adds stable slot identity.
enum class LayerMaskMode : std::uint8_t {
  None = 0u,
  Add = 1u,
  Subtract = 2u,
  Intersect = 3u,
  Lighten = 4u,
  Darken = 5u,
  Difference = 6u
};

inline bool is_supported_layer_mask_mode(LayerMaskMode mode) {
  switch (mode) {
    case LayerMaskMode::None:
    case LayerMaskMode::Add:
    case LayerMaskMode::Subtract:
    case LayerMaskMode::Intersect:
    case LayerMaskMode::Lighten:
    case LayerMaskMode::Darken:
    case LayerMaskMode::Difference:
      return true;
  }
  return false;
}

struct LayerMaskSlot {
  friend zpp::serializer::access;

  std::uint64_t slot_id = 0u;
  std::uint32_t source_layer_id = 0u;
  bool enabled = true;
  bool inverted = false;
  LayerMaskMode mode = LayerMaskMode::Add;
  float opacity = 1.0f;
  float feather_radius = 0.0f;

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    std::uint8_t enabled = self.enabled ? 1u : 0u;
    std::uint8_t inverted = self.inverted ? 1u : 0u;
    std::uint8_t mode = static_cast<std::uint8_t>(self.mode);
    archive(self.slot_id,
            self.source_layer_id,
            enabled,
            inverted,
            mode,
            self.opacity,
            self.feather_radius);
    if constexpr (!std::is_const_v<std::remove_reference_t<Self>>) {
      self.enabled = enabled != 0u;
      self.inverted = inverted != 0u;
      self.mode = static_cast<LayerMaskMode>(mode);
      if (!is_supported_layer_mask_mode(self.mode)) {
        self.mode = LayerMaskMode::Add;
      }
    }
  }
};

inline bool is_supported_layer_mask_slot(const LayerMaskSlot& slot) {
  if (slot.source_layer_id == 0u) {
    // Empty slot is allowed (it just means "no mask"). All other fields
    // are ignored when the slot is empty, but still must be finite so
    // a corrupted payload cannot smuggle NaN into a shader.
    return slot.slot_id == 0u &&
           std::isfinite(slot.opacity) &&
           std::isfinite(slot.feather_radius);
  }
  return slot.slot_id != 0u &&
         is_supported_layer_mask_mode(slot.mode) &&
         std::isfinite(slot.opacity) &&
         std::isfinite(slot.feather_radius) &&
         slot.opacity >= 0.0f &&
         slot.opacity <= 1.0f &&
         slot.feather_radius >= 0.0f;
}

struct Layer {
  friend zpp::serializer::access;

  std::uint32_t id = 0u;
  std::string name;
  std::uint32_t label_slot = 0u;
  LayerKind kind = LayerKind::Raster;
  bool visible = true;
  bool audio_enabled = true;
  BlendMode blend_mode = BlendMode::Normal;
  float opacity = 1.0f;
  LayerTransform transform;
  std::map<std::uint64_t, LayerTransform> source_instance_transforms;
  LayerAnimation animation;
  FrameRange frame_range;
  LayerContent content;
  std::vector<LayerMaskSlot> masks;
  std::uint64_t render_revision = 0u;
  std::uint64_t transform_revision = 0u;
  std::uint64_t content_revision = 0u;
  EffectStack effect_stack;
  // Solid-color payload for LayerKind::Solid. Unused for other kinds.
  // r,g,b are straight sRGB-decoded linear; a is straight alpha in [0,1].
  std::array<float, 4> solid_rgba{{0.0f, 0.0f, 0.0f, 0.0f}};

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    archive(self.id, self.name, self.label_slot);

    if (!is_supported_layer_kind(self.kind)) {
      throw std::runtime_error("unsupported layer kind");
    }
    std::uint8_t kind = static_cast<std::uint8_t>(self.kind);
    std::uint8_t visible = self.visible ? 1u : 0u;
    std::uint8_t audio_enabled = self.audio_enabled ? 1u : 0u;
    std::uint32_t blend_mode = static_cast<std::uint32_t>(self.blend_mode);
    archive(
        kind,
        visible,
        audio_enabled,
        blend_mode,
        self.opacity,
        self.transform,
        self.source_instance_transforms,
        self.animation,
        self.frame_range,
        self.content,
        self.masks,
        self.render_revision,
        self.transform_revision,
        self.content_revision,
        self.effect_stack,
        self.solid_rgba);

    if constexpr (!std::is_const_v<std::remove_reference_t<Self>>) {
      self.kind = static_cast<LayerKind>(kind);
      self.visible = visible != 0u;
      self.audio_enabled = audio_enabled != 0u;
      self.blend_mode = static_cast<BlendMode>(blend_mode);
    }
    if (!is_supported_layer_kind(self.kind)) {
      throw std::runtime_error("unsupported layer kind");
    }
    if (!is_supported_blend_mode(self.blend_mode)) {
      throw std::runtime_error("unsupported blend mode");
    }
    for (const LayerMaskSlot& slot : self.masks) {
      if (!is_supported_layer_mask_slot(slot)) {
        throw std::runtime_error("unsupported layer mask slot");
      }
    }
    for (float component : self.solid_rgba) {
      if (!std::isfinite(component)) {
        throw std::runtime_error("solid layer color components must be finite");
      }
    }
  }
};

// Phase 6 renderer still samples the first ordered slot until Phase 9
// teaches the renderer to compose the full stack.
inline const LayerMaskSlot* find_active_layer_mask_slot(const Layer& layer) {
  if (layer.masks.empty()) {
    return nullptr;
  }
  return &layer.masks.front();
}

inline const LayerMaskSlot* find_layer_mask_slot(
    const Layer& layer,
    std::uint64_t slot_id) {
  if (slot_id == 0u) {
    return nullptr;
  }
  for (const LayerMaskSlot& slot : layer.masks) {
    if (slot.slot_id == slot_id) {
      return &slot;
    }
  }
  return nullptr;
}

inline LayerMaskSlot* find_layer_mask_slot(
    Layer& layer,
    std::uint64_t slot_id) {
  if (slot_id == 0u) {
    return nullptr;
  }
  for (LayerMaskSlot& slot : layer.masks) {
    if (slot.slot_id == slot_id) {
      return &slot;
    }
  }
  return nullptr;
}

struct EvaluatedLayerProperties {
  LayerTransform transform;
  float opacity = 1.0f;
  bool has_animated_value = false;
};

struct EvaluatedAudioLayerProperties {
  float gain = 1.0f;
  float pan = 0.0f;
  bool muted = false;
  bool solo = false;
  bool has_animated_value = false;
};

inline PropertyDomain layer_animation_channel_domain(
    LayerAnimationChannelId channel_id) {
  switch (channel_id) {
    case LayerAnimationChannelId::Opacity:
      return PropertyDomain::LayerOpacity;
    case LayerAnimationChannelId::AudioGain:
    case LayerAnimationChannelId::AudioPan:
    case LayerAnimationChannelId::AudioMuted:
    case LayerAnimationChannelId::AudioSolo:
      return PropertyDomain::LayerAudio;
    default:
      return PropertyDomain::LayerTransform;
  }
}

inline std::uint32_t layer_animation_channel_slot_index(
    LayerAnimationChannelId channel_id) {
  switch (channel_id) {
    case LayerAnimationChannelId::AnchorX:
    case LayerAnimationChannelId::AnchorY:
      return 0u;
    case LayerAnimationChannelId::PositionX:
    case LayerAnimationChannelId::PositionY:
      return 1u;
    case LayerAnimationChannelId::ScaleX:
    case LayerAnimationChannelId::ScaleY:
      return 2u;
    case LayerAnimationChannelId::Rotation:
      return 3u;
    case LayerAnimationChannelId::Opacity:
    case LayerAnimationChannelId::AudioGain:
      return 0u;
    case LayerAnimationChannelId::AudioPan:
      return 1u;
    case LayerAnimationChannelId::AudioMuted:
      return 2u;
    case LayerAnimationChannelId::AudioSolo:
      return 3u;
  }
  return 0u;
}

inline std::uint32_t layer_animation_channel_component_index(
    LayerAnimationChannelId channel_id) {
  switch (channel_id) {
    case LayerAnimationChannelId::AnchorX:
    case LayerAnimationChannelId::PositionX:
    case LayerAnimationChannelId::ScaleX:
      return 0u;
    case LayerAnimationChannelId::AnchorY:
    case LayerAnimationChannelId::PositionY:
    case LayerAnimationChannelId::ScaleY:
      return 1u;
    case LayerAnimationChannelId::Rotation:
    case LayerAnimationChannelId::Opacity:
    case LayerAnimationChannelId::AudioGain:
    case LayerAnimationChannelId::AudioPan:
    case LayerAnimationChannelId::AudioMuted:
    case LayerAnimationChannelId::AudioSolo:
      return 0u;
  }
  return 0u;
}

inline bool try_get_layer_animation_channel_id(
    PropertyDomain domain,
    std::uint32_t slot_index,
    std::uint32_t component_index,
    LayerAnimationChannelId* out_channel_id) {
  if (!out_channel_id) {
    return false;
  }
  if (domain == PropertyDomain::LayerOpacity &&
      slot_index == 0u &&
      component_index == 0u) {
    *out_channel_id = LayerAnimationChannelId::Opacity;
    return true;
  }
  if (domain == PropertyDomain::LayerAudio && component_index == 0u) {
    if (slot_index == 0u) {
      *out_channel_id = LayerAnimationChannelId::AudioGain;
      return true;
    }
    if (slot_index == 1u) {
      *out_channel_id = LayerAnimationChannelId::AudioPan;
      return true;
    }
    if (slot_index == 2u) {
      *out_channel_id = LayerAnimationChannelId::AudioMuted;
      return true;
    }
    if (slot_index == 3u) {
      *out_channel_id = LayerAnimationChannelId::AudioSolo;
      return true;
    }
    return false;
  }
  if (domain != PropertyDomain::LayerTransform) {
    return false;
  }
  switch (slot_index) {
    case 0u:
      if (component_index == 0u) {
        *out_channel_id = LayerAnimationChannelId::AnchorX;
        return true;
      }
      if (component_index == 1u) {
        *out_channel_id = LayerAnimationChannelId::AnchorY;
        return true;
      }
      return false;
    case 1u:
      if (component_index == 0u) {
        *out_channel_id = LayerAnimationChannelId::PositionX;
        return true;
      }
      if (component_index == 1u) {
        *out_channel_id = LayerAnimationChannelId::PositionY;
        return true;
      }
      return false;
    case 2u:
      if (component_index == 0u) {
        *out_channel_id = LayerAnimationChannelId::ScaleX;
        return true;
      }
      if (component_index == 1u) {
        *out_channel_id = LayerAnimationChannelId::ScaleY;
        return true;
      }
      return false;
    case 3u:
      if (component_index == 0u) {
        *out_channel_id = LayerAnimationChannelId::Rotation;
        return true;
      }
      return false;
    default:
      return false;
  }
}

inline PropertyAddress make_layer_animation_property_address(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    LayerAnimationChannelId channel_id) {
  PropertyAddress address;
  address.composition_id = composition_id;
  address.layer_id = layer_id;
  address.domain = layer_animation_channel_domain(channel_id);
  address.slot_index = layer_animation_channel_slot_index(channel_id);
  address.component_index = layer_animation_channel_component_index(channel_id);
  return address;
}

inline bool is_supported_layer_animation_property_address(
    PropertyDomain domain,
    std::uint32_t slot_index,
    std::uint32_t component_index) {
  if (domain == PropertyDomain::LayerEffect) {
    return component_index < 4u;
  }
  LayerAnimationChannelId channel_id;
  if (try_get_layer_animation_channel_id(
          domain,
          slot_index,
          component_index,
          &channel_id)) {
    return true;
  }
  return (domain == PropertyDomain::LayerMask &&
          component_index < 2u);
}

inline const AnimationChannel* find_animation_channel(
    const LayerAnimation& animation,
    PropertyDomain domain,
    std::uint32_t slot_index,
    std::uint32_t component_index,
    std::uint64_t effect_instance_id = 0u,
    std::string_view parameter_id = {}) {
  for (const AnimationChannel& channel : animation.channels) {
    const bool slot_matches =
        domain == PropertyDomain::LayerEffect || channel.slot_index == slot_index;
    if (channel.domain == domain &&
        slot_matches &&
        channel.component_index == component_index &&
        channel.effect_instance_id == effect_instance_id &&
        channel.parameter_id == parameter_id) {
      return &channel;
    }
  }
  return nullptr;
}

inline AnimationChannel* find_animation_channel(
    LayerAnimation& animation,
    PropertyDomain domain,
    std::uint32_t slot_index,
    std::uint32_t component_index,
    std::uint64_t effect_instance_id = 0u,
    std::string_view parameter_id = {}) {
  for (AnimationChannel& channel : animation.channels) {
    const bool slot_matches =
        domain == PropertyDomain::LayerEffect || channel.slot_index == slot_index;
    if (channel.domain == domain &&
        slot_matches &&
        channel.component_index == component_index &&
        channel.effect_instance_id == effect_instance_id &&
        channel.parameter_id == parameter_id) {
      return &channel;
    }
  }
  return nullptr;
}

inline float animation_cubic(
    float p0,
    float p1,
    float p2,
    float p3,
    float t) {
  const float inverse = 1.0f - t;
  return inverse * inverse * inverse * p0 +
         3.0f * inverse * inverse * t * p1 +
         3.0f * inverse * t * t * p2 +
         t * t * t * p3;
}

inline float animation_cubic_derivative(
    float p0,
    float p1,
    float p2,
    float p3,
    float t) {
  const float inverse = 1.0f - t;
  return 3.0f * inverse * inverse * (p1 - p0) +
         6.0f * inverse * t * (p2 - p1) +
         3.0f * t * t * (p3 - p2);
}

inline float clamp_animation_bezier_explicit_frame_delta(
    float frame_delta,
    float segment_frame_delta) {
  constexpr float kMinimumFrameDelta = 0.000001f;
  if (segment_frame_delta <= kMinimumFrameDelta) {
    return kMinimumFrameDelta;
  }
  const float minimum =
      std::min(kMinimumFrameDelta, segment_frame_delta);
  return std::clamp(std::abs(frame_delta), minimum, segment_frame_delta);
}

inline void resolve_animation_bezier_frame_deltas(
    const AnimationKeyframe& previous,
    const AnimationKeyframe& next,
    float segment_frame_delta,
    float* out_frame_delta,
    float* in_frame_delta) {
  if (segment_frame_delta <= 0.000001f) {
    *out_frame_delta = 0.000001f;
    *in_frame_delta = 0.000001f;
    return;
  }
  float resolved_out = previous.out_tangent_frame_delta != 0.0f
      ? previous.out_tangent_frame_delta
      : segment_frame_delta / 3.0f;
  float resolved_in = next.in_tangent_frame_delta != 0.0f
      ? next.in_tangent_frame_delta
      : segment_frame_delta / 3.0f;
  if (previous.out_tangent_frame_delta != 0.0f) {
    resolved_out = clamp_animation_bezier_explicit_frame_delta(
        resolved_out,
        segment_frame_delta);
  }
  if (next.in_tangent_frame_delta != 0.0f) {
    resolved_in = clamp_animation_bezier_explicit_frame_delta(
        resolved_in,
        segment_frame_delta);
  }
  *out_frame_delta = resolved_out;
  *in_frame_delta = resolved_in;
}

inline float bisect_animation_bezier_parameter_for_frame(
    float x0,
    float x1,
    float x2,
    float x3,
    float sample_frame,
    float low,
    float high) {
  float low_value = animation_cubic(x0, x1, x2, x3, low) - sample_frame;
  float high_value = animation_cubic(x0, x1, x2, x3, high) - sample_frame;
  for (int iteration = 0; iteration < 28; ++iteration) {
    const float mid = (low + high) * 0.5f;
    const float value = animation_cubic(x0, x1, x2, x3, mid) - sample_frame;
    if (std::abs(value) <= 0.0000001f) {
      return mid;
    }
    if (std::signbit(low_value) == std::signbit(value)) {
      low = mid;
      low_value = value;
    } else {
      high = mid;
      high_value = value;
    }
  }
  return std::abs(low_value) < std::abs(high_value) ? low : high;
}

inline float solve_animation_bezier_parameter_for_frame(
    const AnimationKeyframe& previous,
    const AnimationKeyframe& next,
    float sample_frame,
    float segment_frame_delta) {
  float out_frame_delta = 0.0f;
  float in_frame_delta = 0.0f;
  resolve_animation_bezier_frame_deltas(
      previous,
      next,
      segment_frame_delta,
      &out_frame_delta,
      &in_frame_delta);
  const float x0 =
      static_cast<float>(previous.frame.to_frame_units()) /
      static_cast<float>(FrameTime::kSubframeResolution);
  const float x3 =
      static_cast<float>(next.frame.to_frame_units()) /
      static_cast<float>(FrameTime::kSubframeResolution);
  const float x1 = x0 + out_frame_delta;
  const float x2 = x3 - in_frame_delta;
  const float target = std::clamp(sample_frame, x0, x3);
  const float preferred =
      std::clamp((target - x0) / std::max(0.000001f, x3 - x0), 0.0f, 1.0f);
  std::array<float, 98> roots{};
  std::size_t root_count = 0u;
  float previous_t = 0.0f;
  float previous_value = animation_cubic(x0, x1, x2, x3, previous_t) - target;
  if (std::abs(previous_value) <= 0.0000001f) {
    roots[root_count++] = previous_t;
  }
  constexpr int kRootScanSteps = 96;
  for (int step = 1; step <= kRootScanSteps; ++step) {
    const float t = static_cast<float>(step) /
                    static_cast<float>(kRootScanSteps);
    const float value = animation_cubic(x0, x1, x2, x3, t) - target;
    if (std::abs(value) <= 0.0000001f) {
      roots[root_count++] = t;
    } else if (std::signbit(previous_value) != std::signbit(value)) {
      roots[root_count++] = bisect_animation_bezier_parameter_for_frame(
          x0,
          x1,
          x2,
          x3,
          target,
          previous_t,
          t);
    }
    previous_t = t;
    previous_value = value;
  }
  if (root_count == 0u) {
    return preferred;
  }
  float best = roots[0];
  float best_distance = std::abs(best - preferred);
  for (std::size_t index = 1u; index < root_count; ++index) {
    const float distance = std::abs(roots[index] - preferred);
    if (distance < best_distance) {
      best = roots[index];
      best_distance = distance;
    }
  }
  return best;
}

inline float evaluate_animation_channel(
    const AnimationChannel& channel,
    FrameTime frame,
    float fallback_value) {
  if (channel.keyframes.empty()) {
    return fallback_value;
  }

  const std::int64_t sample_time_units = frame.to_frame_units();
  const AnimationKeyframe* previous = &channel.keyframes.front();
  if (sample_time_units <= previous->frame.to_frame_units()) {
    return previous->value;
  }

  for (std::size_t index = 1u; index < channel.keyframes.size(); ++index) {
    const AnimationKeyframe& next = channel.keyframes[index];
    const std::int64_t previous_time_units = previous->frame.to_frame_units();
    const std::int64_t next_time_units = next.frame.to_frame_units();
    if (sample_time_units > next_time_units) {
      previous = &next;
      continue;
    }
    if (sample_time_units == next_time_units) {
      return next.value;
    }

    const std::int64_t frame_delta_units =
        next_time_units - previous_time_units;
    if (frame_delta_units <= 0) {
      return next.value;
    }
    if (previous->interpolation == AnimationInterpolationMode::Hold) {
      return previous->value;
    }

    const float t = std::clamp(
        static_cast<float>(sample_time_units - previous_time_units) /
            static_cast<float>(frame_delta_units),
        0.0f,
        1.0f);
    if (previous->interpolation == AnimationInterpolationMode::Linear) {
      return previous->value + (next.value - previous->value) * t;
    }

    const float dt =
        static_cast<float>(frame_delta_units) /
        static_cast<float>(FrameTime::kSubframeResolution);
    float out_frame_delta = 0.0f;
    float in_frame_delta = 0.0f;
    resolve_animation_bezier_frame_deltas(
        *previous,
        next,
        dt,
        &out_frame_delta,
        &in_frame_delta);
    const float sample_frame =
        static_cast<float>(sample_time_units) /
        static_cast<float>(FrameTime::kSubframeResolution);
    const float u = solve_animation_bezier_parameter_for_frame(
        *previous,
        next,
        sample_frame,
        dt);
    const float p0 = previous->value;
    const float p1 = previous->value +
                     previous->out_tangent_slope * out_frame_delta;
    const float p2 = next.value - next.in_tangent_slope * in_frame_delta;
    const float p3 = next.value;
    return animation_cubic(p0, p1, p2, p3, u);
  }

  return channel.keyframes.back().value;
}

inline EvaluatedLayerProperties evaluate_layer_properties(
    const Layer& layer,
    FrameTime frame) {
  EvaluatedLayerProperties properties;
  properties.transform = layer.transform;
  properties.opacity = layer.opacity;

  const auto evaluate_channel =
      [&layer, frame, &properties](
          LayerAnimationChannelId channel_id,
          float fallback_value) {
        const AnimationChannel* channel = find_animation_channel(
            layer.animation,
            layer_animation_channel_domain(channel_id),
            layer_animation_channel_slot_index(channel_id),
            layer_animation_channel_component_index(channel_id));
        if (!channel || channel->keyframes.empty()) {
          return fallback_value;
        }
        properties.has_animated_value = true;
        return evaluate_animation_channel(*channel, frame, fallback_value);
      };

  properties.transform.anchor[0] = evaluate_channel(
      LayerAnimationChannelId::AnchorX,
      properties.transform.anchor[0]);
  properties.transform.anchor[1] = evaluate_channel(
      LayerAnimationChannelId::AnchorY,
      properties.transform.anchor[1]);
  properties.transform.position[0] = evaluate_channel(
      LayerAnimationChannelId::PositionX,
      properties.transform.position[0]);
  properties.transform.position[1] = evaluate_channel(
      LayerAnimationChannelId::PositionY,
      properties.transform.position[1]);
  properties.transform.scale[0] = evaluate_channel(
      LayerAnimationChannelId::ScaleX,
      properties.transform.scale[0]);
  properties.transform.scale[1] = evaluate_channel(
      LayerAnimationChannelId::ScaleY,
      properties.transform.scale[1]);
  properties.transform.rotation_radians = evaluate_channel(
      LayerAnimationChannelId::Rotation,
      properties.transform.rotation_radians);
  properties.opacity = evaluate_channel(
      LayerAnimationChannelId::Opacity,
      properties.opacity);
  return properties;
}

inline EvaluatedAudioLayerProperties evaluate_audio_layer_properties(
    const Layer& layer,
    FrameTime frame) {
  EvaluatedAudioLayerProperties properties;
  const AudioLayerContent* audio = layer.kind == LayerKind::Audio
      ? &layer.content.audio
      : nullptr;
  if (!audio) {
    return properties;
  }
  properties.gain = audio->gain;
  properties.pan = audio->pan;
  properties.muted = !layer.audio_enabled;
  properties.solo = audio->solo;

  const auto evaluate_channel =
      [&layer, frame, &properties](
          LayerAnimationChannelId channel_id,
          float fallback_value) {
        const AnimationChannel* channel = find_animation_channel(
            layer.animation,
            layer_animation_channel_domain(channel_id),
            layer_animation_channel_slot_index(channel_id),
            layer_animation_channel_component_index(channel_id));
        if (!channel || channel->keyframes.empty()) {
          return fallback_value;
        }
        properties.has_animated_value = true;
        return evaluate_animation_channel(*channel, frame, fallback_value);
      };

  properties.gain = evaluate_channel(
      LayerAnimationChannelId::AudioGain,
      properties.gain);
  properties.pan = evaluate_channel(
      LayerAnimationChannelId::AudioPan,
      properties.pan);
  properties.muted = evaluate_channel(
      LayerAnimationChannelId::AudioMuted,
      properties.muted ? 1.0f : 0.0f) >= 0.5f;
  properties.solo = evaluate_channel(
      LayerAnimationChannelId::AudioSolo,
      properties.solo ? 1.0f : 0.0f) >= 0.5f;
  return properties;
}

inline std::vector<Effect> evaluate_layer_effects(
    const Layer& layer,
    FrameTime frame,
    bool* out_has_animated_value = nullptr) {
  if (out_has_animated_value) {
    *out_has_animated_value = false;
  }
  bool has_animated_value = false;
  std::vector<Effect> effects = layer.effect_stack.effects;
  for (Effect& effect : effects) {
    for (const AnimationChannel& channel : layer.animation.channels) {
      if (channel.domain != PropertyDomain::LayerEffect ||
          channel.effect_instance_id != effect.instance_id ||
          channel.parameter_id.empty() ||
          channel.keyframes.empty()) {
        continue;
      }
      auto parameter_it = effect.parameters.find(channel.parameter_id);
      if (parameter_it == effect.parameters.end()) {
        continue;
      }
      auto apply_scalar =
          [&channel, frame, &has_animated_value](float fallback) -> float {
        has_animated_value = true;
        return evaluate_animation_channel(channel, frame, fallback);
      };
      EffectParameterValue& value = parameter_it->second;
      const std::uint32_t component_index = channel.component_index;
      const bool applied = std::visit(
          [&apply_scalar, component_index](auto& typed_value) -> bool {
            using T = std::decay_t<decltype(typed_value)>;
            if constexpr (std::is_same_v<T, bool>) {
              if (component_index != 0u) {
                return false;
              }
              typed_value = apply_scalar(typed_value ? 1.0f : 0.0f) >= 0.5f;
              return true;
            } else if constexpr (std::is_same_v<T, std::int32_t>) {
              if (component_index != 0u) {
                return false;
              }
              typed_value = static_cast<std::int32_t>(apply_scalar(
                  static_cast<float>(typed_value)));
              return true;
            } else if constexpr (std::is_same_v<T, float>) {
              if (component_index != 0u) {
                return false;
              }
              typed_value = apply_scalar(typed_value);
              return true;
            } else if constexpr (std::is_same_v<T, glm::vec2>) {
              if (component_index > 1u) {
                return false;
              }
              typed_value[component_index] =
                  apply_scalar(typed_value[component_index]);
              return true;
            } else if constexpr (std::is_same_v<T, glm::vec4>) {
              if (component_index > 3u) {
                return false;
              }
              typed_value[component_index] =
                  apply_scalar(typed_value[component_index]);
              return true;
            } else if constexpr (std::is_same_v<T, EffectEnumValue>) {
              if (component_index != 0u) {
                return false;
              }
              typed_value.value = static_cast<std::int32_t>(apply_scalar(
                  static_cast<float>(typed_value.value)));
              return true;
            } else if constexpr (std::is_same_v<T, EffectPercentValue>) {
              if (component_index != 0u) {
                return false;
              }
              typed_value.value = apply_scalar(typed_value.value);
              return true;
            } else {
              return false;
            }
          },
          value);
      if (!applied) {
        has_animated_value = false;
      }
    }
  }
  if (out_has_animated_value) {
    *out_has_animated_value = has_animated_value;
  }
  return effects;
}

inline std::vector<LayerMaskSlot> evaluate_layer_mask_slots(
    const Layer& layer,
    FrameTime frame,
    bool* out_has_animated_value = nullptr) {
  bool has_animated_value = false;
  std::vector<LayerMaskSlot> slots = layer.masks;
  for (std::uint32_t slot_index = 0u;
       slot_index < slots.size();
       ++slot_index) {
    LayerMaskSlot& slot = slots[slot_index];
    const AnimationChannel* opacity_channel = find_animation_channel(
        layer.animation,
        PropertyDomain::LayerMask,
        slot_index,
        0u);
    if (opacity_channel && !opacity_channel->keyframes.empty()) {
      has_animated_value = true;
      slot.opacity = std::clamp(
          evaluate_animation_channel(*opacity_channel, frame, slot.opacity),
          0.0f,
          1.0f);
    }

    const AnimationChannel* feather_channel = find_animation_channel(
        layer.animation,
        PropertyDomain::LayerMask,
        slot_index,
        1u);
    if (feather_channel && !feather_channel->keyframes.empty()) {
      has_animated_value = true;
      slot.feather_radius = std::max(
          0.0f,
          evaluate_animation_channel(
              *feather_channel,
              frame,
              slot.feather_radius));
    }
  }
  if (out_has_animated_value) {
    *out_has_animated_value = has_animated_value;
  }
  return slots;
}

// Cache key for the per-layer evaluated-effects cache. Auto-invalidates on
// frame or effect-stack revision change, so a stale entry is never read.
struct EvaluatedEffectsCacheKey {
  std::uint32_t layer_id = 0u;
  std::int64_t frame_units = 0;
  std::uint64_t effect_stack_revision = 0u;
  std::uint64_t effect_package_signature = 0u;

  bool operator==(const EvaluatedEffectsCacheKey& other) const {
    return layer_id == other.layer_id &&
           frame_units == other.frame_units &&
           effect_stack_revision == other.effect_stack_revision &&
           effect_package_signature == other.effect_package_signature;
  }
};

struct EvaluatedEffectsCacheKeyHash {
  std::size_t operator()(const EvaluatedEffectsCacheKey& key) const noexcept {
    std::size_t h = static_cast<std::size_t>(key.layer_id);
    h ^= static_cast<std::size_t>(key.frame_units) +
         0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2);
    h ^= static_cast<std::size_t>(key.effect_stack_revision) +
         0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2);
    h ^= static_cast<std::size_t>(key.effect_package_signature) +
         0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2);
    return h;
  }
};

// Cache of evaluated per-layer effect lists, keyed on
// (layer_id, frame_units, effect_stack_revision). The owning object
// typically clears it once per top-level render to bound memory.
using EvaluatedEffectsCache =
    std::unordered_map<EvaluatedEffectsCacheKey,
                       std::vector<Effect>,
                       EvaluatedEffectsCacheKeyHash>;

inline const std::vector<Effect>& evaluate_layer_effects_cached(
    EvaluatedEffectsCache& cache,
    const Layer& layer,
    FrameTime frame) {
  std::uint64_t effect_package_signature = 0u;
  for (const Effect& effect : layer.effect_stack.effects) {
    effect_package_signature = hash_combine_string(
        effect_package_signature == 0u ? kHashSeed64 : effect_package_signature,
        effect.package_hash);
  }
  const EvaluatedEffectsCacheKey key{
      layer.id,
      frame.to_frame_units(),
      layer.effect_stack.revision,
      effect_package_signature};
  auto it = cache.find(key);
  if (it != cache.end()) {
    return it->second;
  }
  auto [ins, _] = cache.try_emplace(
      key, evaluate_layer_effects(layer, frame));
  return ins->second;
}

inline RasterLayerContent* raster_content(Layer& layer) {
  return layer.kind == LayerKind::Raster ? &layer.content.raster : nullptr;
}

inline const RasterLayerContent* raster_content(const Layer& layer) {
  return layer.kind == LayerKind::Raster ? &layer.content.raster : nullptr;
}

// Only raster layers accept paint edits. Media and composition layers are
// renderable in the composition but the active paint stroke must target a
// raster layer's runtime surface.
inline bool is_paintable_layer(LayerKind kind) {
  return kind == LayerKind::Raster;
}

inline bool is_paintable_layer(const Layer& layer) {
  return is_paintable_layer(layer.kind);
}

inline bool is_adjustment_layer(LayerKind kind) {
  return kind == LayerKind::Adjustment;
}

inline bool is_adjustment_layer(const Layer& layer) {
  return is_adjustment_layer(layer.kind);
}

inline bool is_solid_layer(LayerKind kind) {
  return kind == LayerKind::Solid;
}

inline bool is_solid_layer(const Layer& layer) {
  return is_solid_layer(layer.kind);
}

// A layer is composited into the active frame only when it is visible, has
// non-zero opacity at the sampled frame, and is one of the layer kinds that
// the composition renderer can produce a source framebuffer for.
inline bool is_renderable_layer(const Layer& layer, FrameTime frame) {
  const EvaluatedLayerProperties properties =
      evaluate_layer_properties(layer, frame);
  return layer.visible &&
         properties.opacity > 0.0f &&
         (layer.kind == LayerKind::Raster ||
          layer.kind == LayerKind::Media ||
          layer.kind == LayerKind::Composition ||
          layer.kind == LayerKind::Adjustment ||
          layer.kind == LayerKind::Solid);
}

inline CompositionLayerContent* composition_content(Layer& layer) {
  return layer.kind == LayerKind::Composition ? &layer.content.composition : nullptr;
}

inline const CompositionLayerContent* composition_content(const Layer& layer) {
  return layer.kind == LayerKind::Composition ? &layer.content.composition : nullptr;
}

inline MediaLayerContent* media_content(Layer& layer) {
  return layer.kind == LayerKind::Media ? &layer.content.media : nullptr;
}

inline const MediaLayerContent* media_content(const Layer& layer) {
  return layer.kind == LayerKind::Media ? &layer.content.media : nullptr;
}

inline AudioLayerContent* audio_content(Layer& layer) {
  return layer.kind == LayerKind::Audio ? &layer.content.audio : nullptr;
}

inline const AudioLayerContent* audio_content(const Layer& layer) {
  return layer.kind == LayerKind::Audio ? &layer.content.audio : nullptr;
}

inline bool media_content_schema_valid(const MediaLayerContent& content) {
  if (!is_supported_media_source_type(content.source_type) ||
      !is_supported_media_timing_mode(content.timing_mode) ||
      !is_supported_media_alpha_mode(content.alpha_mode)) {
    return false;
  }
  if (content.primary_uri.empty() || content.width == 0u ||
      content.height == 0u || content.duration_frames == 0u ||
      content.source_in_frame < 0 ||
      content.source_out_frame_exclusive <= content.source_in_frame ||
      !std::isfinite(content.source_in_seconds) ||
      !std::isfinite(content.source_out_seconds) ||
      content.source_out_seconds < content.source_in_seconds ||
      !std::isfinite(content.playback_rate) ||
      content.playback_rate <= 0.0f) {
    return false;
  }
  if (content.timing_mode == MediaTimingMode::PreserveSourceTiming &&
      (content.source_fps_num == 0u || content.source_fps_den == 0u)) {
    return false;
  }
  if (content.source_type == MediaSourceType::Video &&
      (content.source_fps_num == 0u || content.source_fps_den == 0u)) {
    return false;
  }
  if (content.timing_mode == MediaTimingMode::InterpretAsFps &&
      (content.interpret_fps_num == 0u || content.interpret_fps_den == 0u)) {
    return false;
  }
  return true;
}

inline bool audio_content_schema_valid(const AudioLayerContent& content) {
  return content.imported_source_id != 0u &&
         std::isfinite(content.gain) &&
         std::isfinite(content.pan) &&
         content.source_start_sample >= 0 &&
         content.source_length_samples >= 0;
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
