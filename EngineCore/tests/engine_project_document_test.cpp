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
  ASSERT_LT(layer->payload_index, composition->raster_layers.size());

  const AnimationAPP::RasterLayer& raster =
      composition->raster_layers[layer->payload_index];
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
  EXPECT_EQ(decoded.active_layer_id, source.active_layer_id);

  AnimationAPP::Composition* composition = AnimationAPP::find_composition_by_id(
      decoded, decoded.active_composition_id);
  ASSERT_NE(composition, nullptr);
  AnimationAPP::Layer* layer =
      AnimationAPP::find_layer_by_id(*composition, decoded.active_layer_id);
  ASSERT_NE(layer, nullptr);
  ASSERT_EQ(layer->kind, AnimationAPP::LayerKind::Raster);
  ASSERT_LT(layer->payload_index, composition->raster_layers.size());

  const AnimationAPP::RasterLayer& raster =
      composition->raster_layers[layer->payload_index];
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
