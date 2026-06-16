#include "common/engine_defaults.h"
#include "project/effect_instance_utils.h"
#include "project/project_document.h"

#include <gtest/gtest.h>

#include <serializer.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace {

std::size_t CountRasterLayers(const AnimationAPP::Composition &composition) {
  return static_cast<std::size_t>(
      std::count_if(composition.layers.begin(), composition.layers.end(),
                    [](const AnimationAPP::Layer &layer) {
                      return AnimationAPP::raster_content(layer) != nullptr;
                    }));
}

template <typename TValue>
bool Encode(const TValue &value, std::vector<std::uint8_t> &out_payload,
            std::string *error) {
  try {
    std::vector<unsigned char> buffer;
    zpp::serializer::memory_output_archive archive(buffer);
    archive(value);
    out_payload.assign(buffer.begin(), buffer.end());
    if (error) {
      error->clear();
    }
    return true;
  } catch (const std::exception &ex) {
    if (error) {
      *error = ex.what();
    }
    return false;
  }
}

template <typename TValue>
bool Decode(const std::uint8_t *payload, std::size_t payload_size,
            TValue &out_value, std::string *error) {
  try {
    const auto *bytes = reinterpret_cast<const unsigned char *>(payload);
    zpp::serializer::memory_view_input_archive archive(bytes, payload_size);
    archive(out_value);
    if (archive.offset() != payload_size) {
      if (error) {
        *error = "payload has trailing bytes";
      }
      return false;
    }
    if (error) {
      error->clear();
    }
    return true;
  } catch (const std::exception &ex) {
    if (error) {
      *error = ex.what();
    }
    return false;
  }
}

} // namespace

TEST(EngineProjectDocumentTest, DefaultBootstrapSatisfiesInvariants) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();

  ASSERT_EQ(document.compositions.size(), 1u);
  EXPECT_EQ(document.default_composition_id, 1u);
  AnimationAPP::Composition *composition = AnimationAPP::find_composition_by_id(
      document, document.active_composition_id);
  ASSERT_NE(composition, nullptr);
  EXPECT_EQ(composition->width,
            AnimationAPP::EngineDefaults::kCompositionWidth);
  EXPECT_EQ(composition->height,
            AnimationAPP::EngineDefaults::kCompositionHeight);
  EXPECT_EQ(composition->fps_num,
            AnimationAPP::EngineDefaults::kCompositionFpsNumerator);
  EXPECT_EQ(composition->fps_den,
            AnimationAPP::EngineDefaults::kCompositionFpsDenominator);
  EXPECT_EQ(composition->duration_frames,
            AnimationAPP::EngineDefaults::kCompositionDurationFrames);
  EXPECT_EQ(composition->bg_rgba,
            AnimationAPP::EngineDefaults::kProjectBackgroundRgba);
  EXPECT_EQ(composition->active_layer_id, 0u);

  EXPECT_TRUE(composition->layers.empty());
  EXPECT_EQ(CountRasterLayers(*composition), 0u);
  EXPECT_TRUE(AnimationAPP::validate_raster_layer_schema(document));
}

TEST(EngineProjectDocumentTest, FindHelpersReturnNullForMissingIds) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition = AnimationAPP::find_composition_by_id(
      document, document.active_composition_id);
  ASSERT_NE(composition, nullptr);

  EXPECT_EQ(AnimationAPP::find_composition_by_id(document, 999999u), nullptr);
  EXPECT_EQ(AnimationAPP::find_layer_by_id(*composition, 999999u), nullptr);
}

TEST(EngineProjectDocumentTest, EmptyCompositionSerializationRoundTrip) {
  AnimationAPP::ProjectDocument source =
      AnimationAPP::make_default_project_document();

  std::vector<std::uint8_t> payload;
  std::string error;
  ASSERT_TRUE(Encode(source, payload, &error)) << error;
  ASSERT_FALSE(payload.empty());

  AnimationAPP::ProjectDocument decoded;
  ASSERT_TRUE(Decode(payload.data(), payload.size(), decoded, &error)) << error;

  ASSERT_EQ(decoded.compositions.size(), source.compositions.size());
  EXPECT_EQ(decoded.active_composition_id, source.active_composition_id);
  EXPECT_EQ(decoded.default_composition_id, source.default_composition_id);

  AnimationAPP::Composition *composition = AnimationAPP::find_composition_by_id(
      decoded, decoded.active_composition_id);
  ASSERT_NE(composition, nullptr);
  EXPECT_EQ(composition->active_layer_id, 0u);
  EXPECT_TRUE(composition->layers.empty());
  EXPECT_EQ(CountRasterLayers(*composition), 0u);
  EXPECT_EQ(composition->fps_num, source.compositions[0].fps_num);
  EXPECT_EQ(composition->fps_den, source.compositions[0].fps_den);
  EXPECT_EQ(composition->bg_rgba, source.compositions[0].bg_rgba);
  EXPECT_EQ(decoded.compositions[0].render_revision,
            source.compositions[0].render_revision);
  EXPECT_EQ(decoded.compositions[0].structure_revision,
            source.compositions[0].structure_revision);
}

TEST(EngineProjectDocumentTest, LayerKindAndPropertyAddressEnumsStayStable) {
  EXPECT_EQ(static_cast<std::uint8_t>(AnimationAPP::LayerKind::Raster), 0u);
  EXPECT_EQ(static_cast<std::uint8_t>(AnimationAPP::LayerKind::Media), 1u);
  EXPECT_EQ(static_cast<std::uint8_t>(AnimationAPP::LayerKind::Composition),
            2u);
  EXPECT_EQ(static_cast<std::uint8_t>(AnimationAPP::LayerKind::Audio), 3u);

  EXPECT_EQ(
      static_cast<std::uint8_t>(AnimationAPP::PropertyDomain::LayerTransform),
      0u);
  EXPECT_EQ(
      static_cast<std::uint8_t>(AnimationAPP::PropertyDomain::LayerOpacity),
      1u);
  EXPECT_EQ(static_cast<std::uint8_t>(
                AnimationAPP::PropertyDomain::LayerEffectParameter),
            2u);
  EXPECT_EQ(static_cast<std::uint8_t>(AnimationAPP::PropertyDomain::LayerAudio),
            3u);
  EXPECT_EQ(static_cast<std::uint8_t>(AnimationAPP::PropertyDomain::LayerMask),
            4u);

  AnimationAPP::PropertyAddress address;
  address.composition_id = 7u;
  address.layer_id = 11u;
  address.domain = AnimationAPP::PropertyDomain::LayerEffectParameter;
  address.slot_index = 2u;
  address.component_index = 3u;

  EXPECT_EQ(address.composition_id, 7u);
  EXPECT_EQ(address.layer_id, 11u);
  EXPECT_EQ(address.domain, AnimationAPP::PropertyDomain::LayerEffectParameter);
  EXPECT_EQ(address.slot_index, 2u);
  EXPECT_EQ(address.component_index, 3u);
}

TEST(EngineProjectDocumentTest, MediaEnumsStayStable) {
  EXPECT_EQ(
      static_cast<std::uint8_t>(AnimationAPP::MediaSourceType::StaticImage),
      0u);
  EXPECT_EQ(
      static_cast<std::uint8_t>(AnimationAPP::MediaSourceType::ImageSequence),
      1u);
  EXPECT_EQ(static_cast<std::uint8_t>(AnimationAPP::MediaSourceType::Video),
            2u);
  EXPECT_EQ(static_cast<std::uint8_t>(AnimationAPP::MediaSourceType::Audio),
            3u);

  EXPECT_EQ(static_cast<std::uint8_t>(AnimationAPP::MediaAlphaMode::Opaque),
            0u);
  EXPECT_EQ(static_cast<std::uint8_t>(AnimationAPP::MediaAlphaMode::Straight),
            1u);
  EXPECT_EQ(
      static_cast<std::uint8_t>(AnimationAPP::MediaAlphaMode::Premultiplied),
      2u);

  EXPECT_EQ(static_cast<std::uint8_t>(
                AnimationAPP::MediaTimingMode::PreserveSourceTiming),
            0u);
  EXPECT_EQ(static_cast<std::uint8_t>(
                AnimationAPP::MediaTimingMode::UseCompositionFps),
            1u);
  EXPECT_EQ(
      static_cast<std::uint8_t>(AnimationAPP::MediaTimingMode::InterpretAsFps),
      2u);
  EXPECT_EQ(static_cast<std::uint8_t>(
                AnimationAPP::MediaTimingMode::StretchToLayerRange),
            3u);
}

TEST(EngineProjectDocumentTest,
     MediaLayerSerializationRoundTripPreservesMetadata) {
  AnimationAPP::ProjectDocument source =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition =
      AnimationAPP::find_default_composition(source);
  ASSERT_NE(composition, nullptr);

  AnimationAPP::Layer layer;
  layer.id = 99u;
  layer.name = "Media 99";
  layer.kind = AnimationAPP::LayerKind::Media;
  layer.visible = true;
  layer.locked = true;
  layer.opacity = 0.8f;
  layer.blend_mode = AnimationAPP::BlendMode::Screen;
  layer.frame_range.start_frame = 4;
  layer.frame_range.end_frame_exclusive = 76;
  layer.transform.position = {12.0f, -8.0f};
  layer.transform.anchor = {960.0f, 540.0f};
  layer.render_revision = 3u;
  layer.transform_revision = 4u;
  layer.content_revision = 5u;

  AnimationAPP::MediaLayerContent &media = layer.content.media;
  media.source_type = AnimationAPP::MediaSourceType::Video;
  media.primary_uri = "file:///D:/media/shot001.mov";
  media.stream_index = 2u;
  media.width = 1920u;
  media.height = 1080u;
  media.source_fps_num = 24000u;
  media.source_fps_den = 1001u;
  media.interpret_fps_num = 24u;
  media.interpret_fps_den = 1u;
  media.duration_frames = 144u;
  media.source_in_frame = 10;
  media.source_out_frame_exclusive = 154;
  media.source_in_seconds = 0.417;
  media.source_out_seconds = 6.417;
  media.playback_rate = 0.5f;
  media.timing_mode = AnimationAPP::MediaTimingMode::PreserveSourceTiming;
  media.source_revision = 123456789u;
  media.alpha_mode = AnimationAPP::MediaAlphaMode::Straight;

  composition->layers.push_back(layer);
  composition->active_layer_id = layer.id;

  std::vector<std::uint8_t> payload;
  std::string error;
  ASSERT_TRUE(Encode(source, payload, &error)) << error;

  AnimationAPP::ProjectDocument decoded;
  ASSERT_TRUE(Decode(payload.data(), payload.size(), decoded, &error)) << error;

  AnimationAPP::Composition *decoded_composition =
      AnimationAPP::find_default_composition(decoded);
  ASSERT_NE(decoded_composition, nullptr);
  ASSERT_EQ(decoded_composition->layers.size(), 1u);
  const AnimationAPP::Layer &decoded_layer =
      decoded_composition->layers.front();
  EXPECT_EQ(decoded_layer.kind, AnimationAPP::LayerKind::Media);
  EXPECT_TRUE(decoded_layer.visible);
  EXPECT_TRUE(decoded_layer.locked);
  EXPECT_FLOAT_EQ(decoded_layer.opacity, 0.8f);
  EXPECT_EQ(decoded_layer.blend_mode, AnimationAPP::BlendMode::Screen);
  EXPECT_EQ(decoded_layer.frame_range.start_frame, 4);
  EXPECT_EQ(decoded_layer.frame_range.end_frame_exclusive, 76);

  const AnimationAPP::MediaLayerContent *decoded_media =
      AnimationAPP::media_content(decoded_layer);
  ASSERT_NE(decoded_media, nullptr);
  EXPECT_EQ(decoded_media->source_type, AnimationAPP::MediaSourceType::Video);
  EXPECT_EQ(decoded_media->primary_uri, "file:///D:/media/shot001.mov");
  EXPECT_EQ(decoded_media->stream_index, 2u);
  EXPECT_EQ(decoded_media->width, 1920u);
  EXPECT_EQ(decoded_media->height, 1080u);
  EXPECT_EQ(decoded_media->source_fps_num, 24000u);
  EXPECT_EQ(decoded_media->source_fps_den, 1001u);
  EXPECT_EQ(decoded_media->interpret_fps_num, 24u);
  EXPECT_EQ(decoded_media->interpret_fps_den, 1u);
  EXPECT_EQ(decoded_media->duration_frames, 144u);
  EXPECT_EQ(decoded_media->source_in_frame, 10);
  EXPECT_EQ(decoded_media->source_out_frame_exclusive, 154);
  EXPECT_DOUBLE_EQ(decoded_media->source_in_seconds, 0.417);
  EXPECT_DOUBLE_EQ(decoded_media->source_out_seconds, 6.417);
  EXPECT_FLOAT_EQ(decoded_media->playback_rate, 0.5f);
  EXPECT_EQ(decoded_media->timing_mode,
            AnimationAPP::MediaTimingMode::PreserveSourceTiming);
  EXPECT_EQ(decoded_media->source_revision, 123456789u);
  EXPECT_EQ(decoded_media->alpha_mode, AnimationAPP::MediaAlphaMode::Straight);
}

TEST(EngineProjectDocumentTest,
     AudioLayerSerializationRoundTripPreservesMetadata) {
  AnimationAPP::ProjectDocument source =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition =
      AnimationAPP::find_default_composition(source);
  ASSERT_NE(composition, nullptr);

  AnimationAPP::Layer layer;
  layer.id = 55u;
  layer.name = "Voice";
  layer.kind = AnimationAPP::LayerKind::Audio;
  layer.visible = true;
  layer.audio_enabled = false;
  layer.locked = false;
  layer.frame_range.start_frame = 12;
  layer.frame_range.end_frame_exclusive = 96;
  layer.content.audio.imported_source_id = 77u;
  layer.content.audio.stream_index = 1u;
  layer.content.audio.source_start_sample = 2048;
  layer.content.audio.source_length_samples = 4096;
  layer.content.audio.gain = 0.75f;
  layer.content.audio.pan = -0.25f;
  layer.content.audio.solo = false;

  composition->layers.push_back(layer);
  composition->active_layer_id = layer.id;

  std::vector<std::uint8_t> payload;
  std::string error;
  ASSERT_TRUE(Encode(source, payload, &error)) << error;

  AnimationAPP::ProjectDocument decoded;
  ASSERT_TRUE(Decode(payload.data(), payload.size(), decoded, &error)) << error;

  AnimationAPP::Composition *decoded_composition =
      AnimationAPP::find_default_composition(decoded);
  ASSERT_NE(decoded_composition, nullptr);
  ASSERT_EQ(decoded_composition->layers.size(), 1u);
  const AnimationAPP::Layer &decoded_layer =
      decoded_composition->layers.front();
  EXPECT_EQ(decoded_layer.kind, AnimationAPP::LayerKind::Audio);

  const AnimationAPP::AudioLayerContent *decoded_audio =
      AnimationAPP::audio_content(decoded_layer);
  ASSERT_NE(decoded_audio, nullptr);
  EXPECT_EQ(decoded_audio->imported_source_id, 77u);
  EXPECT_EQ(decoded_audio->stream_index, 1u);
  EXPECT_EQ(decoded_audio->source_start_sample, 2048);
  EXPECT_EQ(decoded_audio->source_length_samples, 4096);
  EXPECT_FLOAT_EQ(decoded_audio->gain, 0.75f);
  EXPECT_FLOAT_EQ(decoded_audio->pan, -0.25f);
  EXPECT_FALSE(decoded_layer.audio_enabled);
  EXPECT_FALSE(decoded_audio->solo);
}

TEST(EngineProjectDocumentTest, InvalidLegacyLayerKindCannotBeSerialized) {
  AnimationAPP::Layer layer;
  layer.kind = static_cast<AnimationAPP::LayerKind>(4u);

  std::vector<std::uint8_t> payload;
  std::string error;
  EXPECT_FALSE(Encode(layer, payload, &error));
}

TEST(EngineProjectDocumentTest,
     LayerAnimationChannelAddressMappingStaysStable) {
  const AnimationAPP::PropertyAddress position_x =
      AnimationAPP::make_layer_animation_property_address(
          7u, 11u, AnimationAPP::LayerAnimationChannelId::PositionX);
  EXPECT_EQ(position_x.composition_id, 7u);
  EXPECT_EQ(position_x.layer_id, 11u);
  EXPECT_EQ(position_x.domain, AnimationAPP::PropertyDomain::LayerTransform);
  EXPECT_EQ(position_x.slot_index, 1u);
  EXPECT_EQ(position_x.component_index, 0u);

  const AnimationAPP::PropertyAddress opacity =
      AnimationAPP::make_layer_animation_property_address(
          7u, 11u, AnimationAPP::LayerAnimationChannelId::Opacity);
  EXPECT_EQ(opacity.domain, AnimationAPP::PropertyDomain::LayerOpacity);
  EXPECT_EQ(opacity.slot_index, 0u);
  EXPECT_EQ(opacity.component_index, 0u);

  const AnimationAPP::PropertyAddress audio_gain =
      AnimationAPP::make_layer_animation_property_address(
          7u, 11u, AnimationAPP::LayerAnimationChannelId::AudioGain);
  EXPECT_EQ(audio_gain.domain, AnimationAPP::PropertyDomain::LayerAudio);
  EXPECT_EQ(audio_gain.slot_index, 0u);
  EXPECT_EQ(audio_gain.component_index, 0u);

  const AnimationAPP::PropertyAddress audio_pan =
      AnimationAPP::make_layer_animation_property_address(
          7u, 11u, AnimationAPP::LayerAnimationChannelId::AudioPan);
  EXPECT_EQ(audio_pan.domain, AnimationAPP::PropertyDomain::LayerAudio);
  EXPECT_EQ(audio_pan.slot_index, 1u);
  EXPECT_EQ(audio_pan.component_index, 0u);

  const AnimationAPP::PropertyAddress audio_muted =
      AnimationAPP::make_layer_animation_property_address(
          7u, 11u, AnimationAPP::LayerAnimationChannelId::AudioMuted);
  EXPECT_EQ(audio_muted.domain, AnimationAPP::PropertyDomain::LayerAudio);
  EXPECT_EQ(audio_muted.slot_index, 2u);
  EXPECT_EQ(audio_muted.component_index, 0u);

  const AnimationAPP::PropertyAddress audio_solo =
      AnimationAPP::make_layer_animation_property_address(
          7u, 11u, AnimationAPP::LayerAnimationChannelId::AudioSolo);
  EXPECT_EQ(audio_solo.domain, AnimationAPP::PropertyDomain::LayerAudio);
  EXPECT_EQ(audio_solo.slot_index, 3u);
  EXPECT_EQ(audio_solo.component_index, 0u);
}

TEST(EngineProjectDocumentTest,
     EvaluateLayerPropertiesUsesAnimatedChannelValues) {
  AnimationAPP::Layer layer;
  layer.opacity = 0.25f;
  layer.transform.position = {10.0f, 20.0f};
  layer.transform.scale = {1.0f, 1.0f};

  AnimationAPP::AnimationChannel position_x;
  position_x.domain = AnimationAPP::PropertyDomain::LayerTransform;
  position_x.slot_index = 1u;
  position_x.component_index = 0u;
  position_x.keyframes.push_back(
      {AnimationAPP::FrameTime{0}, 10.0f,
       AnimationAPP::AnimationInterpolationMode::Linear});
  position_x.keyframes.push_back(
      {AnimationAPP::FrameTime{10}, 30.0f,
       AnimationAPP::AnimationInterpolationMode::Linear});

  AnimationAPP::AnimationChannel opacity;
  opacity.domain = AnimationAPP::PropertyDomain::LayerOpacity;
  opacity.slot_index = 0u;
  opacity.component_index = 0u;
  opacity.keyframes.push_back({AnimationAPP::FrameTime{0}, 0.25f,
                               AnimationAPP::AnimationInterpolationMode::Hold});
  opacity.keyframes.push_back({AnimationAPP::FrameTime{5}, 0.75f,
                               AnimationAPP::AnimationInterpolationMode::Hold});

  layer.animation.channels.push_back(position_x);
  layer.animation.channels.push_back(opacity);

  const AnimationAPP::EvaluatedLayerProperties evaluated =
      AnimationAPP::evaluate_layer_properties(layer,
                                              AnimationAPP::FrameTime{5});
  EXPECT_TRUE(evaluated.has_animated_value);
  EXPECT_FLOAT_EQ(evaluated.transform.position[0], 20.0f);
  EXPECT_FLOAT_EQ(evaluated.transform.position[1], 20.0f);
  EXPECT_FLOAT_EQ(evaluated.opacity, 0.75f);
}

TEST(EngineProjectDocumentTest,
     EvaluateLayerEffectsUsesAnimatedParameterChannels) {
  AnimationAPP::Layer layer;

  AnimationAPP::Effect blur;
  blur.effect_id = "app.effects.fast_blur";
  blur.enabled = true;
  blur.parameters = {
      {"radiusX", 1.0f},
      {"radiusY", 2.0f},
      {"repeatEdgePixels", false},
      {"blendOpacity", AnimationAPP::EffectPercentValue{1.0f}},
  };
  blur.parameter_slots = {
      "radiusX",
      "radiusY",
      "repeatEdgePixels",
      "blendOpacity",
  };
  layer.effect_stack.add(blur);

  AnimationAPP::AnimationChannel blur_radius;
  blur_radius.domain = AnimationAPP::PropertyDomain::LayerEffectParameter;
  blur_radius.slot_index = 0u;
  blur_radius.component_index = 0u;
  blur_radius.keyframes.push_back(
      {AnimationAPP::FrameTime{0}, 1.0f,
       AnimationAPP::AnimationInterpolationMode::Linear});
  blur_radius.keyframes.push_back(
      {AnimationAPP::FrameTime{10}, 3.0f,
       AnimationAPP::AnimationInterpolationMode::Linear});

  AnimationAPP::AnimationChannel blur_mix;
  blur_mix.domain = AnimationAPP::PropertyDomain::LayerEffectParameter;
  blur_mix.slot_index = 0u;
  blur_mix.component_index = 3u;
  blur_mix.keyframes.push_back(
      {AnimationAPP::FrameTime{0}, 1.0f,
       AnimationAPP::AnimationInterpolationMode::Hold});
  blur_mix.keyframes.push_back(
      {AnimationAPP::FrameTime{5}, 0.25f,
       AnimationAPP::AnimationInterpolationMode::Hold});

  layer.animation.channels.push_back(blur_radius);
  layer.animation.channels.push_back(blur_mix);

  bool has_animated_value = false;
  const std::vector<AnimationAPP::Effect> evaluated =
      AnimationAPP::evaluate_layer_effects(layer, AnimationAPP::FrameTime{5},
                                           &has_animated_value);

  ASSERT_EQ(evaluated.size(), 1u);
  EXPECT_TRUE(has_animated_value);
  EXPECT_EQ(evaluated[0].effect_id, "app.effects.fast_blur");
  EXPECT_TRUE(evaluated[0].enabled);
  EXPECT_FLOAT_EQ(
      *AnimationAPP::effect_parameter_scalar_value(
          evaluated[0].parameters.at("radiusX")),
      2.0f);
  EXPECT_FLOAT_EQ(
      *AnimationAPP::effect_parameter_scalar_value(
          evaluated[0].parameters.at("radiusY")),
      2.0f);
  EXPECT_FLOAT_EQ(
      *AnimationAPP::effect_parameter_scalar_value(
          evaluated[0].parameters.at("repeatEdgePixels")),
      0.0f);
  EXPECT_FLOAT_EQ(
      *AnimationAPP::effect_parameter_scalar_value(
          evaluated[0].parameters.at("blendOpacity")),
      0.25f);
}

TEST(EngineProjectDocumentTest,
     EvaluateAudioLayerPropertiesUsesAnimatedChannels) {
  AnimationAPP::Layer layer;
  layer.kind = AnimationAPP::LayerKind::Audio;
  layer.audio_enabled = true;
  layer.content.audio.gain = 1.0f;
  layer.content.audio.pan = 0.0f;
  layer.content.audio.solo = false;

  AnimationAPP::AnimationChannel gain;
  gain.domain = AnimationAPP::PropertyDomain::LayerAudio;
  gain.slot_index = 0u;
  gain.component_index = 0u;
  gain.keyframes.push_back({AnimationAPP::FrameTime{0}, 1.0f,
                            AnimationAPP::AnimationInterpolationMode::Linear});
  gain.keyframes.push_back({AnimationAPP::FrameTime{10}, 0.5f,
                            AnimationAPP::AnimationInterpolationMode::Linear});

  AnimationAPP::AnimationChannel pan;
  pan.domain = AnimationAPP::PropertyDomain::LayerAudio;
  pan.slot_index = 1u;
  pan.component_index = 0u;
  pan.keyframes.push_back({AnimationAPP::FrameTime{0}, -1.0f,
                           AnimationAPP::AnimationInterpolationMode::Linear});
  pan.keyframes.push_back({AnimationAPP::FrameTime{10}, 1.0f,
                           AnimationAPP::AnimationInterpolationMode::Linear});

  AnimationAPP::AnimationChannel muted;
  muted.domain = AnimationAPP::PropertyDomain::LayerAudio;
  muted.slot_index = 2u;
  muted.component_index = 0u;
  muted.keyframes.push_back({AnimationAPP::FrameTime{0}, 1.0f,
                             AnimationAPP::AnimationInterpolationMode::Hold});
  muted.keyframes.push_back({AnimationAPP::FrameTime{5}, 0.0f,
                             AnimationAPP::AnimationInterpolationMode::Hold});

  AnimationAPP::AnimationChannel solo;
  solo.domain = AnimationAPP::PropertyDomain::LayerAudio;
  solo.slot_index = 3u;
  solo.component_index = 0u;
  solo.keyframes.push_back({AnimationAPP::FrameTime{0}, 0.0f,
                            AnimationAPP::AnimationInterpolationMode::Hold});
  solo.keyframes.push_back({AnimationAPP::FrameTime{5}, 1.0f,
                            AnimationAPP::AnimationInterpolationMode::Hold});

  layer.animation.channels.push_back(gain);
  layer.animation.channels.push_back(pan);
  layer.animation.channels.push_back(muted);
  layer.animation.channels.push_back(solo);

  const AnimationAPP::EvaluatedAudioLayerProperties evaluated =
      AnimationAPP::evaluate_audio_layer_properties(layer,
                                                    AnimationAPP::FrameTime{5});
  EXPECT_TRUE(evaluated.has_animated_value);
  EXPECT_FLOAT_EQ(evaluated.gain, 0.75f);
  EXPECT_FLOAT_EQ(evaluated.pan, 0.0f);
  EXPECT_FALSE(evaluated.muted);
  EXPECT_TRUE(evaluated.solo);

  layer.audio_enabled = false;
  EXPECT_TRUE(AnimationAPP::evaluate_audio_layer_properties(
                  layer, AnimationAPP::FrameTime{0})
                  .muted);
}

TEST(EngineProjectDocumentTest, EvaluatedEffectsCacheKeysBySubframeUnits) {
  AnimationAPP::Layer layer;
  layer.id = 7u;

  AnimationAPP::Effect blur;
  blur.effect_id = "app.effects.fast_blur";
  blur.enabled = true;
  blur.parameters = {
      {"radiusX", 0.0f},
  };
  blur.parameter_slots = {"radiusX"};
  layer.effect_stack.add(blur);

  AnimationAPP::AnimationChannel blur_radius;
  blur_radius.domain = AnimationAPP::PropertyDomain::LayerEffectParameter;
  blur_radius.slot_index = 0u;
  blur_radius.component_index = 0u;
  blur_radius.keyframes.push_back(
      {AnimationAPP::FrameTime{0, 0u}, 0.0f,
       AnimationAPP::AnimationInterpolationMode::Linear});
  blur_radius.keyframes.push_back(
      {AnimationAPP::FrameTime{0, AnimationAPP::FrameTime::kSubframeResolution /
                                      2u},
       10.0f, AnimationAPP::AnimationInterpolationMode::Linear});
  layer.animation.channels.push_back(blur_radius);

  AnimationAPP::EvaluatedEffectsCache cache;
  const std::vector<AnimationAPP::Effect> &start =
      AnimationAPP::evaluate_layer_effects_cached(
          cache, layer, AnimationAPP::FrameTime{0, 0u});
  const std::vector<AnimationAPP::Effect> &half =
      AnimationAPP::evaluate_layer_effects_cached(
          cache, layer,
          AnimationAPP::FrameTime{
              0, AnimationAPP::FrameTime::kSubframeResolution / 2u});

  ASSERT_EQ(start.size(), 1u);
  ASSERT_EQ(half.size(), 1u);
  EXPECT_FLOAT_EQ(
      *AnimationAPP::effect_parameter_scalar_value(
          start[0].parameters.at("radiusX")),
      0.0f);
  EXPECT_FLOAT_EQ(
      *AnimationAPP::effect_parameter_scalar_value(
          half[0].parameters.at("radiusX")),
      10.0f);
}

TEST(EngineProjectDocumentTest,
     DetachedCompositionDoesNotChangeDefaultUntilSet) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();

  AnimationAPP::CompositionCreateParams params;
  params.width = 640u;
  params.height = 360u;
  params.duration_frames = 24u;
  AnimationAPP::Composition *detached =
      AnimationAPP::create_composition(document, params);
  ASSERT_NE(detached, nullptr);
  EXPECT_NE(detached->id, document.default_composition_id);
  EXPECT_EQ(detached->active_layer_id, 0u);
  EXPECT_TRUE(detached->layers.empty());
  EXPECT_EQ(CountRasterLayers(*detached), 0u);
  EXPECT_EQ(detached->fps_num, params.fps_num);
  EXPECT_EQ(detached->fps_den, params.fps_den);
  EXPECT_EQ(AnimationAPP::find_default_composition(document)->id, 1u);
  EXPECT_EQ(document.active_composition_id, 1u);

  ASSERT_TRUE(AnimationAPP::set_default_composition(document, detached->id));
  EXPECT_EQ(AnimationAPP::find_default_composition(document)->id, detached->id);
}

TEST(EngineProjectDocumentTest,
     LayerAnimationRoundTripsThroughProjectSerialization) {
  AnimationAPP::ProjectDocument source =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition =
      AnimationAPP::find_default_composition(source);
  ASSERT_NE(composition, nullptr);
  AnimationAPP::Layer *layer = AnimationAPP::create_raster_layer(
      source, composition->id,
      AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(layer, nullptr);
  const std::uint32_t layer_id = layer->id;

  AnimationAPP::AnimationChannel rotation;
  rotation.domain = AnimationAPP::PropertyDomain::LayerTransform;
  rotation.slot_index = 3u;
  rotation.component_index = 0u;
  rotation.keyframes.push_back(
      {AnimationAPP::FrameTime{0}, 0.0f,
       AnimationAPP::AnimationInterpolationMode::Linear});
  rotation.keyframes.push_back(
      {AnimationAPP::FrameTime{12}, 1.5707963f,
       AnimationAPP::AnimationInterpolationMode::Linear});

  AnimationAPP::AnimationChannel opacity;
  opacity.domain = AnimationAPP::PropertyDomain::LayerOpacity;
  opacity.slot_index = 0u;
  opacity.component_index = 0u;
  opacity.keyframes.push_back({AnimationAPP::FrameTime{0}, 1.0f,
                               AnimationAPP::AnimationInterpolationMode::Hold});
  opacity.keyframes.push_back({AnimationAPP::FrameTime{8}, 0.5f,
                               AnimationAPP::AnimationInterpolationMode::Hold});

  layer->animation.channels.push_back(rotation);
  layer->animation.channels.push_back(opacity);

  std::vector<std::uint8_t> payload;
  std::string error;
  ASSERT_TRUE(Encode(source, payload, &error)) << error;

  AnimationAPP::ProjectDocument decoded;
  ASSERT_TRUE(Decode(payload.data(), payload.size(), decoded, &error)) << error;

  composition = AnimationAPP::find_default_composition(decoded);
  ASSERT_NE(composition, nullptr);
  layer = AnimationAPP::find_layer_by_id(*composition, layer_id);
  ASSERT_NE(layer, nullptr);
  ASSERT_EQ(layer->animation.channels.size(), 2u);
  EXPECT_EQ(layer->animation.channels[0].keyframes.size(), 2u);
  EXPECT_EQ(layer->animation.channels[1].keyframes.size(), 2u);

  const AnimationAPP::EvaluatedLayerProperties evaluated =
      AnimationAPP::evaluate_layer_properties(*layer,
                                              AnimationAPP::FrameTime{8});
  EXPECT_NEAR(evaluated.transform.rotation_radians, 1.5707963f * (8.0f / 12.0f),
              1e-5f);
  EXPECT_FLOAT_EQ(evaluated.opacity, 0.5f);
}

TEST(EngineProjectDocumentTest,
     BezierEvaluationHonorsExplicitHandleFrameDistance) {
  AnimationAPP::AnimationChannel default_handle;
  default_handle.domain = AnimationAPP::PropertyDomain::LayerTransform;
  default_handle.slot_index = 1u;
  default_handle.component_index = 0u;
  default_handle.keyframes.push_back(AnimationAPP::AnimationKeyframe{
      AnimationAPP::FrameTime{0}, 0.0f,
      AnimationAPP::AnimationInterpolationMode::ManualBezier,
      AnimationAPP::AnimationTangentMode::Manual,
      AnimationAPP::AnimationTangentMode::Manual, 0.0f, 8.0f});
  default_handle.keyframes.push_back(AnimationAPP::AnimationKeyframe{
      AnimationAPP::FrameTime{12}, 12.0f,
      AnimationAPP::AnimationInterpolationMode::ManualBezier,
      AnimationAPP::AnimationTangentMode::Manual,
      AnimationAPP::AnimationTangentMode::Manual, 0.0f, 0.0f});

  AnimationAPP::AnimationChannel weighted_handle = default_handle;
  weighted_handle.keyframes[0].out_tangent_frame_delta = 1.0f;
  AnimationAPP::AnimationChannel backward_handle = default_handle;
  backward_handle.keyframes[0].out_tangent_frame_delta = -3.0f;

  const float default_value = AnimationAPP::evaluate_animation_channel(
      default_handle, AnimationAPP::FrameTime{6}, 0.0f);
  const float weighted_value = AnimationAPP::evaluate_animation_channel(
      weighted_handle, AnimationAPP::FrameTime{6}, 0.0f);
  const float backward_value = AnimationAPP::evaluate_animation_channel(
      backward_handle, AnimationAPP::FrameTime{6}, 0.0f);

  EXPECT_GT(std::abs(default_value - weighted_value), 0.0001f);
  EXPECT_TRUE(std::isfinite(backward_value));
  EXPECT_GT(std::abs(default_value - backward_value), 0.0001f);
}

TEST(EngineProjectDocumentTest,
     SetLayerPropertiesWritesKeysForAnimatedChannelsAtActiveFrame) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition =
      AnimationAPP::find_default_composition(document);
  ASSERT_NE(composition, nullptr);
  composition->active_frame = AnimationAPP::FrameTime{5};

  AnimationAPP::Layer *layer = AnimationAPP::create_raster_layer(
      document, composition->id,
      AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(layer, nullptr);
  layer->transform.position = {10.0f, 20.0f};
  layer->opacity = 0.25f;

  AnimationAPP::AnimationChannel position_x;
  position_x.domain = AnimationAPP::PropertyDomain::LayerTransform;
  position_x.slot_index = 1u;
  position_x.component_index = 0u;
  position_x.keyframes.push_back(
      {AnimationAPP::FrameTime{0}, 10.0f,
       AnimationAPP::AnimationInterpolationMode::Linear});
  position_x.keyframes.push_back(
      {AnimationAPP::FrameTime{10}, 30.0f,
       AnimationAPP::AnimationInterpolationMode::Linear});

  AnimationAPP::AnimationChannel opacity;
  opacity.domain = AnimationAPP::PropertyDomain::LayerOpacity;
  opacity.slot_index = 0u;
  opacity.component_index = 0u;
  opacity.keyframes.push_back({AnimationAPP::FrameTime{0}, 0.25f,
                               AnimationAPP::AnimationInterpolationMode::Hold});

  layer->animation.channels.push_back(position_x);
  layer->animation.channels.push_back(opacity);

  AnimationAPP::LayerTransform next_transform = layer->transform;
  next_transform.position[0] = 80.0f;
  next_transform.position[1] = 45.0f;
  ASSERT_TRUE(AnimationAPP::set_layer_properties(
      document, composition->id, layer->id, next_transform, 0.6f));

  ASSERT_EQ(layer->animation.channels[0].keyframes.size(), 3u);
  EXPECT_EQ(layer->animation.channels[0].keyframes[1].frame.frame_index, 5);
  EXPECT_FLOAT_EQ(layer->animation.channels[0].keyframes[1].value, 80.0f);
  ASSERT_EQ(layer->animation.channels[1].keyframes.size(), 2u);
  EXPECT_EQ(layer->animation.channels[1].keyframes[1].frame.frame_index, 5);
  EXPECT_FLOAT_EQ(layer->animation.channels[1].keyframes[1].value, 0.6f);
  EXPECT_FLOAT_EQ(layer->transform.position[0], 10.0f);
  EXPECT_FLOAT_EQ(layer->transform.position[1], 45.0f);

  const AnimationAPP::EvaluatedLayerProperties evaluated =
      AnimationAPP::evaluate_layer_properties(*layer,
                                              composition->active_frame);
  EXPECT_FLOAT_EQ(evaluated.transform.position[0], 80.0f);
  EXPECT_FLOAT_EQ(evaluated.transform.position[1], 45.0f);
  EXPECT_FLOAT_EQ(evaluated.opacity, 0.6f);
}

TEST(EngineProjectDocumentTest, CompositionLayerRejectsCycles) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::CompositionCreateParams params;
  params.width = 320u;
  params.height = 240u;
  params.duration_frames = 12u;
  AnimationAPP::Composition *child =
      AnimationAPP::create_composition(document, params);
  ASSERT_NE(child, nullptr);

  AnimationAPP::Layer *root_layer = AnimationAPP::create_composition_layer(
      document, document.default_composition_id, child->id);
  ASSERT_NE(root_layer, nullptr);
  EXPECT_EQ(root_layer->kind, AnimationAPP::LayerKind::Composition);
  const AnimationAPP::CompositionLayerContent *root_layer_content =
      AnimationAPP::composition_content(*root_layer);
  ASSERT_NE(root_layer_content, nullptr);
  EXPECT_EQ(root_layer_content->source_composition_id, child->id);

  EXPECT_TRUE(AnimationAPP::composition_reference_would_cycle(
      document, child->id, document.default_composition_id));
  EXPECT_EQ(AnimationAPP::create_composition_layer(
                document, child->id, document.default_composition_id),
            nullptr);
}

TEST(EngineProjectDocumentTest, SetLayerLabelSlotMutatesLayerOnly) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition =
      AnimationAPP::find_default_composition(document);
  ASSERT_NE(composition, nullptr);
  AnimationAPP::Layer *layer = AnimationAPP::create_raster_layer(
      document, composition->id,
      AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(layer, nullptr);
  const std::uint64_t structure_revision = composition->structure_revision;
  const std::uint64_t render_revision = composition->render_revision;

  ASSERT_TRUE(AnimationAPP::set_layer_label_slot(document, composition->id,
                                                 layer->id, 13u));
  EXPECT_EQ(layer->label_slot, 13u);
  EXPECT_GT(composition->structure_revision, structure_revision);
  EXPECT_EQ(composition->render_revision, render_revision);
  EXPECT_FALSE(AnimationAPP::set_layer_label_slot(document, composition->id,
                                                  999999u, 1u));
}

TEST(EngineProjectDocumentTest,
     SetLayerBlendModeUpdatesRenderRevisionAndRejectsAudioLayer) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition =
      AnimationAPP::find_default_composition(document);
  ASSERT_NE(composition, nullptr);

  AnimationAPP::Layer *raster_layer = AnimationAPP::create_raster_layer(
      document, composition->id,
      AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(raster_layer, nullptr);
  const std::uint32_t raster_layer_id = raster_layer->id;

  const std::uint64_t layer_render_revision = raster_layer->render_revision;
  const std::uint64_t composition_render_revision =
      composition->render_revision;
  ASSERT_TRUE(AnimationAPP::set_layer_blend_mode(
      document, composition->id, raster_layer->id,
      AnimationAPP::BlendMode::Multiply));
  EXPECT_EQ(raster_layer->blend_mode, AnimationAPP::BlendMode::Multiply);
  EXPECT_GT(raster_layer->render_revision, layer_render_revision);
  EXPECT_GT(composition->render_revision, composition_render_revision);

  const std::uint64_t unchanged_layer_revision = raster_layer->render_revision;
  const std::uint64_t unchanged_composition_revision =
      composition->render_revision;
  ASSERT_TRUE(AnimationAPP::set_layer_blend_mode(
      document, composition->id, raster_layer->id,
      AnimationAPP::BlendMode::Multiply));
  EXPECT_EQ(raster_layer->render_revision, unchanged_layer_revision);
  EXPECT_EQ(composition->render_revision, unchanged_composition_revision);

  AnimationAPP::AudioLayerContent audio;
  audio.imported_source_id = 7u;
  audio.source_length_samples = 48000;
  AnimationAPP::Layer *audio_layer = AnimationAPP::create_audio_layer(
      document, composition->id, audio, AnimationAPP::FrameRange{0, 24}, 0u,
      "Voice");
  ASSERT_NE(audio_layer, nullptr);
  EXPECT_FALSE(AnimationAPP::set_layer_blend_mode(
      document, composition->id, audio_layer->id,
      AnimationAPP::BlendMode::Screen));
  EXPECT_FALSE(AnimationAPP::set_layer_blend_mode(
      document, composition->id, raster_layer_id,
      static_cast<AnimationAPP::BlendMode>(999u)));
}

TEST(EngineProjectDocumentTest,
     PrecomposeLayersMovesSelectedLayersIntoNewComposition) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *root =
      AnimationAPP::find_default_composition(document);
  ASSERT_NE(root, nullptr);
  root->duration_frames = 48u;

  AnimationAPP::Layer *bottom = AnimationAPP::create_raster_layer(
      document, root->id, AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(bottom, nullptr);
  bottom->name = "Bottom";
  const std::uint32_t bottom_id = bottom->id;
  AnimationAPP::Layer *middle = AnimationAPP::create_raster_layer(
      document, root->id, AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(middle, nullptr);
  middle->name = "Middle";
  const std::uint32_t middle_id = middle->id;
  AnimationAPP::Layer *top = AnimationAPP::create_raster_layer(
      document, root->id, AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(top, nullptr);
  top->name = "Top";
  const std::uint32_t top_id = top->id;

  AnimationAPP::Layer *middle_for_exposure =
      AnimationAPP::find_layer_by_id(*root, middle_id);
  ASSERT_NE(middle_for_exposure, nullptr);
  AnimationAPP::RasterLayer *middle_raster =
      AnimationAPP::raster_content(*middle_for_exposure);
  ASSERT_NE(middle_raster, nullptr);
  middle_raster->exposures.push_back({0, 48, 1u});
  AnimationAPP::Layer *top_for_exposure =
      AnimationAPP::find_layer_by_id(*root, top_id);
  ASSERT_NE(top_for_exposure, nullptr);
  AnimationAPP::RasterLayer *top_raster =
      AnimationAPP::raster_content(*top_for_exposure);
  ASSERT_NE(top_raster, nullptr);
  top_raster->exposures.push_back({0, 48, 2u});

  EXPECT_NE(bottom_id, middle_id);
  const std::uint32_t selected_layers[] = {middle_id, top_id};
  AnimationAPP::PrecomposeLayersResult result;
  ASSERT_TRUE(AnimationAPP::precompose_layers(
      document, root->id, selected_layers, 2u, "Lineart Pre-comp", &result));

  ASSERT_TRUE(AnimationAPP::validate_raster_layer_schema(document));
  ASSERT_NE(result.composition_id, 0u);
  ASSERT_NE(result.layer_id, 0u);
  root = AnimationAPP::find_default_composition(document);
  ASSERT_NE(root, nullptr);
  ASSERT_EQ(root->layers.size(), 2u);
  EXPECT_EQ(root->layers[0].name, "Bottom");
  EXPECT_EQ(root->layers[1].kind, AnimationAPP::LayerKind::Composition);
  EXPECT_EQ(root->layers[1].name, "Lineart Pre-comp");
  const AnimationAPP::CompositionLayerContent *precomp_layer_content =
      AnimationAPP::composition_content(root->layers[1]);
  ASSERT_NE(precomp_layer_content, nullptr);
  EXPECT_EQ(precomp_layer_content->source_composition_id,
            result.composition_id);
  EXPECT_EQ(root->active_layer_id, result.layer_id);

  AnimationAPP::Composition *precomp =
      AnimationAPP::find_composition_by_id(document, result.composition_id);
  ASSERT_NE(precomp, nullptr);
  EXPECT_EQ(precomp->name, "Lineart Pre-comp");
  ASSERT_EQ(precomp->layers.size(), 2u);
  EXPECT_EQ(precomp->layers[0].name, "Middle");
  EXPECT_EQ(precomp->layers[1].name, "Top");
  EXPECT_EQ(precomp->width, root->width);
  EXPECT_EQ(precomp->height, root->height);
  EXPECT_FLOAT_EQ(precomp->bg_rgba[3], 0.0f);
  EXPECT_EQ(result.raster_runtime_remaps.size(), 2u);
  EXPECT_EQ(result.raster_runtime_remaps[0].old_composition_id, root->id);
  EXPECT_EQ(result.raster_runtime_remaps[0].new_composition_id, precomp->id);
}

TEST(EngineProjectDocumentTest,
     PrecomposeLayersRejectsSplitMaskOwnershipBoundary) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *root =
      AnimationAPP::find_default_composition(document);
  ASSERT_NE(root, nullptr);
  root->duration_frames = 24u;

  AnimationAPP::Layer *target = AnimationAPP::create_raster_layer(
      document, root->id, AnimationAPP::ExposureCreationMode::HoldUntilNext);
  const std::uint32_t target_id = target ? target->id : 0u;
  AnimationAPP::Layer *source = AnimationAPP::create_raster_layer(
      document, root->id, AnimationAPP::ExposureCreationMode::HoldUntilNext);
  const std::uint32_t source_id = source ? source->id : 0u;
  AnimationAPP::Layer *helper = AnimationAPP::create_raster_layer(
      document, root->id, AnimationAPP::ExposureCreationMode::HoldUntilNext);
  const std::uint32_t helper_id = helper ? helper->id : 0u;
  ASSERT_NE(target, nullptr);
  ASSERT_NE(source, nullptr);
  ASSERT_NE(helper, nullptr);
  ASSERT_TRUE(AnimationAPP::add_layer_mask(document, root->id, target_id,
                                           source_id, 0u, nullptr));

  AnimationAPP::PrecomposeLayersResult result;
  const std::uint32_t target_only[] = {target_id, helper_id};
  EXPECT_FALSE(AnimationAPP::precompose_layers(document, root->id, target_only,
                                               2u, "Broken Precomp", &result));
  EXPECT_TRUE(AnimationAPP::validate_raster_layer_schema(document));

  const std::uint32_t source_only[] = {source_id, helper_id};
  EXPECT_FALSE(AnimationAPP::precompose_layers(document, root->id, source_only,
                                               2u, "Broken Precomp", &result));
  EXPECT_TRUE(AnimationAPP::validate_raster_layer_schema(document));
}

TEST(EngineProjectDocumentTest,
     DeleteCompositionRejectsDefaultAndRemovesReferences) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::CompositionCreateParams params;
  params.width = 320u;
  params.height = 240u;
  params.duration_frames = 12u;
  AnimationAPP::Composition *child =
      AnimationAPP::create_composition(document, params);
  ASSERT_NE(child, nullptr);

  const std::uint32_t root_id = document.default_composition_id;
  const std::uint32_t child_id = child->id;
  ASSERT_NE(AnimationAPP::create_composition_layer(document, root_id, child_id),
            nullptr);
  document.active_composition_id = child_id;

  EXPECT_FALSE(AnimationAPP::delete_composition(document, root_id));
  ASSERT_TRUE(AnimationAPP::delete_composition(document, child_id));

  EXPECT_EQ(document.active_composition_id, root_id);
  EXPECT_EQ(document.default_composition_id, root_id);
  EXPECT_EQ(AnimationAPP::find_composition_by_id(document, child_id), nullptr);
  AnimationAPP::Composition *root =
      AnimationAPP::find_composition_by_id(document, root_id);
  ASSERT_NE(root, nullptr);
  EXPECT_TRUE(root->layers.empty());
  EXPECT_TRUE(AnimationAPP::validate_raster_layer_schema(document));
}

TEST(EngineProjectDocumentTest, SingleFrameCreationAllocatesSpanAtEditFrame) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition =
      AnimationAPP::find_default_composition(document);
  ASSERT_NE(composition, nullptr);
  AnimationAPP::Layer *layer = AnimationAPP::create_raster_layer(
      document, composition->id,
      AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(layer, nullptr);
  AnimationAPP::RasterLayer *raster = AnimationAPP::raster_content(*layer);
  ASSERT_NE(raster, nullptr);
  raster->exposures.clear();
  raster->creation_mode = AnimationAPP::ExposureCreationMode::SingleFrame;

  AnimationAPP::DrawingId payload_id = AnimationAPP::kInvalidDrawingId;
  ASSERT_TRUE(AnimationAPP::ensure_raster_drawing_for_edit(
      document, composition->id, composition->active_layer_id,
      AnimationAPP::FrameTime{4}, &payload_id));
  EXPECT_EQ(payload_id, 1u);
  ASSERT_EQ(raster->exposures.size(), 1u);
  EXPECT_EQ(raster->exposures.back().start, 4);
  EXPECT_EQ(raster->exposures.back().length, 1);
  EXPECT_EQ(raster->exposures.back().drawing_id, 1u);
}

TEST(EngineProjectDocumentTest,
     PaintOnBlankSpanUsesCreationModeAndSplitsBlank) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition =
      AnimationAPP::find_default_composition(document);
  ASSERT_NE(composition, nullptr);
  AnimationAPP::Layer *layer = AnimationAPP::create_raster_layer(
      document, composition->id,
      AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(layer, nullptr);
  AnimationAPP::RasterLayer &raster = layer->content.raster;
  raster.exposures.clear();
  raster.exposures.push_back({0, 6, AnimationAPP::kInvalidDrawingId});
  raster.creation_mode = AnimationAPP::ExposureCreationMode::FixedExposure;
  raster.fixed_exposure_length = 2u;

  AnimationAPP::DrawingId drawing_id = AnimationAPP::kInvalidDrawingId;
  ASSERT_TRUE(AnimationAPP::ensure_raster_drawing_for_edit(
      document, composition->id, layer->id, AnimationAPP::FrameTime{2},
      &drawing_id));

  EXPECT_EQ(drawing_id, 1u);
  ASSERT_EQ(raster.exposures.size(), 3u);
  EXPECT_EQ(raster.exposures[0].start, 0);
  EXPECT_EQ(raster.exposures[0].length, 2);
  EXPECT_EQ(raster.exposures[0].drawing_id, AnimationAPP::kInvalidDrawingId);
  EXPECT_EQ(raster.exposures[1].start, 2);
  EXPECT_EQ(raster.exposures[1].length, 2);
  EXPECT_EQ(raster.exposures[1].drawing_id, 1u);
  EXPECT_EQ(raster.exposures[2].start, 4);
  EXPECT_EQ(raster.exposures[2].length, 2);
  EXPECT_EQ(raster.exposures[2].drawing_id, AnimationAPP::kInvalidDrawingId);
}

TEST(EngineProjectDocumentTest, BlankFrameUsesFixedExposureLength) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition =
      AnimationAPP::find_default_composition(document);
  ASSERT_NE(composition, nullptr);
  composition->duration_frames = 12u;
  AnimationAPP::Layer *layer = AnimationAPP::create_raster_layer(
      document, composition->id,
      AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(layer, nullptr);
  AnimationAPP::RasterLayer &raster = layer->content.raster;
  raster.exposures.clear();
  raster.creation_mode = AnimationAPP::ExposureCreationMode::FixedExposure;
  raster.fixed_exposure_length = 4u;

  AnimationAPP::DrawingId drawing_id = AnimationAPP::kInvalidDrawingId;
  ASSERT_TRUE(AnimationAPP::create_blank_frame(
      document, composition->id, layer->id, AnimationAPP::FrameTime{3},
      &drawing_id));

  ASSERT_EQ(raster.exposures.size(), 1u);
  EXPECT_EQ(raster.exposures[0].start, 3);
  EXPECT_EQ(raster.exposures[0].length, 4);
  EXPECT_EQ(raster.exposures[0].drawing_id, drawing_id);
}

TEST(EngineProjectDocumentTest, FixedExposureRejectsExactOneFrameOverwrite) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition =
      AnimationAPP::find_default_composition(document);
  ASSERT_NE(composition, nullptr);
  composition->duration_frames = 12u;
  AnimationAPP::Layer *layer = AnimationAPP::create_raster_layer(
      document, composition->id,
      AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(layer, nullptr);
  AnimationAPP::RasterLayer &raster = layer->content.raster;
  raster.exposures.clear();
  raster.exposures.push_back({2, 1, 7u});
  raster.exposures.push_back({5, 2, 9u});
  raster.creation_mode = AnimationAPP::ExposureCreationMode::FixedExposure;
  raster.fixed_exposure_length = 3u;

  AnimationAPP::DrawingId drawing_id = AnimationAPP::kInvalidDrawingId;
  EXPECT_FALSE(AnimationAPP::create_blank_frame(
      document, composition->id, layer->id, AnimationAPP::FrameTime{2},
      &drawing_id));

  EXPECT_EQ(drawing_id, AnimationAPP::kInvalidDrawingId);
  ASSERT_EQ(raster.exposures.size(), 2u);
  EXPECT_EQ(raster.exposures[0].start, 2);
  EXPECT_EQ(raster.exposures[0].length, 1);
  EXPECT_EQ(raster.exposures[0].drawing_id, 7u);
  EXPECT_EQ(raster.exposures[1].start, 5);
  EXPECT_EQ(raster.exposures[1].length, 2);
  EXPECT_EQ(raster.exposures[1].drawing_id, 9u);
}

TEST(EngineProjectDocumentTest,
     FixedExposureDoesNotShiftWhenItHitsSingleFrame) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition =
      AnimationAPP::find_default_composition(document);
  ASSERT_NE(composition, nullptr);
  composition->duration_frames = 20u;
  AnimationAPP::Layer *layer = AnimationAPP::create_raster_layer(
      document, composition->id,
      AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(layer, nullptr);
  AnimationAPP::RasterLayer &raster = layer->content.raster;
  raster.exposures.clear();
  raster.exposures.push_back({0, 10, 7u});
  raster.exposures.push_back({10, 1, 9u});
  raster.exposures.push_back({12, 2, 11u});
  raster.creation_mode = AnimationAPP::ExposureCreationMode::FixedExposure;
  raster.fixed_exposure_length = 8u;

  AnimationAPP::DrawingId drawing_id = AnimationAPP::kInvalidDrawingId;
  ASSERT_TRUE(AnimationAPP::create_blank_frame(
      document, composition->id, layer->id, AnimationAPP::FrameTime{5},
      &drawing_id));

  ASSERT_EQ(raster.exposures.size(), 4u);
  EXPECT_EQ(raster.exposures[0].start, 0);
  EXPECT_EQ(raster.exposures[0].length, 5);
  EXPECT_EQ(raster.exposures[0].drawing_id, 7u);
  EXPECT_EQ(raster.exposures[1].start, 5);
  EXPECT_EQ(raster.exposures[1].length, 5);
  EXPECT_EQ(raster.exposures[1].drawing_id, drawing_id);
  EXPECT_EQ(raster.exposures[2].start, 10);
  EXPECT_EQ(raster.exposures[2].length, 1);
  EXPECT_EQ(raster.exposures[2].drawing_id, 9u);
  EXPECT_EQ(raster.exposures[3].start, 12);
  EXPECT_EQ(raster.exposures[3].length, 2);
  EXPECT_EQ(raster.exposures[3].drawing_id, 11u);
}

TEST(EngineProjectDocumentTest,
     FixedExposureTruncatesBeforeDeletingMultiFrameCel) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition =
      AnimationAPP::find_default_composition(document);
  ASSERT_NE(composition, nullptr);
  composition->duration_frames = 12u;
  AnimationAPP::Layer *layer = AnimationAPP::create_raster_layer(
      document, composition->id,
      AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(layer, nullptr);
  AnimationAPP::RasterLayer &raster = layer->content.raster;
  raster.exposures.clear();
  raster.exposures.push_back({4, 3, 7u});
  raster.creation_mode = AnimationAPP::ExposureCreationMode::FixedExposure;
  raster.fixed_exposure_length = 5u;

  AnimationAPP::DrawingId drawing_id = AnimationAPP::kInvalidDrawingId;
  ASSERT_TRUE(AnimationAPP::create_blank_frame(
      document, composition->id, layer->id, AnimationAPP::FrameTime{2},
      &drawing_id));

  ASSERT_EQ(raster.exposures.size(), 2u);
  EXPECT_EQ(raster.exposures[0].start, 2);
  EXPECT_EQ(raster.exposures[0].length, 4);
  EXPECT_EQ(raster.exposures[0].drawing_id, drawing_id);
  EXPECT_EQ(raster.exposures[1].start, 6);
  EXPECT_EQ(raster.exposures[1].length, 1);
  EXPECT_EQ(raster.exposures[1].drawing_id, 7u);
}

TEST(EngineProjectDocumentTest, DuplicateDrawingUsesCreationModeLength) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition =
      AnimationAPP::find_default_composition(document);
  ASSERT_NE(composition, nullptr);
  composition->duration_frames = 12u;
  AnimationAPP::Layer *layer = AnimationAPP::create_raster_layer(
      document, composition->id,
      AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(layer, nullptr);
  AnimationAPP::RasterLayer &raster = layer->content.raster;
  raster.exposures.clear();
  raster.exposures.push_back({0, 6, 7u});
  raster.exposures.push_back({6, 2, 9u});
  raster.creation_mode = AnimationAPP::ExposureCreationMode::FixedExposure;
  raster.fixed_exposure_length = 3u;

  AnimationAPP::DrawingId source_id = AnimationAPP::kInvalidDrawingId;
  AnimationAPP::DrawingId duplicate_id = AnimationAPP::kInvalidDrawingId;
  ASSERT_TRUE(AnimationAPP::duplicate_drawing_at_frame(
      document, composition->id, layer->id, AnimationAPP::FrameTime{2},
      &source_id, &duplicate_id));

  EXPECT_EQ(source_id, 7u);
  ASSERT_EQ(raster.exposures.size(), 4u);
  EXPECT_EQ(raster.exposures[0].start, 0);
  EXPECT_EQ(raster.exposures[0].length, 2);
  EXPECT_EQ(raster.exposures[0].drawing_id, 7u);
  EXPECT_EQ(raster.exposures[1].start, 2);
  EXPECT_EQ(raster.exposures[1].length, 3);
  EXPECT_EQ(raster.exposures[1].drawing_id, duplicate_id);
  EXPECT_EQ(raster.exposures[2].start, 5);
  EXPECT_EQ(raster.exposures[2].length, 1);
  EXPECT_EQ(raster.exposures[2].drawing_id, 7u);
  EXPECT_EQ(raster.exposures[3].start, 6);
  EXPECT_EQ(raster.exposures[3].length, 2);
  EXPECT_EQ(raster.exposures[3].drawing_id, 9u);
}

TEST(EngineProjectDocumentTest, DuplicateDrawingUsesHoldUntilNext) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition =
      AnimationAPP::find_default_composition(document);
  ASSERT_NE(composition, nullptr);
  composition->duration_frames = 12u;
  AnimationAPP::Layer *layer = AnimationAPP::create_raster_layer(
      document, composition->id,
      AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(layer, nullptr);
  AnimationAPP::RasterLayer &raster = layer->content.raster;
  raster.exposures.clear();
  raster.exposures.push_back({0, 6, 7u});
  raster.exposures.push_back({8, 2, 9u});

  AnimationAPP::DrawingId source_id = AnimationAPP::kInvalidDrawingId;
  AnimationAPP::DrawingId duplicate_id = AnimationAPP::kInvalidDrawingId;
  ASSERT_TRUE(AnimationAPP::duplicate_drawing_at_frame(
      document, composition->id, layer->id, AnimationAPP::FrameTime{2},
      &source_id, &duplicate_id));

  EXPECT_EQ(source_id, 7u);
  ASSERT_EQ(raster.exposures.size(), 3u);
  EXPECT_EQ(raster.exposures[0].start, 0);
  EXPECT_EQ(raster.exposures[0].length, 2);
  EXPECT_EQ(raster.exposures[0].drawing_id, 7u);
  EXPECT_EQ(raster.exposures[1].start, 2);
  EXPECT_EQ(raster.exposures[1].length, 6);
  EXPECT_EQ(raster.exposures[1].drawing_id, duplicate_id);
  EXPECT_EQ(raster.exposures[2].start, 8);
  EXPECT_EQ(raster.exposures[2].length, 2);
  EXPECT_EQ(raster.exposures[2].drawing_id, 9u);
}

TEST(EngineProjectDocumentTest, DuplicateDrawingUsesShiftReplace) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition =
      AnimationAPP::find_default_composition(document);
  ASSERT_NE(composition, nullptr);
  composition->duration_frames = 16u;
  AnimationAPP::Layer *layer = AnimationAPP::create_raster_layer(
      document, composition->id,
      AnimationAPP::ExposureCreationMode::ShiftReplace);
  ASSERT_NE(layer, nullptr);
  AnimationAPP::RasterLayer &raster = layer->content.raster;
  raster.exposures.clear();
  raster.exposures.push_back({0, 6, 7u});
  raster.exposures.push_back({8, 2, 9u});

  AnimationAPP::DrawingId source_id = AnimationAPP::kInvalidDrawingId;
  AnimationAPP::DrawingId duplicate_id = AnimationAPP::kInvalidDrawingId;
  ASSERT_TRUE(AnimationAPP::duplicate_drawing_at_frame(
      document, composition->id, layer->id, AnimationAPP::FrameTime{2},
      &source_id, &duplicate_id));

  EXPECT_EQ(source_id, 7u);
  ASSERT_EQ(raster.exposures.size(), 4u);
  EXPECT_EQ(raster.exposures[0].start, 0);
  EXPECT_EQ(raster.exposures[0].length, 2);
  EXPECT_EQ(raster.exposures[0].drawing_id, 7u);
  EXPECT_EQ(raster.exposures[1].start, 2);
  EXPECT_EQ(raster.exposures[1].length, 4);
  EXPECT_EQ(raster.exposures[1].drawing_id, duplicate_id);
  EXPECT_EQ(raster.exposures[2].start, 6);
  EXPECT_EQ(raster.exposures[2].length, 4);
  EXPECT_EQ(raster.exposures[2].drawing_id, 7u);
  EXPECT_EQ(raster.exposures[3].start, 12);
  EXPECT_EQ(raster.exposures[3].length, 2);
  EXPECT_EQ(raster.exposures[3].drawing_id, 9u);
}

TEST(EngineProjectDocumentTest, HoldAtCelStartKeepsPreviousCelBeforeNextCel) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition =
      AnimationAPP::find_default_composition(document);
  ASSERT_NE(composition, nullptr);
  composition->duration_frames = 12u;
  AnimationAPP::Layer *layer = AnimationAPP::create_raster_layer(
      document, composition->id,
      AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(layer, nullptr);
  AnimationAPP::RasterLayer &raster = layer->content.raster;
  raster.exposures.clear();
  raster.exposures.push_back({0, 6, 7u});
  raster.exposures.push_back({6, 1, 9u});

  AnimationAPP::DrawingId drawing_id = AnimationAPP::kInvalidDrawingId;
  ASSERT_TRUE(AnimationAPP::create_blank_frame(
      document, composition->id, layer->id, AnimationAPP::FrameTime{0},
      &drawing_id));

  ASSERT_EQ(raster.exposures.size(), 3u);
  EXPECT_EQ(raster.exposures[0].start, 0);
  EXPECT_EQ(raster.exposures[0].length, 5);
  EXPECT_EQ(raster.exposures[0].drawing_id, drawing_id);
  EXPECT_EQ(raster.exposures[1].start, 5);
  EXPECT_EQ(raster.exposures[1].length, 1);
  EXPECT_EQ(raster.exposures[1].drawing_id, 7u);
  EXPECT_EQ(raster.exposures[2].start, 6);
  EXPECT_EQ(raster.exposures[2].length, 1);
  EXPECT_EQ(raster.exposures[2].drawing_id, 9u);
}

TEST(EngineProjectDocumentTest,
     HoldAtSingleFrameBeforeNextCelKeepsNextCelFixed) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition =
      AnimationAPP::find_default_composition(document);
  ASSERT_NE(composition, nullptr);
  composition->duration_frames = 12u;
  AnimationAPP::Layer *layer = AnimationAPP::create_raster_layer(
      document, composition->id,
      AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(layer, nullptr);
  AnimationAPP::RasterLayer &raster = layer->content.raster;
  raster.exposures.clear();
  raster.exposures.push_back({0, 1, 7u});
  raster.exposures.push_back({1, 2, 9u});

  AnimationAPP::DrawingId drawing_id = AnimationAPP::kInvalidDrawingId;
  ASSERT_TRUE(AnimationAPP::create_blank_frame(
      document, composition->id, layer->id, AnimationAPP::FrameTime{0},
      &drawing_id));

  ASSERT_EQ(raster.exposures.size(), 2u);
  EXPECT_EQ(raster.exposures[0].start, 0);
  EXPECT_EQ(raster.exposures[0].length, 1);
  EXPECT_EQ(raster.exposures[0].drawing_id, drawing_id);
  EXPECT_EQ(raster.exposures[1].start, 1);
  EXPECT_EQ(raster.exposures[1].length, 2);
  EXPECT_EQ(raster.exposures[1].drawing_id, 9u);
}

TEST(EngineProjectDocumentTest,
     FrameReferenceHoldAtOnlyCelStartKeepsOldCelAtEnd) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition =
      AnimationAPP::find_default_composition(document);
  ASSERT_NE(composition, nullptr);
  composition->duration_frames = 12u;
  AnimationAPP::Layer *source_layer = AnimationAPP::create_raster_layer(
      document, composition->id,
      AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(source_layer, nullptr);
  const std::uint32_t source_layer_id = source_layer->id;
  AnimationAPP::Layer *target_layer = AnimationAPP::create_raster_layer(
      document, composition->id,
      AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(target_layer, nullptr);
  const std::uint32_t target_layer_id = target_layer->id;
  source_layer = AnimationAPP::find_layer_by_id(*composition, source_layer_id);
  target_layer = AnimationAPP::find_layer_by_id(*composition, target_layer_id);
  ASSERT_NE(source_layer, nullptr);
  ASSERT_NE(target_layer, nullptr);
  AnimationAPP::RasterLayer &source = source_layer->content.raster;
  AnimationAPP::RasterLayer &target = target_layer->content.raster;
  source.exposures.clear();
  target.exposures.clear();
  source.exposures.push_back({0, 12, 0u});
  target.exposures.push_back({0, 12, 2u});

  ASSERT_TRUE(AnimationAPP::create_frame_reference_at_frame(
      document, composition->id, target_layer_id, AnimationAPP::FrameTime{0},
      0u));

  ASSERT_EQ(source.exposures.size(), 1u);
  EXPECT_EQ(source.exposures[0].start, 0);
  EXPECT_EQ(source.exposures[0].length, 12);
  EXPECT_EQ(source.exposures[0].drawing_id, 0u);
  ASSERT_EQ(target.exposures.size(), 2u);
  EXPECT_EQ(target.exposures[0].start, 0);
  EXPECT_EQ(target.exposures[0].length, 11);
  EXPECT_EQ(target.exposures[0].drawing_id, 0u);
  EXPECT_EQ(target.exposures[1].start, 11);
  EXPECT_EQ(target.exposures[1].length, 1);
  EXPECT_EQ(target.exposures[1].drawing_id, 2u);
}

TEST(EngineProjectDocumentTest,
     FrameReferenceUsesFixedExposureWithoutShifting) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition =
      AnimationAPP::find_default_composition(document);
  ASSERT_NE(composition, nullptr);
  composition->duration_frames = 20u;
  AnimationAPP::Layer *source_layer = AnimationAPP::create_raster_layer(
      document, composition->id,
      AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(source_layer, nullptr);
  const std::uint32_t source_layer_id = source_layer->id;
  AnimationAPP::Layer *target_layer = AnimationAPP::create_raster_layer(
      document, composition->id,
      AnimationAPP::ExposureCreationMode::FixedExposure);
  ASSERT_NE(target_layer, nullptr);
  const std::uint32_t target_layer_id = target_layer->id;
  source_layer = AnimationAPP::find_layer_by_id(*composition, source_layer_id);
  target_layer = AnimationAPP::find_layer_by_id(*composition, target_layer_id);
  ASSERT_NE(source_layer, nullptr);
  ASSERT_NE(target_layer, nullptr);
  AnimationAPP::RasterLayer &source = source_layer->content.raster;
  AnimationAPP::RasterLayer &target = target_layer->content.raster;
  source.exposures.clear();
  target.exposures.clear();
  source.exposures.push_back({0, 20, 0u});
  target.exposures.push_back({0, 10, 2u});
  target.exposures.push_back({10, 1, 4u});
  target.fixed_exposure_length = 8u;

  ASSERT_TRUE(AnimationAPP::create_frame_reference_at_frame(
      document, composition->id, target_layer_id, AnimationAPP::FrameTime{5},
      0u));

  ASSERT_EQ(target.exposures.size(), 3u);
  EXPECT_EQ(target.exposures[0].start, 0);
  EXPECT_EQ(target.exposures[0].length, 5);
  EXPECT_EQ(target.exposures[0].drawing_id, 2u);
  EXPECT_EQ(target.exposures[1].start, 5);
  EXPECT_EQ(target.exposures[1].length, 5);
  EXPECT_EQ(target.exposures[1].drawing_id, 0u);
  EXPECT_EQ(target.exposures[2].start, 10);
  EXPECT_EQ(target.exposures[2].length, 1);
  EXPECT_EQ(target.exposures[2].drawing_id, 4u);
}

TEST(EngineProjectDocumentTest, ShiftReplaceCutsCurrentCelAndShiftsLaterCels) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition =
      AnimationAPP::find_default_composition(document);
  ASSERT_NE(composition, nullptr);
  composition->duration_frames = 20u;
  AnimationAPP::Layer *layer = AnimationAPP::create_raster_layer(
      document, composition->id,
      AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(layer, nullptr);
  AnimationAPP::RasterLayer &raster = layer->content.raster;
  raster.exposures.clear();
  raster.exposures.push_back({0, 6, 7u});
  raster.exposures.push_back({6, 2, 9u});
  raster.creation_mode = AnimationAPP::ExposureCreationMode::ShiftReplace;

  AnimationAPP::DrawingId drawing_id = AnimationAPP::kInvalidDrawingId;
  ASSERT_TRUE(AnimationAPP::create_blank_frame(
      document, composition->id, layer->id, AnimationAPP::FrameTime{2},
      &drawing_id));

  ASSERT_EQ(raster.exposures.size(), 4u);
  EXPECT_EQ(raster.exposures[0].start, 0);
  EXPECT_EQ(raster.exposures[0].length, 2);
  EXPECT_EQ(raster.exposures[0].drawing_id, 7u);
  EXPECT_EQ(raster.exposures[1].start, 2);
  EXPECT_EQ(raster.exposures[1].length, 4);
  EXPECT_EQ(raster.exposures[1].drawing_id, drawing_id);
  EXPECT_EQ(raster.exposures[2].start, 6);
  EXPECT_EQ(raster.exposures[2].length, 4);
  EXPECT_EQ(raster.exposures[2].drawing_id, 7u);
  EXPECT_EQ(raster.exposures[3].start, 10);
  EXPECT_EQ(raster.exposures[3].length, 2);
  EXPECT_EQ(raster.exposures[3].drawing_id, 9u);
}

TEST(EngineProjectDocumentTest, ShiftReplaceRejectsWhenCutTailWouldLeaveLayer) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition =
      AnimationAPP::find_default_composition(document);
  ASSERT_NE(composition, nullptr);
  composition->duration_frames = 10u;
  AnimationAPP::Layer *layer = AnimationAPP::create_raster_layer(
      document, composition->id,
      AnimationAPP::ExposureCreationMode::ShiftReplace);
  ASSERT_NE(layer, nullptr);
  AnimationAPP::RasterLayer &raster = layer->content.raster;
  raster.exposures.clear();
  raster.exposures.push_back({0, 10, 7u});

  AnimationAPP::DrawingId drawing_id = AnimationAPP::kInvalidDrawingId;
  EXPECT_FALSE(AnimationAPP::create_blank_frame(
      document, composition->id, layer->id, AnimationAPP::FrameTime{5},
      &drawing_id));

  EXPECT_EQ(drawing_id, AnimationAPP::kInvalidDrawingId);
  ASSERT_EQ(raster.exposures.size(), 1u);
  EXPECT_EQ(raster.exposures[0].start, 0);
  EXPECT_EQ(raster.exposures[0].length, 10);
  EXPECT_EQ(raster.exposures[0].drawing_id, 7u);
}

TEST(EngineProjectDocumentTest,
     BatchMoveCelsAcrossRasterLayersPreservesPayload) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition =
      AnimationAPP::find_default_composition(document);
  ASSERT_NE(composition, nullptr);
  composition->duration_frames = 16u;
  AnimationAPP::Layer *source_layer = AnimationAPP::create_raster_layer(
      document, composition->id,
      AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(source_layer, nullptr);
  const std::uint32_t source_layer_id = source_layer->id;
  AnimationAPP::Layer *target_layer = AnimationAPP::create_raster_layer(
      document, composition->id,
      AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(target_layer, nullptr);
  const std::uint32_t target_layer_id = target_layer->id;
  source_layer = AnimationAPP::find_layer_by_id(*composition, source_layer_id);
  target_layer = AnimationAPP::find_layer_by_id(*composition, target_layer_id);
  ASSERT_NE(source_layer, nullptr);
  ASSERT_NE(target_layer, nullptr);
  AnimationAPP::RasterLayer &source = source_layer->content.raster;
  AnimationAPP::RasterLayer &target = target_layer->content.raster;
  source.exposures.clear();
  target.exposures.clear();
  source.exposures.push_back({2, 3, 7u});
  target.exposures.push_back({8, 2, 9u});

  const AnimationAPP::RasterCelEditSpan spans[] = {
      {source_layer_id, 2, 3, 7u, target_layer_id, 4, 3},
  };
  ASSERT_TRUE(AnimationAPP::batch_edit_raster_exposures(
      document, composition->id, AnimationAPP::RasterCelEditOperation::Move,
      spans, 1u));

  composition = AnimationAPP::find_default_composition(document);
  ASSERT_NE(composition, nullptr);
  source_layer = AnimationAPP::find_layer_by_id(*composition, source_layer_id);
  target_layer = AnimationAPP::find_layer_by_id(*composition, target_layer_id);
  ASSERT_NE(source_layer, nullptr);
  ASSERT_NE(target_layer, nullptr);
  const AnimationAPP::RasterLayer &moved_source = source_layer->content.raster;
  const AnimationAPP::RasterLayer &moved_target = target_layer->content.raster;
  EXPECT_TRUE(moved_source.exposures.empty());
  ASSERT_EQ(moved_target.exposures.size(), 2u);
  EXPECT_EQ(moved_target.exposures[0].start, 4);
  EXPECT_EQ(moved_target.exposures[0].length, 3);
  EXPECT_EQ(moved_target.exposures[0].drawing_id, 7u);
  EXPECT_EQ(moved_target.exposures[1].start, 8);
  EXPECT_EQ(moved_target.exposures[1].drawing_id, 9u);
}

TEST(EngineProjectDocumentTest, BatchPasteReferencesRejectsOverlapAtomically) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition =
      AnimationAPP::find_default_composition(document);
  ASSERT_NE(composition, nullptr);
  composition->duration_frames = 12u;
  AnimationAPP::Layer *layer = AnimationAPP::create_raster_layer(
      document, composition->id,
      AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(layer, nullptr);
  AnimationAPP::RasterLayer &raster = layer->content.raster;
  raster.exposures.clear();
  raster.exposures.push_back({0, 2, 7u});
  raster.exposures.push_back({4, 2, 9u});

  const AnimationAPP::RasterCelEditSpan spans[] = {
      {layer->id, 0, 2, 7u, layer->id, 5, 2},
  };
  EXPECT_FALSE(AnimationAPP::batch_edit_raster_exposures(
      document, composition->id,
      AnimationAPP::RasterCelEditOperation::PasteReference, spans, 1u));

  ASSERT_EQ(raster.exposures.size(), 2u);
  EXPECT_EQ(raster.exposures[0].start, 0);
  EXPECT_EQ(raster.exposures[0].drawing_id, 7u);
  EXPECT_EQ(raster.exposures[1].start, 4);
  EXPECT_EQ(raster.exposures[1].drawing_id, 9u);
}

TEST(EngineProjectDocumentTest, BatchDeleteRemovesWholeCel) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition =
      AnimationAPP::find_default_composition(document);
  ASSERT_NE(composition, nullptr);
  composition->duration_frames = 12u;
  AnimationAPP::Layer *layer = AnimationAPP::create_raster_layer(
      document, composition->id,
      AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(layer, nullptr);
  const std::uint32_t layer_id = layer->id;
  AnimationAPP::RasterLayer &raster = layer->content.raster;
  raster.exposures.clear();
  raster.exposures.push_back({0, 2, 7u});
  raster.exposures.push_back({4, 2, 9u});

  const AnimationAPP::RasterCelEditSpan spans[] = {
      {layer_id, 0, 2, 7u, 0u, 0, 2},
  };
  ASSERT_TRUE(AnimationAPP::batch_edit_raster_exposures(
      document, composition->id, AnimationAPP::RasterCelEditOperation::Delete,
      spans, 1u));

  composition = AnimationAPP::find_default_composition(document);
  ASSERT_NE(composition, nullptr);
  layer = AnimationAPP::find_layer_by_id(*composition, layer_id);
  ASSERT_NE(layer, nullptr);
  const AnimationAPP::RasterLayer &updated_raster = layer->content.raster;
  ASSERT_EQ(updated_raster.exposures.size(), 1u);
  EXPECT_EQ(updated_raster.exposures[0].start, 4);
  EXPECT_EQ(updated_raster.exposures[0].drawing_id, 9u);
  std::vector<AnimationAPP::DrawingId> drawing_ids;
  ASSERT_TRUE(
      AnimationAPP::collect_raster_drawing_ids(updated_raster, &drawing_ids));
  EXPECT_EQ(std::find(drawing_ids.begin(), drawing_ids.end(), 7u),
            drawing_ids.end());
  EXPECT_NE(std::find(drawing_ids.begin(), drawing_ids.end(), 9u),
            drawing_ids.end());
}

TEST(EngineProjectDocumentTest, DeleteRasterPayloadReferencesRipplesLayerGaps) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition =
      AnimationAPP::find_default_composition(document);
  ASSERT_NE(composition, nullptr);
  composition->duration_frames = 48u;
  AnimationAPP::Layer *first_layer = AnimationAPP::create_raster_layer(
      document, composition->id,
      AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(first_layer, nullptr);
  const std::uint32_t first_layer_id = first_layer->id;
  AnimationAPP::Layer *second_layer = AnimationAPP::create_raster_layer(
      document, composition->id,
      AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(second_layer, nullptr);
  const std::uint32_t second_layer_id = second_layer->id;

  first_layer = AnimationAPP::find_layer_by_id(*composition, first_layer_id);
  second_layer = AnimationAPP::find_layer_by_id(*composition, second_layer_id);
  ASSERT_NE(first_layer, nullptr);
  ASSERT_NE(second_layer, nullptr);
  AnimationAPP::RasterLayer &first_raster = first_layer->content.raster;
  AnimationAPP::RasterLayer &second_raster = second_layer->content.raster;
  first_raster.exposures.clear();
  first_raster.exposures.push_back({0, 4, 7u});
  first_raster.exposures.push_back({10, 2, 9u});
  first_raster.exposures.push_back({20, 3, 7u});
  first_raster.exposures.push_back({30, 2, 11u});
  second_raster.exposures.clear();
  second_raster.exposures.push_back({5, 3, 7u});
  second_raster.exposures.push_back({15, 2, 13u});

  std::vector<std::uint32_t> changed_compositions;
  ASSERT_TRUE(AnimationAPP::delete_raster_payload_references(
      document, 7u, &changed_compositions));

  composition = AnimationAPP::find_default_composition(document);
  ASSERT_NE(composition, nullptr);
  first_layer = AnimationAPP::find_layer_by_id(*composition, first_layer_id);
  second_layer = AnimationAPP::find_layer_by_id(*composition, second_layer_id);
  ASSERT_NE(first_layer, nullptr);
  ASSERT_NE(second_layer, nullptr);
  const AnimationAPP::RasterLayer &updated_first = first_layer->content.raster;
  const AnimationAPP::RasterLayer &updated_second =
      second_layer->content.raster;
  ASSERT_EQ(changed_compositions.size(), 1u);
  EXPECT_EQ(changed_compositions[0], composition->id);
  ASSERT_EQ(updated_first.exposures.size(), 2u);
  EXPECT_EQ(updated_first.exposures[0].start, 0);
  EXPECT_EQ(updated_first.exposures[0].length, 2);
  EXPECT_EQ(updated_first.exposures[0].drawing_id, 9u);
  EXPECT_EQ(updated_first.exposures[1].start, 10);
  EXPECT_EQ(updated_first.exposures[1].length, 2);
  EXPECT_EQ(updated_first.exposures[1].drawing_id, 11u);
  ASSERT_EQ(updated_second.exposures.size(), 1u);
  EXPECT_EQ(updated_second.exposures[0].start, 5);
  EXPECT_EQ(updated_second.exposures[0].drawing_id, 13u);
}

TEST(EngineProjectDocumentTest, ClearedFramePayloadStaysInLibraryUntilPruned) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition =
      AnimationAPP::find_default_composition(document);
  ASSERT_NE(composition, nullptr);
  AnimationAPP::Layer *layer = AnimationAPP::create_raster_layer(
      document, composition->id,
      AnimationAPP::ExposureCreationMode::SingleFrame);
  ASSERT_NE(layer, nullptr);

  AnimationAPP::DrawingId drawing_id = AnimationAPP::kInvalidDrawingId;
  ASSERT_TRUE(AnimationAPP::create_blank_frame(
      document, composition->id, layer->id, AnimationAPP::FrameTime{0},
      &drawing_id));
  ASSERT_NE(drawing_id, AnimationAPP::kInvalidDrawingId);
  ASSERT_TRUE(AnimationAPP::clear_exposure_at_frame(
      document, composition->id, layer->id, AnimationAPP::FrameTime{0}));

  std::vector<AnimationAPP::RasterPayloadDescriptor> payloads;
  ASSERT_TRUE(
      AnimationAPP::collect_raster_payload_descriptors(document, &payloads));
  ASSERT_EQ(payloads.size(), 1u);
  EXPECT_EQ(payloads[0].drawing_id, drawing_id);
  EXPECT_FALSE(
      AnimationAPP::raster_payload_is_referenced(document, drawing_id));

  std::vector<AnimationAPP::DrawingId> deleted_payloads;
  ASSERT_TRUE(
      AnimationAPP::delete_unused_raster_payloads(document, &deleted_payloads));
  ASSERT_EQ(deleted_payloads.size(), 1u);
  EXPECT_EQ(deleted_payloads[0], drawing_id);
  payloads.clear();
  ASSERT_TRUE(
      AnimationAPP::collect_raster_payload_descriptors(document, &payloads));
  EXPECT_TRUE(payloads.empty());
}

TEST(EngineProjectDocumentTest, DeleteFrameCanRemoveUnusedPayloadDescriptor) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition =
      AnimationAPP::find_default_composition(document);
  ASSERT_NE(composition, nullptr);
  AnimationAPP::Layer *layer = AnimationAPP::create_raster_layer(
      document, composition->id,
      AnimationAPP::ExposureCreationMode::SingleFrame);
  ASSERT_NE(layer, nullptr);

  AnimationAPP::DrawingId drawing_id = AnimationAPP::kInvalidDrawingId;
  ASSERT_TRUE(AnimationAPP::create_blank_frame(
      document, composition->id, layer->id, AnimationAPP::FrameTime{0},
      &drawing_id));
  ASSERT_TRUE(AnimationAPP::clear_exposure_at_frame(
      document, composition->id, layer->id, AnimationAPP::FrameTime{0}));

  std::vector<std::uint32_t> changed_compositions;
  ASSERT_TRUE(AnimationAPP::delete_raster_payload_references(
      document, drawing_id, &changed_compositions));
  EXPECT_TRUE(changed_compositions.empty());

  std::vector<AnimationAPP::RasterPayloadDescriptor> payloads;
  ASSERT_TRUE(
      AnimationAPP::collect_raster_payload_descriptors(document, &payloads));
  EXPECT_TRUE(payloads.empty());
}

TEST(EngineProjectDocumentTest, FrameCommandsMutateExposureSpans) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition =
      AnimationAPP::find_default_composition(document);
  ASSERT_NE(composition, nullptr);
  composition->duration_frames = 10u;
  AnimationAPP::Layer *layer = AnimationAPP::create_raster_layer(
      document, composition->id,
      AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(layer, nullptr);
  AnimationAPP::RasterLayer &raster = layer->content.raster;
  raster.exposures.clear();
  raster.exposures.push_back({0, 4, 1u});
  raster.exposures.push_back({4, 2, 2u});

  AnimationAPP::DrawingId blank_id = AnimationAPP::kInvalidDrawingId;
  ASSERT_TRUE(
      AnimationAPP::create_blank_frame(document, composition->id, layer->id,
                                       AnimationAPP::FrameTime{1}, &blank_id));
  EXPECT_EQ(blank_id, 3u);
  ASSERT_EQ(raster.exposures.size(), 3u);
  EXPECT_EQ(raster.exposures[1].start, 1);
  EXPECT_EQ(raster.exposures[1].length, 3);
  EXPECT_EQ(raster.exposures[1].drawing_id, 3u);

  AnimationAPP::DrawingId source_id = AnimationAPP::kInvalidDrawingId;
  AnimationAPP::DrawingId duplicate_id = AnimationAPP::kInvalidDrawingId;
  ASSERT_TRUE(AnimationAPP::duplicate_drawing_at_frame(
      document, composition->id, layer->id, AnimationAPP::FrameTime{2},
      &source_id, &duplicate_id));
  EXPECT_EQ(source_id, 3u);
  EXPECT_EQ(duplicate_id, 4u);

  ASSERT_TRUE(AnimationAPP::clear_exposure_at_frame(
      document, composition->id, layer->id, AnimationAPP::FrameTime{3}));
  AnimationAPP::DrawingId payload_id = 0u;
  ASSERT_TRUE(AnimationAPP::resolve_raster_drawing_for_frame(
      raster, AnimationAPP::FrameTime{3}, &payload_id));
  EXPECT_EQ(payload_id, AnimationAPP::kInvalidDrawingId);

  ASSERT_TRUE(AnimationAPP::insert_hold_frame(
      document, composition->id, layer->id, AnimationAPP::FrameTime{0}));
  ASSERT_TRUE(AnimationAPP::validate_raster_layer_schema(document));
  EXPECT_GT(raster.exposures[0].length, 1);
}

TEST(EngineProjectDocumentTest, HeldSpanResolvesAcrossLengthForNormalRender) {
  AnimationAPP::RasterLayer raster;
  raster.exposures.push_back({0, 4, 7u});
  raster.exposures.push_back({4, 2, 9u});

  AnimationAPP::DrawingId payload_id = AnimationAPP::kInvalidDrawingId;
  ASSERT_TRUE(AnimationAPP::resolve_raster_drawing_for_frame(
      raster, AnimationAPP::FrameTime{3}, &payload_id));
  EXPECT_EQ(payload_id, 7u);
}

TEST(EngineProjectDocumentTest, OnionSkinResolvesHeldSpan) {
  AnimationAPP::RasterLayer raster;
  raster.exposures.push_back({0, 4, 7u});
  raster.exposures.push_back({4, 2, 9u});

  AnimationAPP::DrawingId payload_id = AnimationAPP::kInvalidDrawingId;
  ASSERT_TRUE(AnimationAPP::resolve_raster_drawing_for_onion_skin(
      raster, AnimationAPP::FrameTime{3}, &payload_id));
  EXPECT_EQ(payload_id, 7u);

  ASSERT_TRUE(AnimationAPP::resolve_raster_drawing_for_onion_skin(
      raster, AnimationAPP::FrameTime{4}, &payload_id));
  EXPECT_EQ(payload_id, 9u);
}

TEST(EngineProjectDocumentTest,
     ExplicitBlankExposureSkipsNormalAndOnionPayload) {
  AnimationAPP::RasterLayer raster;
  raster.exposures.push_back({0, 2, 7u});
  raster.exposures.push_back({2, 1, AnimationAPP::kInvalidDrawingId});

  AnimationAPP::DrawingId payload_id = 99u;
  ASSERT_TRUE(AnimationAPP::resolve_raster_drawing_for_frame(
      raster, AnimationAPP::FrameTime{2}, &payload_id));
  EXPECT_EQ(payload_id, AnimationAPP::kInvalidDrawingId);

  payload_id = 99u;
  ASSERT_TRUE(AnimationAPP::resolve_raster_drawing_for_onion_skin(
      raster, AnimationAPP::FrameTime{2}, &payload_id));
  EXPECT_EQ(payload_id, AnimationAPP::kInvalidDrawingId);
}

TEST(EngineProjectDocumentTest, AdjacentBlankSpansCoalesceAfterClearEdits) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition =
      AnimationAPP::find_default_composition(document);
  ASSERT_NE(composition, nullptr);
  composition->duration_frames = 6u;
  AnimationAPP::Layer *layer = AnimationAPP::create_raster_layer(
      document, composition->id,
      AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(layer, nullptr);
  AnimationAPP::RasterLayer &raster = layer->content.raster;
  raster.exposures.clear();
  raster.exposures.push_back({0, 4, 7u});

  ASSERT_TRUE(AnimationAPP::clear_exposure_at_frame(
      document, composition->id, layer->id, AnimationAPP::FrameTime{1}));
  ASSERT_TRUE(AnimationAPP::clear_exposure_at_frame(
      document, composition->id, layer->id, AnimationAPP::FrameTime{2}));

  ASSERT_EQ(raster.exposures.size(), 3u);
  EXPECT_EQ(raster.exposures[0].start, 0);
  EXPECT_EQ(raster.exposures[0].length, 1);
  EXPECT_EQ(raster.exposures[0].drawing_id, 7u);
  EXPECT_EQ(raster.exposures[1].start, 1);
  EXPECT_EQ(raster.exposures[1].length, 2);
  EXPECT_EQ(raster.exposures[1].drawing_id, AnimationAPP::kInvalidDrawingId);
  EXPECT_EQ(raster.exposures[2].start, 3);
  EXPECT_EQ(raster.exposures[2].length, 1);
  EXPECT_EQ(raster.exposures[2].drawing_id, 7u);
}

TEST(EngineProjectDocumentTest, SetRasterExposureFrameRangeResizesSpan) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition =
      AnimationAPP::find_default_composition(document);
  ASSERT_NE(composition, nullptr);
  composition->duration_frames = 12u;
  AnimationAPP::Layer *layer = AnimationAPP::create_raster_layer(
      document, composition->id,
      AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(layer, nullptr);
  AnimationAPP::RasterLayer &raster = layer->content.raster;
  raster.exposures.clear();
  raster.exposures.push_back({0, 4, 7u});
  raster.exposures.push_back({8, 2, 9u});

  AnimationAPP::FrameRange frame_range;
  frame_range.start_frame = 0;
  frame_range.end_frame_exclusive = 6;
  ASSERT_TRUE(AnimationAPP::set_raster_exposure_frame_range(
      document, composition->id, layer->id, 0, frame_range));
  ASSERT_TRUE(AnimationAPP::validate_raster_layer_schema(document));

  ASSERT_EQ(raster.exposures.size(), 2u);
  EXPECT_EQ(raster.exposures[0].start, 0);
  EXPECT_EQ(raster.exposures[0].length, 6);
  EXPECT_EQ(raster.exposures[0].drawing_id, 7u);
  EXPECT_EQ(raster.exposures[1].start, 8);
  EXPECT_EQ(raster.exposures[1].length, 2);
  EXPECT_EQ(raster.exposures[1].drawing_id, 9u);
}

TEST(EngineProjectDocumentTest,
     SetLayerFrameRangeRejectsHidingRasterExposures) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition =
      AnimationAPP::find_default_composition(document);
  ASSERT_NE(composition, nullptr);
  composition->duration_frames = 30u;
  AnimationAPP::Layer *layer = AnimationAPP::create_raster_layer(
      document, composition->id,
      AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(layer, nullptr);
  AnimationAPP::RasterLayer &raster = layer->content.raster;
  raster.exposures.clear();
  raster.exposures.push_back({4, 3, 7u});
  raster.exposures.push_back({12, 2, AnimationAPP::kInvalidDrawingId});

  AnimationAPP::FrameRange frame_range;
  frame_range.start_frame = 5;
  frame_range.end_frame_exclusive = 14;
  EXPECT_FALSE(AnimationAPP::set_layer_frame_range(document, composition->id,
                                                   layer->id, frame_range));

  frame_range.start_frame = 4;
  frame_range.end_frame_exclusive = 13;
  EXPECT_FALSE(AnimationAPP::set_layer_frame_range(document, composition->id,
                                                   layer->id, frame_range));

  frame_range.start_frame = 4;
  frame_range.end_frame_exclusive = 14;
  EXPECT_TRUE(AnimationAPP::set_layer_frame_range(document, composition->id,
                                                  layer->id, frame_range));
}

TEST(EngineProjectDocumentTest,
     SetRasterExposureFrameRangeRejectsNeighborOverlap) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition =
      AnimationAPP::find_default_composition(document);
  ASSERT_NE(composition, nullptr);
  composition->duration_frames = 30u;
  AnimationAPP::Layer *layer = AnimationAPP::create_raster_layer(
      document, composition->id,
      AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(layer, nullptr);
  AnimationAPP::RasterLayer &raster = layer->content.raster;
  raster.exposures.clear();
  raster.exposures.push_back({0, 4, 7u});
  raster.exposures.push_back({8, 4, 9u});
  raster.exposures.push_back({16, 4, 11u});

  AnimationAPP::FrameRange frame_range;
  frame_range.start_frame = 3;
  frame_range.end_frame_exclusive = 16;
  EXPECT_FALSE(AnimationAPP::set_raster_exposure_frame_range(
      document, composition->id, layer->id, 8, frame_range));

  frame_range.start_frame = 4;
  frame_range.end_frame_exclusive = 16;
  EXPECT_TRUE(AnimationAPP::set_raster_exposure_frame_range(
      document, composition->id, layer->id, 8, frame_range));
  ASSERT_TRUE(AnimationAPP::validate_raster_layer_schema(document));
  ASSERT_EQ(raster.exposures.size(), 3u);
  EXPECT_EQ(raster.exposures[1].start, 4);
  EXPECT_EQ(raster.exposures[1].length, 12);
  EXPECT_EQ(raster.exposures[1].drawing_id, 9u);
}

TEST(EngineProjectDocumentTest, DrawingIdsResolveBeyondUint32Range) {
  AnimationAPP::RasterLayer raster;
  const AnimationAPP::DrawingId wide_id =
      (static_cast<AnimationAPP::DrawingId>(1u) << 33) + 7u;
  raster.exposures.push_back({0, 2, wide_id});

  AnimationAPP::DrawingId drawing_id = AnimationAPP::kInvalidDrawingId;
  ASSERT_TRUE(AnimationAPP::resolve_raster_drawing_for_frame(
      raster, AnimationAPP::FrameTime{1}, &drawing_id));
  EXPECT_EQ(drawing_id, wide_id);
}

TEST(EngineProjectDocumentTest, RasterLayerSchemaRejectsInvalidRasterContent) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition =
      AnimationAPP::find_default_composition(document);
  ASSERT_NE(composition, nullptr);
  ASSERT_TRUE(AnimationAPP::validate_raster_layer_schema(document));

  AnimationAPP::Layer *layer = AnimationAPP::create_raster_layer(
      document, composition->id,
      AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(layer, nullptr);
  ASSERT_TRUE(AnimationAPP::validate_raster_layer_schema(document));

  layer->content.raster.width = 0u;

  EXPECT_FALSE(AnimationAPP::validate_raster_layer_schema(document));
}
