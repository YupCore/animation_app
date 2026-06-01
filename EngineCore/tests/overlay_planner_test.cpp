#include "rendering/overlays/overlay_planner.h"

#include <gtest/gtest.h>

namespace {

AnimationAPP::Layer make_active_raster_layer() {
    AnimationAPP::Layer layer;
    layer.id = 11u;
    layer.name = "Raster";
    layer.kind = AnimationAPP::LayerKind::Raster;
    layer.visible = true;
    layer.opacity = 1.0f;
    layer.content.raster.width = 64u;
    layer.content.raster.height = 64u;
    layer.content.raster.exposures = {
        {0, 1, 10u},
        {1, 1, 20u},
        {2, 1, 30u},
        {3, 1, 40u},
    };
    return layer;
}

AnimationAPP::Composition make_composition_with_active_raster() {
    AnimationAPP::Composition composition;
    composition.id = 7u;
    composition.width = 64u;
    composition.height = 64u;
    composition.duration_frames = 4u;
    composition.active_layer_id = 11u;
    composition.onion_skin.enabled = true;
    composition.onion_skin.previous_count = 2u;
    composition.onion_skin.next_count = 1u;
    composition.onion_skin.color_mode = AnimationAPP::OnionSkinColorMode::Color;
    composition.onion_skin.opacity_levels_enabled = true;
    composition.onion_skin.opacity_start = 0.7f;
    composition.onion_skin.opacity_step = 0.2f;
    composition.onion_skin.previous_tint_rgba = {1.0f, 0.0f, 0.0f, 1.0f};
    composition.onion_skin.next_tint_rgba = {0.0f, 0.0f, 1.0f, 1.0f};
    composition.layers.push_back(make_active_raster_layer());
    return composition;
}

TEST(OverlayPlannerTest, EmitsOrderedAroundLayerOnionInserts) {
    AnimationAPP::Composition composition = make_composition_with_active_raster();
    const AnimationAPP::Layer& layer = composition.layers.front();
    AnimationAPP::OverlayPlanner planner;
    AnimationAPP::RasterLayerOverlayPlan plan;

    ASSERT_TRUE(planner.buildRasterLayerPlan(
        composition,
        layer,
        AnimationAPP::FrameTime{2},
        true,
        &plan));

    ASSERT_EQ(plan.inserts.size(), 6u);
    EXPECT_EQ(
        plan.inserts[0].placement,
        AnimationAPP::LayerOverlayPlacement::BeforeLayer);
    EXPECT_EQ(plan.inserts[0].drawing_id, 10u);
    EXPECT_FLOAT_EQ(plan.inserts[0].opacity, 0.5f);
    EXPECT_EQ(plan.inserts[1].drawing_id, 20u);
    EXPECT_FLOAT_EQ(plan.inserts[1].opacity, 0.7f);
    EXPECT_EQ(plan.inserts[2].drawing_id, 40u);
    EXPECT_FLOAT_EQ(plan.inserts[2].opacity, 0.7f);
    EXPECT_EQ(
        plan.inserts[2].tint_mode,
        AnimationAPP::LayerCompositeTintMode::Color);
    EXPECT_EQ(
        plan.inserts[3].placement,
        AnimationAPP::LayerOverlayPlacement::AfterLayer);
    EXPECT_EQ(plan.inserts[3].drawing_id, 10u);
    EXPECT_FLOAT_EQ(plan.inserts[3].opacity, 0.5f);
    EXPECT_EQ(plan.inserts[4].drawing_id, 20u);
    EXPECT_FLOAT_EQ(plan.inserts[4].opacity, 0.7f);
    EXPECT_EQ(plan.inserts[5].drawing_id, 40u);
    EXPECT_FLOAT_EQ(plan.inserts[5].opacity, 0.7f);
}

TEST(OverlayPlannerTest, SkipsNonActiveOrDisabledOnionLayers) {
    AnimationAPP::Composition composition = make_composition_with_active_raster();
    AnimationAPP::Layer inactive = composition.layers.front();
    inactive.id = 22u;
    AnimationAPP::OverlayPlanner planner;
    AnimationAPP::RasterLayerOverlayPlan plan;

    ASSERT_TRUE(planner.buildRasterLayerPlan(
        composition,
        inactive,
        AnimationAPP::FrameTime{1},
        true,
        &plan));
    EXPECT_TRUE(plan.inserts.empty());

    composition.onion_skin.enabled = false;
    ASSERT_TRUE(planner.buildRasterLayerPlan(
        composition,
        composition.layers.front(),
        AnimationAPP::FrameTime{1},
        true,
        &plan));
    EXPECT_TRUE(plan.inserts.empty());
}

} // namespace
