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

struct MaskHarness {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  std::uint32_t composition_id = 0u;
  std::uint32_t target_id = 0u;
  std::uint32_t source_a_id = 0u;
  std::uint32_t source_b_id = 0u;

  MaskHarness() {
    AnimationAPP::Composition *composition =
        AnimationAPP::find_composition_by_id(document,
                                             document.active_composition_id);
    composition_id = composition->id;
    AnimationAPP::Layer *target = AnimationAPP::create_raster_layer(
        document, composition->id,
        AnimationAPP::ExposureCreationMode::HoldUntilNext, 0u);
    target_id = target->id;
    AnimationAPP::Layer *source_a = AnimationAPP::create_raster_layer(
        document, composition->id,
        AnimationAPP::ExposureCreationMode::HoldUntilNext, 0u);
    source_a_id = source_a->id;
    AnimationAPP::Layer *source_b = AnimationAPP::create_raster_layer(
        document, composition->id,
        AnimationAPP::ExposureCreationMode::HoldUntilNext, 0u);
    source_b_id = source_b->id;
  }

  AnimationAPP::Composition *composition() {
    return AnimationAPP::find_composition_by_id(document, composition_id);
  }

  AnimationAPP::Layer *target() {
    return AnimationAPP::find_layer_by_id(*composition(), target_id);
  }

  AnimationAPP::Layer *source_a() {
    return AnimationAPP::find_layer_by_id(*composition(), source_a_id);
  }

  AnimationAPP::Layer *source_b() {
    return AnimationAPP::find_layer_by_id(*composition(), source_b_id);
  }
};

} // namespace

TEST(LayerMaskTest, AddMaskHappyPathCreatesOrderedSlotAndBumpsRevisions) {
  MaskHarness h;
  ASSERT_NE(h.target(), nullptr);
  ASSERT_NE(h.source_a(), nullptr);

  const std::uint64_t target_render_before = h.target()->render_revision;
  const std::uint64_t target_content_before = h.target()->content_revision;
  const std::uint64_t comp_render_before = h.composition()->render_revision;
  const std::uint64_t comp_struct_before = h.composition()->structure_revision;

  AnimationAPP::LayerMaskSlot out_slot;
  ASSERT_TRUE(AnimationAPP::add_layer_mask(
      h.document, h.composition_id, h.target_id, h.source_a_id, 0u, &out_slot));

  EXPECT_NE(out_slot.slot_id, 0u);
  EXPECT_EQ(out_slot.source_layer_id, h.source_a_id);
  EXPECT_TRUE(out_slot.enabled);
  EXPECT_FALSE(out_slot.inverted);
  EXPECT_FLOAT_EQ(out_slot.opacity, 1.0f);
  EXPECT_FLOAT_EQ(out_slot.feather_radius, 0.0f);

  ASSERT_EQ(h.target()->masks.size(), 1u);
  EXPECT_EQ(h.target()->masks.front().slot_id, out_slot.slot_id);
  EXPECT_GT(h.target()->render_revision, target_render_before);
  EXPECT_GT(h.target()->content_revision, target_content_before);
  EXPECT_GT(h.composition()->render_revision, comp_render_before);
  EXPECT_GT(h.composition()->structure_revision, comp_struct_before);
}

TEST(LayerMaskTest, StackSupportsMultipleSlotsWithStableIdsAndGetById) {
  MaskHarness h;
  AnimationAPP::LayerMaskSlot first_slot;
  AnimationAPP::LayerMaskSlot second_slot;
  ASSERT_TRUE(AnimationAPP::add_layer_mask(h.document, h.composition_id,
                                           h.target_id, h.source_a_id, 0u,
                                           &first_slot));
  ASSERT_TRUE(AnimationAPP::add_layer_mask(h.document, h.composition_id,
                                           h.target_id, h.source_b_id, 0u,
                                           &second_slot));

  ASSERT_EQ(h.target()->masks.size(), 2u);
  EXPECT_NE(first_slot.slot_id, second_slot.slot_id);
  EXPECT_EQ(h.target()->masks[0].slot_id, first_slot.slot_id);
  EXPECT_EQ(h.target()->masks[1].slot_id, second_slot.slot_id);

  const AnimationAPP::LayerMaskSlot *fetched =
      AnimationAPP::get_layer_mask_slot(h.document, h.composition_id,
                                        h.target_id, second_slot.slot_id);
  ASSERT_NE(fetched, nullptr);
  EXPECT_EQ(fetched->slot_id, second_slot.slot_id);
  EXPECT_EQ(fetched->source_layer_id, h.source_b_id);
}

TEST(LayerMaskTest, RemoveLayerMaskRemovesRequestedSlotOnly) {
  MaskHarness h;
  AnimationAPP::LayerMaskSlot first_slot;
  AnimationAPP::LayerMaskSlot second_slot;
  ASSERT_TRUE(AnimationAPP::add_layer_mask(h.document, h.composition_id,
                                           h.target_id, h.source_a_id, 0u,
                                           &first_slot));
  ASSERT_TRUE(AnimationAPP::add_layer_mask(h.document, h.composition_id,
                                           h.target_id, h.source_b_id, 0u,
                                           &second_slot));

  ASSERT_TRUE(AnimationAPP::remove_layer_mask(h.document, h.composition_id,
                                              h.target_id, first_slot.slot_id));

  ASSERT_EQ(h.target()->masks.size(), 1u);
  EXPECT_EQ(h.target()->masks.front().slot_id, second_slot.slot_id);
  EXPECT_EQ(AnimationAPP::get_layer_mask_slot(h.document, h.composition_id,
                                              h.target_id, first_slot.slot_id),
            nullptr);
}

TEST(LayerMaskTest, ReorderLayerMaskMovesSlotBeforeRequestedSlot) {
  MaskHarness h;
  AnimationAPP::LayerMaskSlot first_slot;
  AnimationAPP::LayerMaskSlot second_slot;
  ASSERT_TRUE(AnimationAPP::add_layer_mask(h.document, h.composition_id,
                                           h.target_id, h.source_a_id, 0u,
                                           &first_slot));
  ASSERT_TRUE(AnimationAPP::add_layer_mask(h.document, h.composition_id,
                                           h.target_id, h.source_b_id, 0u,
                                           &second_slot));

  ASSERT_TRUE(AnimationAPP::reorder_layer_mask(h.document, h.composition_id,
                                               h.target_id, second_slot.slot_id,
                                               first_slot.slot_id));
  ASSERT_EQ(h.target()->masks.size(), 2u);
  EXPECT_EQ(h.target()->masks[0].slot_id, second_slot.slot_id);
  EXPECT_EQ(h.target()->masks[1].slot_id, first_slot.slot_id);

  ASSERT_TRUE(AnimationAPP::reorder_layer_mask(
      h.document, h.composition_id, h.target_id, second_slot.slot_id, 0u));
  ASSERT_EQ(h.target()->masks.size(), 2u);
  EXPECT_EQ(h.target()->masks[0].slot_id, first_slot.slot_id);
  EXPECT_EQ(h.target()->masks[1].slot_id, second_slot.slot_id);
}

TEST(LayerMaskTest, AddMaskRejectsSelfReferenceZeroIdsAndMissingLayers) {
  MaskHarness h;
  EXPECT_FALSE(AnimationAPP::add_layer_mask(
      h.document, h.composition_id, h.target_id, h.target_id, 0u, nullptr));
  EXPECT_FALSE(AnimationAPP::add_layer_mask(h.document, h.composition_id, 0u,
                                            h.source_a_id, 0u, nullptr));
  EXPECT_FALSE(AnimationAPP::add_layer_mask(h.document, h.composition_id,
                                            h.target_id, 0u, 0u, nullptr));
  EXPECT_FALSE(AnimationAPP::add_layer_mask(h.document, 999999u, h.target_id,
                                            h.source_a_id, 0u, nullptr));
  EXPECT_FALSE(AnimationAPP::add_layer_mask(
      h.document, h.composition_id, 999999u, h.source_a_id, 0u, nullptr));
  EXPECT_FALSE(AnimationAPP::add_layer_mask(h.document, h.composition_id,
                                            h.target_id, 999999u, 0u, nullptr));
}

TEST(LayerMaskTest, AddMaskRejectsNonRasterSource) {
  MaskHarness h;
  AnimationAPP::Composition *second = AnimationAPP::create_composition(
      h.document, AnimationAPP::CompositionCreateParams{});
  ASSERT_NE(second, nullptr);
  AnimationAPP::Layer *raster_target = AnimationAPP::create_raster_layer(
      h.document, second->id, AnimationAPP::ExposureCreationMode::HoldUntilNext,
      0u);
  ASSERT_NE(raster_target, nullptr);
  AnimationAPP::Layer *comp_layer = AnimationAPP::create_composition_layer(
      h.document, second->id, h.document.default_composition_id, 0u);
  ASSERT_NE(comp_layer, nullptr);

  EXPECT_FALSE(AnimationAPP::add_layer_mask(
      h.document, second->id, raster_target->id, comp_layer->id, 0u, nullptr));
}

TEST(LayerMaskTest, AddMaskRejectsSourceAlreadyOwnedByOtherTarget) {
  MaskHarness h;
  AnimationAPP::Layer *other_target = AnimationAPP::create_raster_layer(
      h.document, h.composition_id,
      AnimationAPP::ExposureCreationMode::HoldUntilNext, 0u);
  ASSERT_NE(other_target, nullptr);

  ASSERT_TRUE(AnimationAPP::add_layer_mask(
      h.document, h.composition_id, h.target_id, h.source_a_id, 0u, nullptr));
  EXPECT_FALSE(AnimationAPP::add_layer_mask(h.document, h.composition_id,
                                            other_target->id, h.source_a_id, 0u,
                                            nullptr));
}

TEST(LayerMaskTest, AddMaskRejectsMutualSourceTargetCycle) {
  MaskHarness h;

  ASSERT_TRUE(AnimationAPP::add_layer_mask(
      h.document, h.composition_id, h.target_id, h.source_a_id, 0u, nullptr));
  EXPECT_FALSE(AnimationAPP::add_layer_mask(h.document, h.composition_id,
                                            h.source_a_id, h.target_id, 0u,
                                            nullptr));
}

TEST(LayerMaskTest, AddMaskRejectsDuplicatePreferredSlotId) {
  MaskHarness h;
  ASSERT_TRUE(AnimationAPP::add_layer_mask(
      h.document, h.composition_id, h.target_id, h.source_a_id, 77u, nullptr));
  EXPECT_FALSE(AnimationAPP::add_layer_mask(
      h.document, h.composition_id, h.target_id, h.source_b_id, 77u, nullptr));
}

TEST(LayerMaskTest, SettersTargetSpecificSlotAndClampOpacity) {
  MaskHarness h;
  AnimationAPP::LayerMaskSlot first_slot;
  AnimationAPP::LayerMaskSlot second_slot;
  ASSERT_TRUE(AnimationAPP::add_layer_mask(h.document, h.composition_id,
                                           h.target_id, h.source_a_id, 0u,
                                           &first_slot));
  ASSERT_TRUE(AnimationAPP::add_layer_mask(h.document, h.composition_id,
                                           h.target_id, h.source_b_id, 0u,
                                           &second_slot));

  ASSERT_TRUE(AnimationAPP::set_layer_mask_enabled(
      h.document, h.composition_id, h.target_id, second_slot.slot_id, false));
  ASSERT_TRUE(AnimationAPP::set_layer_mask_inverted(
      h.document, h.composition_id, h.target_id, second_slot.slot_id, true));
  ASSERT_TRUE(AnimationAPP::set_layer_mask_opacity(
      h.document, h.composition_id, h.target_id, second_slot.slot_id, 2.5f));
  ASSERT_TRUE(AnimationAPP::set_layer_mask_feather(
      h.document, h.composition_id, h.target_id, second_slot.slot_id, 4.0f));

  EXPECT_TRUE(h.target()->masks[0].enabled);
  EXPECT_FALSE(h.target()->masks[1].enabled);
  EXPECT_TRUE(h.target()->masks[1].inverted);
  EXPECT_FLOAT_EQ(h.target()->masks[1].opacity, 1.0f);
  EXPECT_FLOAT_EQ(h.target()->masks[1].feather_radius, 4.0f);

  ASSERT_TRUE(AnimationAPP::set_layer_mask_opacity(
      h.document, h.composition_id, h.target_id, second_slot.slot_id, -0.5f));
  EXPECT_FLOAT_EQ(h.target()->masks[1].opacity, 0.0f);
  ASSERT_TRUE(AnimationAPP::set_layer_mask_feather(
      h.document, h.composition_id, h.target_id, second_slot.slot_id, -3.0f));
  EXPECT_FLOAT_EQ(h.target()->masks[1].feather_radius, 0.0f);

  EXPECT_FALSE(AnimationAPP::set_layer_mask_opacity(
      h.document, h.composition_id, h.target_id, second_slot.slot_id,
      std::numeric_limits<float>::quiet_NaN()));
  EXPECT_FALSE(AnimationAPP::set_layer_mask_opacity(
      h.document, h.composition_id, h.target_id, second_slot.slot_id,
      std::numeric_limits<float>::infinity()));
  EXPECT_FALSE(AnimationAPP::set_layer_mask_feather(
      h.document, h.composition_id, h.target_id, second_slot.slot_id,
      std::numeric_limits<float>::quiet_NaN()));
  EXPECT_FALSE(AnimationAPP::set_layer_mask_feather(
      h.document, h.composition_id, h.target_id, second_slot.slot_id,
      std::numeric_limits<float>::infinity()));
}

TEST(LayerMaskTest, MaskOpacityAndFeatherUseSharedAnimationChannels) {
  MaskHarness h;
  AnimationAPP::LayerMaskSlot first_slot;
  AnimationAPP::LayerMaskSlot second_slot;
  ASSERT_TRUE(AnimationAPP::add_layer_mask(h.document, h.composition_id,
                                           h.target_id, h.source_a_id, 0u,
                                           &first_slot));
  ASSERT_TRUE(AnimationAPP::add_layer_mask(h.document, h.composition_id,
                                           h.target_id, h.source_b_id, 0u,
                                           &second_slot));
  ASSERT_TRUE(AnimationAPP::set_layer_mask_opacity(
      h.document, h.composition_id, h.target_id, second_slot.slot_id, 0.25f));
  ASSERT_TRUE(AnimationAPP::set_layer_mask_feather(
      h.document, h.composition_id, h.target_id, second_slot.slot_id, 2.0f));

  EXPECT_TRUE(AnimationAPP::toggle_layer_property_animation(
      h.document, h.composition_id, h.target_id,
      AnimationAPP::PropertyDomain::LayerMask, 0u, 0u));
  EXPECT_FALSE(AnimationAPP::toggle_layer_property_animation(
      h.document, h.composition_id, h.target_id,
      AnimationAPP::PropertyDomain::LayerMask, 2u, 0u));
  EXPECT_FALSE(AnimationAPP::set_layer_property_keyframe(
      h.document, h.composition_id, h.target_id,
      AnimationAPP::PropertyDomain::LayerMask, 1u, 2u,
      AnimationAPP::FrameTime{0}, 1.0f));

  ASSERT_TRUE(AnimationAPP::set_layer_property_keyframe(
      h.document, h.composition_id, h.target_id,
      AnimationAPP::PropertyDomain::LayerMask, 1u, 0u,
      AnimationAPP::FrameTime{0}, 0.2f));
  ASSERT_TRUE(AnimationAPP::set_layer_property_keyframe(
      h.document, h.composition_id, h.target_id,
      AnimationAPP::PropertyDomain::LayerMask, 1u, 0u,
      AnimationAPP::FrameTime{10}, 0.8f));
  ASSERT_TRUE(AnimationAPP::set_layer_property_keyframe(
      h.document, h.composition_id, h.target_id,
      AnimationAPP::PropertyDomain::LayerMask, 1u, 1u,
      AnimationAPP::FrameTime{0}, 2.0f));
  ASSERT_TRUE(AnimationAPP::set_layer_property_keyframe(
      h.document, h.composition_id, h.target_id,
      AnimationAPP::PropertyDomain::LayerMask, 1u, 1u,
      AnimationAPP::FrameTime{10}, 8.0f));

  bool has_animated_value = false;
  const std::vector<AnimationAPP::LayerMaskSlot> slots =
      AnimationAPP::evaluate_layer_mask_slots(
          *h.target(), AnimationAPP::FrameTime{5}, &has_animated_value);

  ASSERT_TRUE(has_animated_value);
  ASSERT_EQ(slots.size(), 2u);
  EXPECT_EQ(slots[1].slot_id, second_slot.slot_id);
  EXPECT_FLOAT_EQ(slots[1].opacity, 0.5f);
  EXPECT_FLOAT_EQ(slots[1].feather_radius, 5.0f);
  EXPECT_FLOAT_EQ(h.target()->masks[1].opacity, 0.25f);
  EXPECT_FLOAT_EQ(h.target()->masks[1].feather_radius, 2.0f);
}

TEST(LayerMaskTest, DeleteSourceLayerCascadesMatchingSlotsOnly) {
  MaskHarness h;
  AnimationAPP::LayerMaskSlot first_slot;
  AnimationAPP::LayerMaskSlot second_slot;
  ASSERT_TRUE(AnimationAPP::add_layer_mask(h.document, h.composition_id,
                                           h.target_id, h.source_a_id, 0u,
                                           &first_slot));
  ASSERT_TRUE(AnimationAPP::add_layer_mask(h.document, h.composition_id,
                                           h.target_id, h.source_b_id, 0u,
                                           &second_slot));

  ASSERT_TRUE(
      AnimationAPP::delete_layer(h.document, h.composition_id, h.source_a_id));

  ASSERT_EQ(h.target()->masks.size(), 1u);
  EXPECT_EQ(h.target()->masks.front().slot_id, second_slot.slot_id);
  EXPECT_EQ(h.target()->masks.front().source_layer_id, h.source_b_id);
}

TEST(LayerMaskTest, DeleteTargetLayerReleasesSourceForReuse) {
  MaskHarness h;
  AnimationAPP::Layer *other_target = AnimationAPP::create_raster_layer(
      h.document, h.composition_id,
      AnimationAPP::ExposureCreationMode::HoldUntilNext, 0u);
  ASSERT_NE(other_target, nullptr);
  ASSERT_TRUE(AnimationAPP::add_layer_mask(
      h.document, h.composition_id, h.target_id, h.source_a_id, 0u, nullptr));
  ASSERT_TRUE(
      AnimationAPP::delete_layer(h.document, h.composition_id, h.target_id));
  EXPECT_TRUE(AnimationAPP::add_layer_mask(h.document, h.composition_id,
                                           other_target->id, h.source_a_id, 0u,
                                           nullptr));
}

TEST(LayerMaskTest, SerializationRoundTripPreservesStackOrderIdsAndValues) {
  MaskHarness h;
  AnimationAPP::LayerMaskSlot first_slot;
  AnimationAPP::LayerMaskSlot second_slot;
  ASSERT_TRUE(AnimationAPP::add_layer_mask(h.document, h.composition_id,
                                           h.target_id, h.source_a_id, 500u,
                                           &first_slot));
  ASSERT_TRUE(AnimationAPP::add_layer_mask(h.document, h.composition_id,
                                           h.target_id, h.source_b_id, 700u,
                                           &second_slot));
  ASSERT_TRUE(AnimationAPP::set_layer_mask_enabled(
      h.document, h.composition_id, h.target_id, first_slot.slot_id, false));
  ASSERT_TRUE(AnimationAPP::set_layer_mask_inverted(
      h.document, h.composition_id, h.target_id, second_slot.slot_id, true));
  ASSERT_TRUE(AnimationAPP::set_layer_mask_opacity(
      h.document, h.composition_id, h.target_id, second_slot.slot_id, 0.25f));
  ASSERT_TRUE(AnimationAPP::reorder_layer_mask(h.document, h.composition_id,
                                               h.target_id, second_slot.slot_id,
                                               first_slot.slot_id));

  std::vector<std::uint8_t> payload;
  std::string error;
  ASSERT_TRUE(Encode(h.document, payload, &error)) << error;

  AnimationAPP::ProjectDocument restored;
  ASSERT_TRUE(Decode(payload.data(), payload.size(), restored, &error))
      << error;
  ASSERT_TRUE(AnimationAPP::validate_raster_layer_schema(restored));

  const AnimationAPP::Composition *composition =
      AnimationAPP::find_composition_by_id(restored, h.composition_id);
  ASSERT_NE(composition, nullptr);
  const AnimationAPP::Layer *restored_target =
      AnimationAPP::find_layer_by_id(*composition, h.target_id);
  ASSERT_NE(restored_target, nullptr);
  ASSERT_EQ(restored_target->masks.size(), 2u);

  EXPECT_EQ(restored_target->masks[0].slot_id, second_slot.slot_id);
  EXPECT_EQ(restored_target->masks[0].source_layer_id, h.source_b_id);
  EXPECT_TRUE(restored_target->masks[0].enabled);
  EXPECT_TRUE(restored_target->masks[0].inverted);
  EXPECT_EQ(restored_target->masks[0].mode, AnimationAPP::LayerMaskMode::Add);
  EXPECT_FLOAT_EQ(restored_target->masks[0].opacity, 0.25f);

  EXPECT_EQ(restored_target->masks[1].slot_id, first_slot.slot_id);
  EXPECT_EQ(restored_target->masks[1].source_layer_id, h.source_a_id);
  EXPECT_FALSE(restored_target->masks[1].enabled);
}

TEST(LayerMaskTest, IsSupportedLayerMaskSlotValidatesSlotIdsAndFiniteValues) {
  AnimationAPP::LayerMaskSlot empty;
  EXPECT_TRUE(AnimationAPP::is_supported_layer_mask_slot(empty));

  AnimationAPP::LayerMaskSlot valid;
  valid.slot_id = 7u;
  valid.source_layer_id = 8u;
  valid.opacity = 0.5f;
  valid.feather_radius = 1.0f;
  valid.mode = AnimationAPP::LayerMaskMode::Difference;
  EXPECT_TRUE(AnimationAPP::is_supported_layer_mask_slot(valid));

  AnimationAPP::LayerMaskSlot bad_slot_id;
  bad_slot_id.source_layer_id = 8u;
  EXPECT_FALSE(AnimationAPP::is_supported_layer_mask_slot(bad_slot_id));

  AnimationAPP::LayerMaskSlot bad_opacity;
  bad_opacity.slot_id = 1u;
  bad_opacity.source_layer_id = 8u;
  bad_opacity.opacity = 1.5f;
  EXPECT_FALSE(AnimationAPP::is_supported_layer_mask_slot(bad_opacity));

  AnimationAPP::LayerMaskSlot bad_feather;
  bad_feather.slot_id = 1u;
  bad_feather.source_layer_id = 8u;
  bad_feather.feather_radius = -1.0f;
  EXPECT_FALSE(AnimationAPP::is_supported_layer_mask_slot(bad_feather));

  AnimationAPP::LayerMaskSlot nan_opacity;
  nan_opacity.slot_id = 1u;
  nan_opacity.source_layer_id = 8u;
  nan_opacity.opacity = std::numeric_limits<float>::quiet_NaN();
  EXPECT_FALSE(AnimationAPP::is_supported_layer_mask_slot(nan_opacity));
}

TEST(LayerMaskTest,
     ValidatorRejectsSelfReferenceDuplicateSlotIdAndDuplicateSourceOwnership) {
  MaskHarness h;
  ASSERT_TRUE(AnimationAPP::add_layer_mask(
      h.document, h.composition_id, h.target_id, h.source_a_id, 0u, nullptr));
  ASSERT_TRUE(AnimationAPP::add_layer_mask(
      h.document, h.composition_id, h.target_id, h.source_b_id, 0u, nullptr));

  h.target()->masks.front().source_layer_id = h.target_id;
  EXPECT_FALSE(AnimationAPP::validate_raster_layer_schema(h.document));

  h.target()->masks.front().source_layer_id = h.source_a_id;
  h.target()->masks[1].slot_id = h.target()->masks.front().slot_id;
  EXPECT_FALSE(AnimationAPP::validate_raster_layer_schema(h.document));

  h.target()->masks[1].slot_id += 1000u;
  AnimationAPP::Layer *other_target = AnimationAPP::create_raster_layer(
      h.document, h.composition_id,
      AnimationAPP::ExposureCreationMode::HoldUntilNext, 0u);
  ASSERT_NE(other_target, nullptr);
  AnimationAPP::LayerMaskSlot duplicate_source_slot;
  duplicate_source_slot.slot_id = h.target()->masks[1].slot_id + 1u;
  duplicate_source_slot.source_layer_id = h.source_a_id;
  other_target->masks.push_back(duplicate_source_slot);
  EXPECT_FALSE(AnimationAPP::validate_raster_layer_schema(h.document));
}

TEST(LayerMaskTest, SetLayerMaskModeUpdatesEnabledStateAndRenderRevision) {
  MaskHarness h;
  AnimationAPP::LayerMaskSlot slot;
  ASSERT_TRUE(AnimationAPP::add_layer_mask(h.document, h.composition_id,
                                           h.target_id, h.source_a_id, 0u,
                                           &slot));
  const std::uint64_t before_revision =
      h.composition()->render_revision;

  ASSERT_TRUE(AnimationAPP::set_layer_mask_mode(
      h.document, h.composition_id, h.target_id, slot.slot_id,
      AnimationAPP::LayerMaskMode::Subtract));
  ASSERT_NE(h.target(), nullptr);
  ASSERT_EQ(h.target()->masks.front().mode,
            AnimationAPP::LayerMaskMode::Subtract);
  EXPECT_TRUE(h.target()->masks.front().enabled);
  EXPECT_GT(h.composition()->render_revision, before_revision);

  ASSERT_TRUE(AnimationAPP::set_layer_mask_mode(
      h.document, h.composition_id, h.target_id, slot.slot_id,
      AnimationAPP::LayerMaskMode::None));
  EXPECT_EQ(h.target()->masks.front().mode, AnimationAPP::LayerMaskMode::None);
  EXPECT_FALSE(h.target()->masks.front().enabled);
}
