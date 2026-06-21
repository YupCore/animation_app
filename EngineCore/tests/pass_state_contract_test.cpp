#ifdef _WIN32

// Pass state contract tests.
//
// Each pass / helper has an implicit GL state contract: what it
// binds, what it leaves bound, what it restores, what it expects
// from the caller. This file pins those contracts down with narrow
// tests so a regression surfaces here instead of as a flaky
// downstream symptom.
//
// The tests intentionally use glGetIntegerv to read state. That
// is acceptable in test instrumentation; production frame code
// must not query GL state. See docs/native_core.md for the rule.

#include "gl_test_fixture.h"
#include "gl_test_scopes.h"

#include "gpu/framebuffer.h"
#include "gpu/framebuffer_desc.h"
#include "gpu/gl_helpers.h"
#include "gpu/texture.h"
#include "rendering/composition/layer_composite_pass.h"
#include "rendering/passes/present_pass.h"
#include "rendering/presentation/readback_buffer.h"
#include "rendering/render_target_desc.h"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <vector>

namespace {

constexpr int kTargetWidth = 8;
constexpr int kTargetHeight = 8;

struct FramebufferSnapshot {
    GLint read_binding = 0;
    GLint draw_binding = 0;
    GLint blend = 0;
    GLint scissor = 0;
    GLint depth = 0;
    GLint cull = 0;
    GLint framebuffer_srgb = 0;
    GLint viewport[4] = {0, 0, 0, 0};
};

FramebufferSnapshot captureState() {
    FramebufferSnapshot s;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &s.read_binding);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &s.draw_binding);
    glGetIntegerv(GL_BLEND, &s.blend);
    glGetIntegerv(GL_SCISSOR_TEST, &s.scissor);
    glGetIntegerv(GL_DEPTH_TEST, &s.depth);
    glGetIntegerv(GL_CULL_FACE, &s.cull);
    glGetIntegerv(GL_FRAMEBUFFER_SRGB, &s.framebuffer_srgb);
    glGetIntegerv(GL_VIEWPORT, s.viewport);
    return s;
}

bool operator==(const FramebufferSnapshot& a, const FramebufferSnapshot& b) {
    return a.read_binding == b.read_binding &&
           a.draw_binding == b.draw_binding &&
           a.blend == b.blend &&
           a.scissor == b.scissor &&
           a.depth == b.depth &&
           a.cull == b.cull &&
           a.framebuffer_srgb == b.framebuffer_srgb &&
           a.viewport[0] == b.viewport[0] &&
           a.viewport[1] == b.viewport[1] &&
           a.viewport[2] == b.viewport[2] &&
           a.viewport[3] == b.viewport[3];
}

std::string describeStateDiff(const FramebufferSnapshot& before,
                              const FramebufferSnapshot& after) {
    std::string out;
    if (before.read_binding != after.read_binding) {
        out += " read_binding " + std::to_string(before.read_binding) +
               "->" + std::to_string(after.read_binding);
    }
    if (before.draw_binding != after.draw_binding) {
        out += " draw_binding " + std::to_string(before.draw_binding) +
               "->" + std::to_string(after.draw_binding);
    }
    if (before.blend != after.blend) {
        out += " blend " + std::to_string(before.blend) +
               "->" + std::to_string(after.blend);
    }
    if (before.scissor != after.scissor) {
        out += " scissor " + std::to_string(before.scissor) +
               "->" + std::to_string(after.scissor);
    }
    if (before.depth != after.depth) {
        out += " depth " + std::to_string(before.depth) +
               "->" + std::to_string(after.depth);
    }
    if (before.cull != after.cull) {
        out += " cull " + std::to_string(before.cull) +
               "->" + std::to_string(after.cull);
    }
    if (before.framebuffer_srgb != after.framebuffer_srgb) {
        out += " framebuffer_srgb " + std::to_string(before.framebuffer_srgb) +
               "->" + std::to_string(after.framebuffer_srgb);
    }
    for (int i = 0; i < 4; ++i) {
        if (before.viewport[i] != after.viewport[i]) {
            out += " viewport[" + std::to_string(i) + "] " +
                   std::to_string(before.viewport[i]) + "->" +
                   std::to_string(after.viewport[i]);
        }
    }
    return out.empty() ? " (no diff)" : out;
}

AnimationAPP::Framebuffer makeRgba8Fbo(const char* name) {
    AnimationAPP::Framebuffer fbo;
    const bool ok = fbo.create(
        name,
        kTargetWidth,
        kTargetHeight,
        false,
        GL_RGBA8,
        GL_RGBA,
        GL_UNSIGNED_BYTE,
        GL_NEAREST,
        GL_CLAMP_TO_EDGE);
    EXPECT_TRUE(ok);
    return fbo;
}

// -----------------------------------------------------------------------
// LayerCompositePass
// -----------------------------------------------------------------------

class LayerCompositePassContract : public animationapp_test::GlTestFixture {
protected:
    void SetUp() override {
        GlTestFixture::SetUp();
        ASSERT_TRUE(m_pass.initialize());
    }

    void TearDown() override {
        m_pass.shutdown();
        GlTestFixture::TearDown();
    }

    AnimationAPP::LayerCompositePass m_pass;
};

TEST_F(LayerCompositePassContract, BeginCompositionTargetLeavesTargetBoundAndRestoresState) {
    if (!GLAD_GL_VERSION_3_3) {
        GTEST_SKIP() << "Requires OpenGL 3.3+";
    }

    AnimationAPP::Framebuffer other = makeRgba8Fbo("LCPContract_Other");
    AnimationAPP::Framebuffer target = makeRgba8Fbo("LCPContract_Target");
    ASSERT_TRUE(other.isValid());
    ASSERT_TRUE(target.isValid());

    // Set up a non-default prior state so we can detect any
    // failure to restore. The pass is supposed to bind target,
    // clear, and put blend/scissor/depth/cull/sRGB back to what
    // they were.
    AnimationAPP::GlHelpers::bindFramebuffer(other, true);
    glEnable(GL_BLEND);
    glEnable(GL_SCISSOR_TEST);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glEnable(GL_FRAMEBUFFER_SRGB);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glViewport(3, 3, 5, 5);
    const FramebufferSnapshot before = captureState();

    m_pass.beginCompositionTarget(target, glm::vec4(0.5f, 0.25f, 0.75f, 1.0f));

    const FramebufferSnapshot after = captureState();
    EXPECT_EQ(after.draw_binding, static_cast<GLint>(target.getID()))
        << "draw FBO must be bound to target on return";
    EXPECT_EQ(after.read_binding, static_cast<GLint>(target.getID()))
        << "read FBO must also be bound to target on return "
        << "(GlHelpers::bindFramebuffer default binds both read and draw); "
        << "diff:" << describeStateDiff(before, after);
    EXPECT_EQ(after.blend, before.blend)
        << "blend must be restored; diff:" << describeStateDiff(before, after);
    EXPECT_EQ(after.scissor, before.scissor)
        << "scissor must be restored; diff:" << describeStateDiff(before, after);
    EXPECT_EQ(after.depth, before.depth)
        << "depth must be restored; diff:" << describeStateDiff(before, after);
    EXPECT_EQ(after.cull, before.cull)
        << "cull must be restored; diff:" << describeStateDiff(before, after);
    EXPECT_EQ(after.framebuffer_srgb, before.framebuffer_srgb)
        << "framebuffer_srgb must be restored; diff:" << describeStateDiff(before, after);
    EXPECT_EQ(after.viewport[0], 0)
        << "viewport must be at target origin; diff:" << describeStateDiff(before, after);
    EXPECT_EQ(after.viewport[2], kTargetWidth)
        << "viewport width must match target; diff:" << describeStateDiff(before, after);
    EXPECT_EQ(after.viewport[3], kTargetHeight)
        << "viewport height must match target; diff:" << describeStateDiff(before, after);
}

TEST_F(LayerCompositePassContract, CompositeLeavesTargetBoundAndRestoresState) {
    if (!GLAD_GL_VERSION_3_3) {
        GTEST_SKIP() << "Requires OpenGL 3.3+";
    }

    constexpr int kSrcSize = 4;
    const unsigned char white_pixels[kSrcSize * kSrcSize * 4u] = {};
    AnimationAPP::Texture source;
    ASSERT_TRUE(source.create(
        "LCPContract_Source",
        kSrcSize,
        kSrcSize,
        white_pixels,
        GL_RGBA8,
        GL_RGBA,
        GL_UNSIGNED_BYTE));

    AnimationAPP::Framebuffer destination = makeRgba8Fbo("LCPContract_Destination");
    AnimationAPP::Framebuffer target = makeRgba8Fbo("LCPContract_Target");
    AnimationAPP::Framebuffer other = makeRgba8Fbo("LCPContract_Other");
    ASSERT_TRUE(destination.isValid());
    ASSERT_TRUE(target.isValid());
    ASSERT_TRUE(other.isValid());

    AnimationAPP::GlHelpers::bindFramebuffer(other, true);
    glEnable(GL_BLEND);
    glEnable(GL_SCISSOR_TEST);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glEnable(GL_FRAMEBUFFER_SRGB);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glViewport(7, 7, 1, 1);
    const FramebufferSnapshot before = captureState();

    AnimationAPP::LayerRenderTransform state;
    state.opacity = 1.0f;
    state.source_geometry.full_local_rect = AnimationAPP::RasterIntRect{0, 0, kSrcSize, kSrcSize};
    state.source_geometry.visible_local_rect = state.source_geometry.full_local_rect;
    state.source_geometry.sample_local_rect = state.source_geometry.full_local_rect;
    state.source_geometry.texture_width = static_cast<std::uint32_t>(kSrcSize);
    state.source_geometry.texture_height = static_cast<std::uint32_t>(kSrcSize);
    state.composition_to_local = glm::mat3(1.0f);
    state.local_to_composition = glm::mat3(1.0f);

    ASSERT_TRUE(m_pass.compositeRasterLayerOverColor(
        state,
        source.getID(),
        glm::vec4(0.0f, 0.0f, 0.0f, 1.0f),
        target));

    const FramebufferSnapshot after = captureState();
    EXPECT_EQ(after.draw_binding, static_cast<GLint>(target.getID()))
        << "draw FBO must be target on return; diff:" << describeStateDiff(before, after);
    EXPECT_EQ(after.read_binding, static_cast<GLint>(target.getID()))
        << "read FBO must also be target on return "
        << "(GlHelpers::bindFramebuffer default binds both read and draw); "
        << "diff:" << describeStateDiff(before, after);
    EXPECT_EQ(after.blend, before.blend)
        << "blend must be restored; diff:" << describeStateDiff(before, after);
    EXPECT_EQ(after.scissor, before.scissor)
        << "scissor must be restored; diff:" << describeStateDiff(before, after);
    EXPECT_EQ(after.depth, before.depth)
        << "depth must be restored; diff:" << describeStateDiff(before, after);
    EXPECT_EQ(after.cull, before.cull)
        << "cull must be restored; diff:" << describeStateDiff(before, after);
    EXPECT_EQ(after.framebuffer_srgb, before.framebuffer_srgb)
        << "framebuffer_srgb must be restored; diff:" << describeStateDiff(before, after);
    EXPECT_EQ(after.viewport[2], kTargetWidth)
        << "viewport width must match target; diff:" << describeStateDiff(before, after);
    EXPECT_EQ(after.viewport[3], kTargetHeight)
        << "viewport height must match target; diff:" << describeStateDiff(before, after);
}

// -----------------------------------------------------------------------
// PresentPass
// -----------------------------------------------------------------------

class PresentPassContract : public animationapp_test::GlTestFixture {
protected:
    void SetUp() override {
        GlTestFixture::SetUp();
        ASSERT_TRUE(m_pass.initialize());
    }

    void TearDown() override {
        m_pass.shutdown();
        GlTestFixture::TearDown();
    }

    AnimationAPP::PresentPass m_pass;
};

TEST_F(PresentPassContract, PresentToOutputLeavesTargetBoundAndRestoresState) {
    if (!GLAD_GL_VERSION_3_3) {
        GTEST_SKIP() << "Requires OpenGL 3.3+";
    }

    constexpr int kCompSize = 16;
    const unsigned char white_pixels[kCompSize * kCompSize * 4u] = {};
    AnimationAPP::Texture composition_tex;
    ASSERT_TRUE(composition_tex.create(
        "PresentContract_Composition",
        kCompSize,
        kCompSize,
        white_pixels,
        GL_RGBA8,
        GL_RGBA,
        GL_UNSIGNED_BYTE));

    AnimationAPP::Framebuffer composition_output;
    ASSERT_TRUE(composition_output.create(
        "PresentContract_CompositionFbo",
        kCompSize,
        kCompSize,
        false,
        GL_RGBA8,
        GL_RGBA,
        GL_UNSIGNED_BYTE,
        GL_NEAREST,
        GL_CLAMP_TO_EDGE));
    AnimationAPP::Framebuffer output_target = makeRgba8Fbo("PresentContract_Output");
    AnimationAPP::Framebuffer other = makeRgba8Fbo("PresentContract_Other");
    ASSERT_TRUE(output_target.isValid());
    ASSERT_TRUE(other.isValid());

    AnimationAPP::GlHelpers::bindFramebuffer(other, true);
    glEnable(GL_BLEND);
    glEnable(GL_SCISSOR_TEST);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glEnable(GL_FRAMEBUFFER_SRGB);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glViewport(11, 11, 1, 1);
    const FramebufferSnapshot before = captureState();

    ASSERT_TRUE(m_pass.presentToOutput(composition_output, output_target));

    const FramebufferSnapshot after = captureState();
    EXPECT_EQ(after.draw_binding, static_cast<GLint>(output_target.getID()))
        << "draw FBO must be output_target on return; diff:" << describeStateDiff(before, after);
    EXPECT_EQ(after.read_binding, static_cast<GLint>(output_target.getID()))
        << "read FBO must also be output_target on return "
        << "(GlHelpers::runFullscreenPass binds both read and draw); "
        << "diff:" << describeStateDiff(before, after);
    EXPECT_EQ(after.blend, before.blend)
        << "blend must be restored; diff:" << describeStateDiff(before, after);
    EXPECT_EQ(after.scissor, before.scissor)
        << "scissor must be restored; diff:" << describeStateDiff(before, after);
    EXPECT_EQ(after.depth, before.depth)
        << "depth must be restored; diff:" << describeStateDiff(before, after);
    EXPECT_EQ(after.cull, before.cull)
        << "cull must be restored; diff:" << describeStateDiff(before, after);
    EXPECT_EQ(after.framebuffer_srgb, before.framebuffer_srgb)
        << "framebuffer_srgb must be restored; diff:" << describeStateDiff(before, after);
    EXPECT_EQ(after.viewport[2], kTargetWidth)
        << "viewport width must match target; diff:" << describeStateDiff(before, after);
    EXPECT_EQ(after.viewport[3], kTargetHeight)
        << "viewport height must match target; diff:" << describeStateDiff(before, after);
}

// -----------------------------------------------------------------------
// Readback helpers
// -----------------------------------------------------------------------

class ReadbackHelpersContract : public animationapp_test::GlTestFixture {};

TEST_F(ReadbackHelpersContract, ReadFramebufferRgba8TopToBottomRestoresPriorFramebufferBindings) {
    AnimationAPP::Framebuffer src = makeRgba8Fbo("ReadbackContract_Src");
    AnimationAPP::Framebuffer other = makeRgba8Fbo("ReadbackContract_Other");
    AnimationAPP::Framebuffer unused;
    ASSERT_TRUE(src.isValid());
    ASSERT_TRUE(other.isValid());

    AnimationAPP::GlHelpers::bindFramebuffer(other, true);
    const GLint prior_read = [&] {
        GLint v = 0;
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &v);
        return v;
    }();
    EXPECT_EQ(prior_read, static_cast<GLint>(other.getID()));

    AnimationAPP::ReadbackBuffer scratch;
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(kTargetWidth) *
                                     static_cast<std::size_t>(kTargetHeight) * 4u);
    ASSERT_TRUE(AnimationAPP::GlHelpers::readFramebufferRgba8TopToBottom(
        src,
        scratch,
        pixels.data(),
        kTargetWidth * 4));

    GLint after_read = 0;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &after_read);
    EXPECT_EQ(after_read, static_cast<GLint>(other.getID()))
        << "readFramebufferRgba8TopToBottom must restore the prior GL_READ_FRAMEBUFFER";

    GLint after_draw = 0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &after_draw);
    EXPECT_EQ(after_draw, static_cast<GLint>(other.getID()))
        << "readFramebufferRgba8TopToBottom must restore the prior GL_DRAW_FRAMEBUFFER";
}

TEST_F(ReadbackHelpersContract, ClearTexture2DRestoresPriorFramebufferBindings) {
    constexpr int kSize = 4;
    AnimationAPP::Texture texture;
    const unsigned char black_pixels[kSize * kSize * 4u] = {};
    ASSERT_TRUE(texture.create(
        "ClearTextureContract",
        kSize,
        kSize,
        black_pixels,
        GL_RGBA8,
        GL_RGBA,
        GL_UNSIGNED_BYTE));

    AnimationAPP::Framebuffer other = makeRgba8Fbo("ClearTextureContract_Other");
    ASSERT_TRUE(other.isValid());

    AnimationAPP::GlHelpers::bindFramebuffer(other, true);

    GLint expected_read = 0;
    GLint expected_draw = 0;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &expected_read);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &expected_draw);

    AnimationAPP::GlHelpers::clearTexture2D(texture, 1.0f, 0.0f, 0.0f, 1.0f);

    GLint after_read = 0;
    GLint after_draw = 0;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &after_read);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &after_draw);
    EXPECT_EQ(after_read, expected_read)
        << "clearTexture2D must restore GL_READ_FRAMEBUFFER_BINDING";
    EXPECT_EQ(after_draw, expected_draw)
        << "clearTexture2D must restore GL_DRAW_FRAMEBUFFER_BINDING";
}

TEST_F(ReadbackHelpersContract, ReadTexture2DRestoresPriorFramebufferBindings) {
    constexpr int kSize = 4;
    AnimationAPP::Texture texture;
    const unsigned char white_pixels[kSize * kSize * 4u] = {};
    ASSERT_TRUE(texture.create(
        "ReadTextureContract",
        kSize,
        kSize,
        white_pixels,
        GL_RGBA8,
        GL_RGBA,
        GL_UNSIGNED_BYTE));

    AnimationAPP::Framebuffer other = makeRgba8Fbo("ReadTextureContract_Other");
    ASSERT_TRUE(other.isValid());

    AnimationAPP::GlHelpers::bindFramebuffer(other, true);

    GLint expected_read = 0;
    GLint expected_draw = 0;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &expected_read);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &expected_draw);

    const auto pixels =
        AnimationAPP::GlHelpers::readTexture2D(texture, 0, 0, 1, 1);
    EXPECT_EQ(pixels.size(), 4u);

    GLint after_read = 0;
    GLint after_draw = 0;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &after_read);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &after_draw);
    EXPECT_EQ(after_read, expected_read)
        << "readTexture2D must restore GL_READ_FRAMEBUFFER_BINDING";
    EXPECT_EQ(after_draw, expected_draw)
        << "readTexture2D must restore GL_DRAW_FRAMEBUFFER_BINDING";
}

}  // namespace

#endif  // _WIN32
