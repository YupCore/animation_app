#include "rendering/renderer_frame_plan.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace {

TEST(RendererFramePlanTest, DebugDumpContainsOrderedOuterNodes) {
    AnimationAPP::RendererFramePlan plan;
    plan.clear(AnimationAPP::RendererFramePlanInfo{
        3u,
        42,
        1280u,
        720u,
    });

    AnimationAPP::RendererFrameNode& present =
        plan.append(AnimationAPP::RendererFrameNodeKind::PresentComposition);
    present.composition_id = 3u;
    present.fb_metadata.source_fbo_id = 12u;
    present.fb_metadata.source_texture_id = 88u;
    present.fb_metadata.target_fbo_id = 21u;

    AnimationAPP::RendererFrameNode& overlay =
        plan.append(AnimationAPP::RendererFrameNodeKind::RenderOverlay);
    overlay.composition_id = 3u;
    overlay.fb_metadata.target_fbo_id = 21u;

    AnimationAPP::RendererFrameNode& readback =
        plan.append(AnimationAPP::RendererFrameNodeKind::ReadbackOutput);
    readback.composition_id = 3u;
    readback.readback_stride = 4096;

    const std::string dump = plan.debugDump();
    EXPECT_NE(
        dump.find("RendererFramePlan comp=3 frame=42 output=1280x720 nodes=3"),
        std::string::npos);
    EXPECT_NE(dump.find("[0] kind=PresentComposition"), std::string::npos);
    EXPECT_NE(dump.find("[1] kind=RenderOverlay"), std::string::npos);
    EXPECT_NE(dump.find("[2] kind=ReadbackOutput"), std::string::npos);
    EXPECT_NE(dump.find("stride=4096"), std::string::npos);
}

TEST(RendererFramePlanTest, FramePlan_WorkAndTraceAreSeparate) {
    AnimationAPP::RendererFramePlan plan;
    plan.clear(AnimationAPP::RendererFramePlanInfo{});
    AnimationAPP::RendererFrameNode& present =
        plan.append(AnimationAPP::RendererFrameNodeKind::PresentComposition);
    present.fb_metadata.target_fbo_id = 44u;
    plan.append(AnimationAPP::RendererFrameNodeKind::ReadbackOutput);

    AnimationAPP::RendererFrameTrace trace;
    trace.resize(plan.size());
    trace.markExecuted(1u);

    EXPECT_EQ(plan.nodes()[0].fb_metadata.target_fbo_id, 44u);
    EXPECT_FALSE(trace.wasExecuted(0u));
    EXPECT_TRUE(trace.wasExecuted(1u));

    std::vector<AnimationAPP::RendererFrameNode>& nodes = plan.mutableNodes();
    nodes[0].fb_metadata.target_fbo_id = 99u;
    EXPECT_EQ(plan.nodes()[0].fb_metadata.target_fbo_id, 99u);
    EXPECT_FALSE(trace.wasExecuted(0u));
    EXPECT_TRUE(trace.wasExecuted(1u));
}

TEST(RendererFrameTraceTest, MarkAndResetRoundTrip) {
    AnimationAPP::RendererFrameTrace trace;
    trace.resize(3u);

    EXPECT_FALSE(trace.wasExecuted(0u));
    EXPECT_FALSE(trace.wasExecuted(1u));
    EXPECT_FALSE(trace.wasExecuted(2u));

    trace.markExecuted(1u);
    EXPECT_TRUE(trace.wasExecuted(1u));
    EXPECT_FALSE(trace.wasExecuted(0u));
    EXPECT_FALSE(trace.wasExecuted(2u));

    trace.reset(1u);
    EXPECT_FALSE(trace.wasExecuted(1u));

    trace.markExecuted(0u);
    trace.markExecuted(2u);
    EXPECT_TRUE(trace.wasExecuted(0u));
    EXPECT_TRUE(trace.wasExecuted(2u));

    trace.resize(3u);
    EXPECT_FALSE(trace.wasExecuted(0u));
    EXPECT_FALSE(trace.wasExecuted(2u));
}

TEST(RendererFrameTraceTest, DebugDumpIncludesExecutedFlag) {
    AnimationAPP::RendererFramePlan plan;
    plan.clear(AnimationAPP::RendererFramePlanInfo{});
    AnimationAPP::RendererFrameNode& present =
        plan.append(AnimationAPP::RendererFrameNodeKind::PresentComposition);
    present.composition_id = 7u;
    plan.append(AnimationAPP::RendererFrameNodeKind::ReadbackOutput);

    AnimationAPP::RendererFrameTrace trace;
    trace.resize(plan.size());
    trace.markExecuted(0u);

    const std::string dump = trace.debugDump(plan);
    EXPECT_NE(dump.find("RendererFrameTrace plan_nodes=2 trace_nodes=2"),
              std::string::npos);
    EXPECT_NE(dump.find("[0] kind=PresentComposition comp=7 executed=1"),
              std::string::npos);
    EXPECT_NE(dump.find("[1] kind=ReadbackOutput"), std::string::npos);
    EXPECT_NE(dump.find("executed=0"), std::string::npos);
}

} // namespace
