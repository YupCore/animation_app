#include "rendering/composition/render_plan.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace {

TEST(RenderPlanTest, DebugDumpContainsOrderedNodesAndFrameInfo) {
    AnimationAPP::RenderPlan plan;
    plan.clear(AnimationAPP::RenderPlanInfo{
        7u,
        120,
        1920u,
        1080u,
    });

    AnimationAPP::RenderNode& render_layer =
        plan.append(AnimationAPP::RenderNodeKind::RenderLayer);
    render_layer.composition_id = 7u;
    render_layer.layer_id = 31u;
    render_layer.layer_index = 0u;
    render_layer.layer_kind = AnimationAPP::LayerKind::Raster;
    render_layer.fb_metadata.target_fbo_id = 11u;
    render_layer.from_cache = true;

    AnimationAPP::RenderNode& composite =
        plan.append(AnimationAPP::RenderNodeKind::CompositeItem);
    composite.composition_id = 7u;
    composite.layer_id = 31u;
    composite.layer_index = 0u;
    composite.output_placement =
        AnimationAPP::LayerRenderOutputPlacement::OverlayAfterLayer;
    composite.fb_metadata.source_texture_id = 41u;
    composite.fb_metadata.target_fbo_id = 99u;

    AnimationAPP::RenderNode& apply_effects =
        plan.append(AnimationAPP::RenderNodeKind::ApplyEffects);
    apply_effects.composition_id = 7u;
    apply_effects.layer_id = 31u;
    apply_effects.layer_index = 0u;

    const std::string dump = plan.debugDump();
    EXPECT_NE(dump.find("RenderPlan comp=7 frame=120 output=1920x1080 nodes=3"), std::string::npos);
    EXPECT_NE(dump.find("[0] kind=RenderLayer"), std::string::npos);
    EXPECT_NE(dump.find("[1] kind=CompositeItem"), std::string::npos);
    EXPECT_NE(dump.find("placement=OverlayAfterLayer"), std::string::npos);
    EXPECT_NE(dump.find("cached=1"), std::string::npos);
    EXPECT_NE(dump.find("[2] kind=ApplyEffects"), std::string::npos);
}

TEST(RenderPlanTest, MutableNodesAllowsExecutionMetadataWriteback) {
    AnimationAPP::RenderPlan plan;
    plan.clear(AnimationAPP::RenderPlanInfo{});
    plan.append(AnimationAPP::RenderNodeKind::CompositeItem);

    std::vector<AnimationAPP::RenderNode>& nodes = plan.mutableNodes();
    ASSERT_EQ(nodes.size(), 1u);
    nodes[0].fb_metadata.source_texture_id = 17u;
    nodes[0].fb_metadata.target_fbo_id = 73u;

    EXPECT_EQ(plan.nodes()[0].fb_metadata.source_texture_id, 17u);
    EXPECT_EQ(plan.nodes()[0].fb_metadata.target_fbo_id, 73u);
}

} // namespace
