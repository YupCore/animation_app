#include "common/engine_defaults.h"
#include "project/project_document.h"

#include <gtest/gtest.h>

#include <serializer.h>

#include <cmath>
#include <cstdint>
#include <limits>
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

struct MaskHarness {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  std::uint32_t composition_id = 0u;
  std::uint32_t target_id = 0u;
  std::uint32_t source_id = 0u;

  MaskHarness() {
    AnimationAPP::Composition* composition = AnimationAPP::find_composition_by_id(
        document, document.active_composition_id);
    composition_id = composition->id;
    // Stash IDs immediately after each create_raster_layer call. The
    // second call may reallocate composition->layers and invalidate any
    // pointer captured before it, so never store raw layer pointers
    // across multiple create calls in tests.
    AnimationAPP::Layer* first = AnimationAPP::create_raster_layer(
        document,
        composition->id,
        AnimationAPP::ExposureCreationMode::HoldUntilNext,
        0u);
    target_id = first->id;
    AnimationAPP::Layer* second = AnimationAPP::create_raster_layer(
        document,
        composition->id,
        AnimationAPP::ExposureCreationMode::HoldUntilNext,
        0u);
    source_id = second->id;
  }

  AnimationAPP::Composition* composition() {
    return AnimationAPP::find_composition_by_id(document, composition_id);
  }
  AnimationAPP::Layer* target() {
    return AnimationAPP::find_layer_by_id(*composition(), target_id);
  }
  AnimationAPP::Layer* source() {
    return AnimationAPP::find_layer_by_id(*composition(), source_id);
  }
};

}  // namespace

TEST(LayerMaskTest, AddMaskHappyPathFillsSlotAndBumpsRevisions) {
  MaskHarness h;
  ASSERT_NE(h.composition(), nullptr);
  ASSERT_NE(h.target(), nullptr);
  ASSERT_NE(h.source(), nullptr);

  const std::uint64_t target_render_before = h.target()->render_revision;
  const std::uint64_t target_content_before = h.target()->content_revision;
  const std::uint64_t comp_render_before = h.composition()->render_revision;
  const std::uint64_t comp_struct_before = h.composition()->structure_revision;

  AnimationAPP::LayerMaskSlot out_slot;
  ASSERT_TRUE(AnimationAPP::add_layer_mask(
      h.document, h.composition_id, h.target_id, h.source_id, &out_slot));
  EXPECT_EQ(out_slot.source_layer_id, h.source_id);
  EXPECT_TRUE(out_slot.enabled);
  EXPECT_FALSE(out_slot.inverted);
  EXPECT_FLOAT_EQ(out_slot.opacity, 1.0f);
  EXPECT_FLOAT_EQ(out_slot.feather_radius, 0.0f);

  ASSERT_EQ(h.target()->masks.size(), 1u);
  EXPECT_EQ(h.target()->masks.front().source_layer_id, h.source_id);
  EXPECT_GT(h.target()->render_revision, target_render_before);
  EXPECT_GT(h.target()->content_revision, target_content_before);
  EXPECT_GT(h.composition()->render_revision, comp_render_before);
  EXPECT_GT(h.composition()->structure_revision, comp_struct_before);
}

TEST(LayerMaskTest, GetLayerMaskSlotReturnsSingleSlot) {
  MaskHarness h;
  ASSERT_TRUE(AnimationAPP::add_layer_mask(
      h.document, h.composition_id, h.target_id, h.source_id, nullptr));
  const AnimationAPP::LayerMaskSlot* slot = AnimationAPP::get_layer_mask_slot(
      h.document, h.composition_id, h.target_id);
  ASSERT_NE(slot, nullptr);
  EXPECT_EQ(slot->source_layer_id, h.source_id);
}

TEST(LayerMaskTest, RemoveLayerMaskClearsSlot) {
  MaskHarness h;
  ASSERT_TRUE(AnimationAPP::add_layer_mask(
      h.document, h.composition_id, h.target_id, h.source_id, nullptr));
  ASSERT_TRUE(AnimationAPP::remove_layer_mask(
      h.document, h.composition_id, h.target_id));
  EXPECT_TRUE(h.target()->masks.empty());
  EXPECT_EQ(AnimationAPP::get_layer_mask_slot(
                h.document, h.composition_id, h.target_id),
            nullptr);
}

TEST(LayerMaskTest, AddMaskRejectsSelfReference) {
  MaskHarness h;
  EXPECT_FALSE(AnimationAPP::add_layer_mask(
      h.document, h.composition_id, h.target_id, h.target_id, nullptr));
  EXPECT_TRUE(h.target()->masks.empty());
}

TEST(LayerMaskTest, AddMaskRejectsZeroIds) {
  MaskHarness h;
  EXPECT_FALSE(AnimationAPP::add_layer_mask(
      h.document, h.composition_id, 0u, h.source_id, nullptr));
  EXPECT_FALSE(AnimationAPP::add_layer_mask(
      h.document, h.composition_id, h.target_id, 0u, nullptr));
}

TEST(LayerMaskTest, AddMaskRejectsMissingComposition) {
  MaskHarness h;
  EXPECT_FALSE(AnimationAPP::add_layer_mask(
      h.document, 999999u, h.target_id, h.source_id, nullptr));
}

TEST(LayerMaskTest, AddMaskRejectsMissingLayers) {
  MaskHarness h;
  EXPECT_FALSE(AnimationAPP::add_layer_mask(
      h.document, h.composition_id, 999999u, h.source_id, nullptr));
  EXPECT_FALSE(AnimationAPP::add_layer_mask(
      h.document, h.composition_id, h.target_id, 999999u, nullptr));
}

TEST(LayerMaskTest, AddMaskRejectsNonRasterSource) {
  // Source must be a raster layer in Phase 2. Use a composition layer as
  // the "wrong kind" source since media/audio are more expensive to set
  // up. The non-raster rejection path is the same for every non-Raster
  // kind, including the future Vector kind.
  MaskHarness h;
  AnimationAPP::Composition* second = AnimationAPP::create_composition(
      h.document,
      AnimationAPP::CompositionCreateParams{});
  ASSERT_NE(second, nullptr);
  AnimationAPP::Layer* raster_target = AnimationAPP::create_raster_layer(
      h.document, second->id, AnimationAPP::ExposureCreationMode::HoldUntilNext, 0u);
  ASSERT_NE(raster_target, nullptr);
  AnimationAPP::Layer* comp_layer = AnimationAPP::create_composition_layer(
      h.document, second->id, h.document.default_composition_id, 0u);
  ASSERT_NE(comp_layer, nullptr);
  EXPECT_FALSE(AnimationAPP::add_layer_mask(
      h.document, second->id, raster_target->id, comp_layer->id, nullptr));
  EXPECT_TRUE(raster_target->masks.empty());
}

TEST(LayerMaskTest, AddMaskRejectsCrossCompositionSource) {
  // Set up a second composition with a raster source that is not in the
  // first composition. Adding it as a mask for a target in the first
  // composition must fail.
  MaskHarness h;
  AnimationAPP::Composition* second = AnimationAPP::create_composition(
      h.document,
      AnimationAPP::CompositionCreateParams{});
  ASSERT_NE(second, nullptr);
  AnimationAPP::Layer* foreign_source = AnimationAPP::create_raster_layer(
      h.document, second->id, AnimationAPP::ExposureCreationMode::HoldUntilNext, 0u);
  ASSERT_NE(foreign_source, nullptr);

  EXPECT_FALSE(AnimationAPP::add_layer_mask(
      h.document,
      h.composition_id,
      h.target_id,
      foreign_source->id,
      nullptr));
  EXPECT_TRUE(h.target()->masks.empty());
}

TEST(LayerMaskTest, AddMaskEnforcesSingleSlotPerTarget) {
  MaskHarness h;
  // Add a second source in the same composition.
  AnimationAPP::Layer* extra_source = AnimationAPP::create_raster_layer(
      h.document,
      h.composition_id,
      AnimationAPP::ExposureCreationMode::HoldUntilNext,
      0u);
  ASSERT_NE(extra_source, nullptr);
  ASSERT_TRUE(AnimationAPP::add_layer_mask(
      h.document, h.composition_id, h.target_id, h.source_id, nullptr));
  EXPECT_FALSE(AnimationAPP::add_layer_mask(
      h.document,
      h.composition_id,
      h.target_id,
      extra_source->id,
      nullptr));
  ASSERT_EQ(h.target()->masks.size(), 1u);
  EXPECT_EQ(h.target()->masks.front().source_layer_id, h.source_id);
}

TEST(LayerMaskTest, AddMaskRejectsSourceAlreadyOwnedByOtherTarget) {
  MaskHarness h;
  AnimationAPP::Layer* other_target = AnimationAPP::create_raster_layer(
      h.document,
      h.composition_id,
      AnimationAPP::ExposureCreationMode::HoldUntilNext,
      0u);
  ASSERT_NE(other_target, nullptr);
  ASSERT_TRUE(AnimationAPP::add_layer_mask(
      h.document, h.composition_id, h.target_id, h.source_id, nullptr));
  EXPECT_FALSE(AnimationAPP::add_layer_mask(
      h.document,
      h.composition_id,
      other_target->id,
      h.source_id,
      nullptr));
  EXPECT_TRUE(other_target->masks.empty());
}

TEST(LayerMaskTest, SetEnabledTogglesAndBumpsRevisions) {
  MaskHarness h;
  ASSERT_TRUE(AnimationAPP::add_layer_mask(
      h.document, h.composition_id, h.target_id, h.source_id, nullptr));
  const std::uint64_t render_before = h.target()->render_revision;
  EXPECT_TRUE(AnimationAPP::set_layer_mask_enabled(
      h.document, h.composition_id, h.target_id, false));
  EXPECT_FALSE(h.target()->masks.front().enabled);
  EXPECT_GT(h.target()->render_revision, render_before);
  // No-op when value matches.
  const std::uint64_t render_mid = h.target()->render_revision;
  EXPECT_TRUE(AnimationAPP::set_layer_mask_enabled(
      h.document, h.composition_id, h.target_id, false));
  EXPECT_EQ(h.target()->render_revision, render_mid);
}

TEST(LayerMaskTest, SetInvertedToggles) {
  MaskHarness h;
  ASSERT_TRUE(AnimationAPP::add_layer_mask(
      h.document, h.composition_id, h.target_id, h.source_id, nullptr));
  EXPECT_TRUE(AnimationAPP::set_layer_mask_inverted(
      h.document, h.composition_id, h.target_id, true));
  EXPECT_TRUE(h.target()->masks.front().inverted);
}

TEST(LayerMaskTest, SetOpacityClampsAndRejectsNonFinite) {
  MaskHarness h;
  ASSERT_TRUE(AnimationAPP::add_layer_mask(
      h.document, h.composition_id, h.target_id, h.source_id, nullptr));
  EXPECT_TRUE(AnimationAPP::set_layer_mask_opacity(
      h.document, h.composition_id, h.target_id, 2.5f));
  EXPECT_FLOAT_EQ(h.target()->masks.front().opacity, 1.0f);
  EXPECT_TRUE(AnimationAPP::set_layer_mask_opacity(
      h.document, h.composition_id, h.target_id, -0.5f));
  EXPECT_FLOAT_EQ(h.target()->masks.front().opacity, 0.0f);
  EXPECT_FALSE(AnimationAPP::set_layer_mask_opacity(
      h.document, h.composition_id, h.target_id,
      std::numeric_limits<float>::quiet_NaN()));
  EXPECT_FALSE(AnimationAPP::set_layer_mask_opacity(
      h.document, h.composition_id, h.target_id,
      std::numeric_limits<float>::infinity()));
}

TEST(LayerMaskTest, SettersRejectMissingMask) {
  MaskHarness h;
  EXPECT_FALSE(AnimationAPP::set_layer_mask_enabled(
      h.document, h.composition_id, h.target_id, true));
  EXPECT_FALSE(AnimationAPP::set_layer_mask_inverted(
      h.document, h.composition_id, h.target_id, true));
  EXPECT_FALSE(AnimationAPP::set_layer_mask_opacity(
      h.document, h.composition_id, h.target_id, 0.5f));
}

TEST(LayerMaskTest, DeleteSourceLayerCascadesAndClearsTargetMask) {
  MaskHarness h;
  ASSERT_TRUE(AnimationAPP::add_layer_mask(
      h.document, h.composition_id, h.target_id, h.source_id, nullptr));
  ASSERT_TRUE(AnimationAPP::delete_layer(
      h.document, h.composition_id, h.source_id));
  EXPECT_TRUE(h.target()->masks.empty());
  EXPECT_EQ(AnimationAPP::get_layer_mask_slot(
                h.document, h.composition_id, h.target_id),
            nullptr);
}

TEST(LayerMaskTest, DeleteTargetLayerReleasesSourceForReuse) {
  MaskHarness h;
  AnimationAPP::Layer* other_ptr = AnimationAPP::create_raster_layer(
      h.document,
      h.composition_id,
      AnimationAPP::ExposureCreationMode::HoldUntilNext,
      0u);
  ASSERT_NE(other_ptr, nullptr);
  const std::uint32_t other_target_id = other_ptr->id;
  ASSERT_TRUE(AnimationAPP::add_layer_mask(
      h.document, h.composition_id, h.target_id, h.source_id, nullptr));
  ASSERT_TRUE(AnimationAPP::delete_layer(
      h.document, h.composition_id, h.target_id));
  // Source should be reusable as a mask for another target.
  EXPECT_TRUE(AnimationAPP::add_layer_mask(
      h.document,
      h.composition_id,
      other_target_id,
      h.source_id,
      nullptr));
  AnimationAPP::Layer* other_target =
      AnimationAPP::find_layer_by_id(*h.composition(), other_target_id);
  ASSERT_NE(other_target, nullptr);
  ASSERT_EQ(other_target->masks.size(), 1u);
  EXPECT_EQ(other_target->masks.front().source_layer_id, h.source_id);
}

TEST(LayerMaskTest, SerializationRoundTripPreservesSingleMask) {
  MaskHarness h;
  ASSERT_TRUE(AnimationAPP::add_layer_mask(
      h.document, h.composition_id, h.target_id, h.source_id, nullptr));
  // Tweak the slot so default values alone would not pass the test.
  ASSERT_TRUE(AnimationAPP::set_layer_mask_enabled(
      h.document, h.composition_id, h.target_id, false));
  ASSERT_TRUE(AnimationAPP::set_layer_mask_inverted(
      h.document, h.composition_id, h.target_id, true));
  ASSERT_TRUE(AnimationAPP::set_layer_mask_opacity(
      h.document, h.composition_id, h.target_id, 0.25f));

  std::vector<std::uint8_t> payload;
  std::string error;
  ASSERT_TRUE(Encode(h.document, payload, &error)) << error;
  ASSERT_TRUE(AnimationAPP::validate_raster_layer_schema(h.document));

  AnimationAPP::ProjectDocument restored;
  ASSERT_TRUE(Decode(payload.data(), payload.size(), restored, &error))
      << error;
  ASSERT_TRUE(AnimationAPP::validate_raster_layer_schema(restored));
  const AnimationAPP::Layer* restored_target =
      AnimationAPP::find_layer_by_id(
          restored.compositions.front(), h.target_id);
  ASSERT_NE(restored_target, nullptr);
  ASSERT_EQ(restored_target->masks.size(), 1u);
  EXPECT_EQ(restored_target->masks.front().source_layer_id, h.source_id);
  EXPECT_FALSE(restored_target->masks.front().enabled);
  EXPECT_TRUE(restored_target->masks.front().inverted);
  EXPECT_FLOAT_EQ(restored_target->masks.front().opacity, 0.25f);
  EXPECT_FLOAT_EQ(restored_target->masks.front().feather_radius, 0.0f);
}

TEST(LayerMaskTest, SerializationRoundTripWithoutMaskStaysEmpty) {
  MaskHarness h;
  std::vector<std::uint8_t> payload;
  std::string error;
  ASSERT_TRUE(Encode(h.document, payload, &error)) << error;
  AnimationAPP::ProjectDocument restored;
  ASSERT_TRUE(Decode(payload.data(), payload.size(), restored, &error))
      << error;
  const AnimationAPP::Layer* restored_target =
      AnimationAPP::find_layer_by_id(
          restored.compositions.front(), h.target_id);
  ASSERT_NE(restored_target, nullptr);
  EXPECT_TRUE(restored_target->masks.empty());
}

TEST(LayerMaskTest, IsSupportedLayerMaskSlotAcceptsEmptyAndValidSlot) {
  AnimationAPP::LayerMaskSlot empty;
  EXPECT_TRUE(AnimationAPP::is_supported_layer_mask_slot(empty));
  AnimationAPP::LayerMaskSlot valid;
  valid.source_layer_id = 7u;
  valid.opacity = 0.5f;
  valid.feather_radius = 1.0f;
  EXPECT_TRUE(AnimationAPP::is_supported_layer_mask_slot(valid));
}

TEST(LayerMaskTest, IsSupportedLayerMaskSlotRejectsBadValues) {
  AnimationAPP::LayerMaskSlot bad_opacity;
  bad_opacity.source_layer_id = 1u;
  bad_opacity.opacity = 1.5f;
  bad_opacity.feather_radius = 0.0f;
  EXPECT_FALSE(AnimationAPP::is_supported_layer_mask_slot(bad_opacity));
  AnimationAPP::LayerMaskSlot bad_feather;
  bad_feather.source_layer_id = 1u;
  bad_feather.opacity = 0.5f;
  bad_feather.feather_radius = -1.0f;
  EXPECT_FALSE(AnimationAPP::is_supported_layer_mask_slot(bad_feather));
  AnimationAPP::LayerMaskSlot nan_opacity;
  nan_opacity.source_layer_id = 1u;
  nan_opacity.opacity = std::numeric_limits<float>::quiet_NaN();
  nan_opacity.feather_radius = 0.0f;
  EXPECT_FALSE(AnimationAPP::is_supported_layer_mask_slot(nan_opacity));
}

TEST(LayerMaskTest, ValidatorRejectsSelfReferencingSlotAfterHandEdit) {
  // Build a valid document, then bypass the helpers to inject a bad slot
  // and confirm validate_raster_layer_schema catches it. This guards the
  // load path against corrupted projects.
  MaskHarness h;
  ASSERT_TRUE(AnimationAPP::add_layer_mask(
      h.document, h.composition_id, h.target_id, h.source_id, nullptr));
  // Hand-craft a self-referencing slot.
  h.target()->masks.front().source_layer_id = h.target_id;
  EXPECT_FALSE(AnimationAPP::validate_raster_layer_schema(h.document));
}

TEST(LayerMaskTest, ValidatorRejectsUnknownSourceAfterHandEdit) {
  MaskHarness h;
  ASSERT_TRUE(AnimationAPP::add_layer_mask(
      h.document, h.composition_id, h.target_id, h.source_id, nullptr));
  h.target()->masks.front().source_layer_id = 999999u;
  EXPECT_FALSE(AnimationAPP::validate_raster_layer_schema(h.document));
}

TEST(LayerMaskTest, ValidatorRejectsMultiSlotAfterHandEdit) {
  MaskHarness h;
  ASSERT_TRUE(AnimationAPP::add_layer_mask(
      h.document, h.composition_id, h.target_id, h.source_id, nullptr));
  // Push a second slot by hand to confirm the validator guards against
  // future cross-phase corruption.
  AnimationAPP::LayerMaskSlot extra;
  extra.source_layer_id = h.source_id;
  h.target()->masks.push_back(extra);
  EXPECT_FALSE(AnimationAPP::validate_raster_layer_schema(h.document));
}
