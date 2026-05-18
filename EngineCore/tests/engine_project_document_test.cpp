#include "project/project_document.h"

#include <gtest/gtest.h>

#include <serializer.h>

#include <cstdint>
#include <string>
#include <vector>

namespace {

template <typename TValue>
bool Encode(const TValue& value,
            std::vector<std::uint8_t>& out_payload,
            std::string* error) {
  try {
    std::vector<unsigned char> buffer;
    zpp::serializer::memory_output_archive archive(buffer);
    archive(value);
    out_payload.assign(buffer.begin(), buffer.end());
    if (error) {
      error->clear();
    }
    return true;
  } catch (const std::exception& ex) {
    if (error) {
      *error = ex.what();
    }
    return false;
  }
}

template <typename TValue>
bool Decode(const std::uint8_t* payload,
            std::size_t payload_size,
            TValue& out_value,
            std::string* error) {
  try {
    const auto* bytes = reinterpret_cast<const unsigned char*>(payload);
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
  } catch (const std::exception& ex) {
    if (error) {
      *error = ex.what();
    }
    return false;
  }
}

}  // namespace

TEST(EngineProjectDocumentTest, DefaultBootstrapSatisfiesInvariants) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();

  EXPECT_GT(document.settings.width, 0u);
  EXPECT_GT(document.settings.height, 0u);
  EXPECT_GT(document.settings.fps_num, 0u);
  EXPECT_GT(document.settings.fps_den, 0u);
  EXPECT_GT(document.settings.duration_frames, 0u);

  ASSERT_EQ(document.compositions.size(), 1u);
  EXPECT_EQ(document.default_composition_id, 1u);
  AnimationAPP::Composition* composition = AnimationAPP::find_composition_by_id(
      document, document.active_composition_id);
  ASSERT_NE(composition, nullptr);
  EXPECT_EQ(composition->width, document.settings.width);
  EXPECT_EQ(composition->height, document.settings.height);

  ASSERT_EQ(composition->layers.size(), 1u);
  ASSERT_EQ(composition->raster_layers.size(), 1u);

  AnimationAPP::Layer* layer =
      AnimationAPP::find_layer_by_id(*composition, document.active_layer_id);
  ASSERT_NE(layer, nullptr);
  EXPECT_EQ(layer->kind, AnimationAPP::LayerKind::Raster);
  EXPECT_TRUE(layer->visible);
  EXPECT_FLOAT_EQ(layer->opacity, 1.0f);
  ASSERT_LT(layer->raster_layer_index, composition->raster_layers.size());

  const AnimationAPP::RasterLayer& raster =
      composition->raster_layers[layer->raster_layer_index];
  EXPECT_EQ(raster.layer_id, layer->id);
  EXPECT_EQ(raster.width, composition->width);
  EXPECT_EQ(raster.height, composition->height);
  EXPECT_FLOAT_EQ(
      layer->transform.anchor[0],
      static_cast<float>(raster.width) * 0.5f);
  EXPECT_FLOAT_EQ(
      layer->transform.anchor[1],
      static_cast<float>(raster.height) * 0.5f);
}

TEST(EngineProjectDocumentTest, FindHelpersReturnNullForMissingIds) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition* composition = AnimationAPP::find_composition_by_id(
      document, document.active_composition_id);
  ASSERT_NE(composition, nullptr);

  EXPECT_EQ(AnimationAPP::find_composition_by_id(document, 999999u), nullptr);
  EXPECT_EQ(AnimationAPP::find_layer_by_id(*composition, 999999u), nullptr);
}

TEST(EngineProjectDocumentTest, SerializationRoundTripPreservesPayloadContract) {
  AnimationAPP::ProjectDocument source =
      AnimationAPP::make_default_project_document();

  std::vector<std::uint8_t> payload;
  std::string error;
  ASSERT_TRUE(Encode(source, payload, &error)) << error;
  ASSERT_FALSE(payload.empty());

  AnimationAPP::ProjectDocument decoded;
  ASSERT_TRUE(Decode(payload.data(), payload.size(), decoded, &error))
      << error;

  EXPECT_EQ(decoded.settings.width, source.settings.width);
  EXPECT_EQ(decoded.settings.height, source.settings.height);
  EXPECT_EQ(decoded.settings.fps_num, source.settings.fps_num);
  EXPECT_EQ(decoded.settings.fps_den, source.settings.fps_den);
  EXPECT_EQ(decoded.settings.duration_frames, source.settings.duration_frames);
  ASSERT_EQ(decoded.compositions.size(), source.compositions.size());
  EXPECT_EQ(decoded.active_composition_id, source.active_composition_id);
  EXPECT_EQ(decoded.default_composition_id, source.default_composition_id);
  EXPECT_EQ(decoded.active_layer_id, source.active_layer_id);

  AnimationAPP::Composition* composition = AnimationAPP::find_composition_by_id(
      decoded, decoded.active_composition_id);
  ASSERT_NE(composition, nullptr);
  AnimationAPP::Layer* layer =
      AnimationAPP::find_layer_by_id(*composition, decoded.active_layer_id);
  ASSERT_NE(layer, nullptr);
  ASSERT_EQ(layer->kind, AnimationAPP::LayerKind::Raster);
  ASSERT_LT(layer->raster_layer_index, composition->raster_layers.size());

  const AnimationAPP::RasterLayer& raster =
      composition->raster_layers[layer->raster_layer_index];
  EXPECT_EQ(raster.layer_id, layer->id);
  EXPECT_EQ(decoded.compositions[0].render_revision, source.compositions[0].render_revision);
  EXPECT_EQ(decoded.compositions[0].structure_revision, source.compositions[0].structure_revision);
  EXPECT_EQ(layer->transform_revision, source.compositions[0].layers[0].transform_revision);
  EXPECT_EQ(layer->content_revision, source.compositions[0].layers[0].content_revision);
  EXPECT_EQ(layer->mask_stack_revision, source.compositions[0].layers[0].mask_stack_revision);
}

TEST(EngineProjectDocumentTest, LayerKindAndPropertyAddressEnumsStayStable) {
  EXPECT_EQ(static_cast<std::uint8_t>(AnimationAPP::LayerKind::Raster), 0u);
  EXPECT_EQ(static_cast<std::uint8_t>(AnimationAPP::LayerKind::Image), 1u);
  EXPECT_EQ(static_cast<std::uint8_t>(AnimationAPP::LayerKind::Video), 2u);
  EXPECT_EQ(static_cast<std::uint8_t>(AnimationAPP::LayerKind::Text), 3u);
  EXPECT_EQ(static_cast<std::uint8_t>(AnimationAPP::LayerKind::Shape), 4u);
  EXPECT_EQ(static_cast<std::uint8_t>(AnimationAPP::LayerKind::Adjustment), 5u);
  EXPECT_EQ(static_cast<std::uint8_t>(AnimationAPP::LayerKind::Audio), 6u);
  EXPECT_EQ(static_cast<std::uint8_t>(AnimationAPP::LayerKind::Composition), 7u);

  EXPECT_EQ(static_cast<std::uint8_t>(AnimationAPP::PropertyDomain::LayerTransform), 0u);
  EXPECT_EQ(static_cast<std::uint8_t>(AnimationAPP::PropertyDomain::LayerOpacity), 1u);
  EXPECT_EQ(static_cast<std::uint8_t>(AnimationAPP::PropertyDomain::LayerEffectParameter), 2u);
  EXPECT_EQ(static_cast<std::uint8_t>(AnimationAPP::PropertyDomain::LayerMaskParameter), 3u);
  EXPECT_EQ(static_cast<std::uint8_t>(AnimationAPP::PropertyDomain::PaintPayloadContent), 4u);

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

TEST(EngineProjectDocumentTest, DetachedCompositionDoesNotChangeDefaultUntilSet) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();

  AnimationAPP::CompositionCreateParams params;
  params.width = 640u;
  params.height = 360u;
  params.duration_frames = 24u;
  AnimationAPP::Composition* detached =
      AnimationAPP::create_composition(document, params);
  ASSERT_NE(detached, nullptr);
  EXPECT_NE(detached->id, document.default_composition_id);
  EXPECT_EQ(AnimationAPP::find_default_composition(document)->id, 1u);

  ASSERT_TRUE(AnimationAPP::set_default_composition(document, detached->id));
  EXPECT_EQ(AnimationAPP::find_default_composition(document)->id, detached->id);
}

TEST(EngineProjectDocumentTest, CompositionLayerRejectsCycles) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::CompositionCreateParams params;
  params.width = 320u;
  params.height = 240u;
  params.duration_frames = 12u;
  AnimationAPP::Composition* child =
      AnimationAPP::create_composition(document, params);
  ASSERT_NE(child, nullptr);

  AnimationAPP::Layer* root_layer = AnimationAPP::create_composition_layer(
      document,
      document.default_composition_id,
      child->id);
  ASSERT_NE(root_layer, nullptr);
  EXPECT_EQ(root_layer->kind, AnimationAPP::LayerKind::Composition);
  EXPECT_EQ(root_layer->source_composition_id, child->id);

  EXPECT_TRUE(AnimationAPP::composition_reference_would_cycle(
      document,
      child->id,
      document.default_composition_id));
  EXPECT_EQ(AnimationAPP::create_composition_layer(
                document,
                child->id,
                document.default_composition_id),
            nullptr);
}

TEST(EngineProjectDocumentTest, DuplicateOnCreateAllocatesNewPayloadAtEditFrame) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition* composition = AnimationAPP::find_default_composition(document);
  ASSERT_NE(composition, nullptr);
  AnimationAPP::RasterLayer& raster = composition->raster_layers[0];
  raster.exposure_mode = AnimationAPP::RasterExposureMode::DuplicateOnCreate;

  std::uint32_t payload_id = AnimationAPP::kInvalidRasterPayloadId;
  ASSERT_TRUE(AnimationAPP::ensure_raster_payload_for_edit(
      document,
      composition->id,
      document.active_layer_id,
      AnimationAPP::FrameTime{4},
      &payload_id));
  EXPECT_EQ(payload_id, 1u);
  ASSERT_EQ(raster.exposures.size(), 2u);
  EXPECT_EQ(raster.exposures.back().frame_index, 4);
  EXPECT_EQ(raster.exposures.back().payload_id, 1u);
}

TEST(EngineProjectDocumentTest, HoldPlaybackResolvesPreviousExposureForNormalRender) {
  AnimationAPP::RasterLayer raster;
  raster.exposure_mode = AnimationAPP::RasterExposureMode::HoldUntilNext;
  raster.exposures.push_back({0, 7u});
  raster.exposures.push_back({4, 9u});

  std::uint32_t payload_id = AnimationAPP::kInvalidRasterPayloadId;
  ASSERT_TRUE(AnimationAPP::resolve_raster_payload_for_frame(
      raster,
      AnimationAPP::FrameTime{3},
      raster.exposure_mode,
      &payload_id));
  EXPECT_EQ(payload_id, 7u);
}

TEST(EngineProjectDocumentTest, OnionSkinRequiresExplicitExposure) {
  AnimationAPP::RasterLayer raster;
  raster.exposure_mode = AnimationAPP::RasterExposureMode::HoldUntilNext;
  raster.exposures.push_back({0, 7u});
  raster.exposures.push_back({4, 9u});

  std::uint32_t payload_id = AnimationAPP::kInvalidRasterPayloadId;
  EXPECT_FALSE(AnimationAPP::resolve_raster_payload_for_onion_skin(
      raster,
      AnimationAPP::FrameTime{3},
      &payload_id));
  EXPECT_EQ(payload_id, AnimationAPP::kInvalidRasterPayloadId);

  ASSERT_TRUE(AnimationAPP::resolve_raster_payload_for_onion_skin(
      raster,
      AnimationAPP::FrameTime{4},
      &payload_id));
  EXPECT_EQ(payload_id, 9u);
}

TEST(EngineProjectDocumentTest, ExplicitBlankExposureSkipsNormalAndOnionPayload) {
  AnimationAPP::RasterLayer raster;
  raster.exposure_mode = AnimationAPP::RasterExposureMode::HoldUntilNext;
  raster.exposures.push_back({0, 7u});
  raster.exposures.push_back(
      {2, AnimationAPP::kInvalidRasterPayloadId});

  std::uint32_t payload_id = 99u;
  ASSERT_TRUE(AnimationAPP::resolve_raster_payload_for_frame(
      raster,
      AnimationAPP::FrameTime{2},
      raster.exposure_mode,
      &payload_id));
  EXPECT_EQ(payload_id, AnimationAPP::kInvalidRasterPayloadId);

  payload_id = 99u;
  ASSERT_TRUE(AnimationAPP::resolve_raster_payload_for_onion_skin(
      raster,
      AnimationAPP::FrameTime{2},
      &payload_id));
  EXPECT_EQ(payload_id, AnimationAPP::kInvalidRasterPayloadId);
}

TEST(EngineProjectDocumentTest, RasterLayerSchemaRejectsOrphanMetadata) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition* composition =
      AnimationAPP::find_default_composition(document);
  ASSERT_NE(composition, nullptr);
  ASSERT_TRUE(AnimationAPP::validate_raster_layer_schema(document));

  AnimationAPP::RasterLayer orphan;
  orphan.layer_id = 999u;
  orphan.width = composition->width;
  orphan.height = composition->height;
  orphan.exposures.push_back({0, 3u});
  composition->raster_layers.push_back(orphan);

  EXPECT_FALSE(AnimationAPP::validate_raster_layer_schema(document));
}
