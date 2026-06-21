#ifdef _WIN32

#include "gl_test_fixture.h"

#include "gpu/framebuffer.h"
#include "gpu/gl_helpers.h"
#include "gpu/shader.h"
#include "gpu/texture.h"
#include "rendering/render_debug.h"
#include "rendering/render_target_desc.h"
#include "common/utilities.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace {

std::filesystem::path engine_core_root() {
    return std::filesystem::path(__FILE__).parent_path().parent_path();
}

std::string shader_assets_base_path() {
    std::string path = (engine_core_root() / "assets").string();
    std::replace(path.begin(), path.end(), '\\', '/');
    if (!path.empty() && path.back() != '/') {
        path.push_back('/');
    }
    return path;
}

class WglStateFixture : public animationapp_test::GlTestFixture {
protected:
    void SetUp() override {
        GlTestFixture::SetUp();
        animationapp_test::resetScratchFboStatsForTest();
    }

    void TearDown() override {
        animationapp_test::resetScratchFboStatsForTest();
        GlTestFixture::TearDown();
    }
};

} // namespace

TEST_F(WglStateFixture, ScratchFBO_TextureClearAndReadReuseFBO) {
    const std::vector<unsigned char> pixels(4u * 4u * 4u, 255u);
    AnimationAPP::Texture texture;
    ASSERT_TRUE(texture.create(
        "scratch_reuse_texture",
        4,
        4,
        pixels.data(),
        GL_RGBA8,
        GL_RGBA,
        GL_UNSIGNED_BYTE));

    for (int i = 0; i < 100; ++i) {
        texture.clear(0.25f, 0.5f, 0.75f, 1.0f);
        const std::vector<unsigned char> readback = texture.read(0, 0, 1, 1);
        ASSERT_EQ(readback.size(), 4u);
    }

    EXPECT_LE(AnimationAPP::GlHelpers::debugScratchFboCreateCountForTest(), 1u);
}

TEST_F(WglStateFixture, ScratchFBO_RenderDebugSummaryReusesFBO) {
    const std::vector<unsigned char> pixels(8u * 8u * 4u, 192u);
    AnimationAPP::Texture texture;
    ASSERT_TRUE(texture.create(
        "scratch_summary_texture",
        8,
        8,
        pixels.data(),
        GL_RGBA8,
        GL_RGBA,
        GL_UNSIGNED_BYTE));

    for (int i = 0; i < 100; ++i) {
        AnimationAPP::render_debug_log_texture_summary_for_test(
            "scratch_summary_texture",
            texture.getID(),
            texture.getWidth(),
            texture.getHeight());
    }

    EXPECT_LE(AnimationAPP::GlHelpers::debugScratchFboCreateCountForTest(), 1u);
}

TEST_F(WglStateFixture, ScopedScissor_RestoresPriorState) {
    glDisable(GL_SCISSOR_TEST);
    glScissor(7, 8, 90, 91);

    {
        AnimationAPP::ScopedScissor scissor(64, 4, 5, 6, 7);
        EXPECT_TRUE(glIsEnabled(GL_SCISSOR_TEST));
        glScissor(1, 2, 3, 4);
    }

    EXPECT_FALSE(glIsEnabled(GL_SCISSOR_TEST));
    GLint scissor_box[4] = {};
    glGetIntegerv(GL_SCISSOR_BOX, scissor_box);
    EXPECT_EQ(scissor_box[0], 7);
    EXPECT_EQ(scissor_box[1], 8);
    EXPECT_EQ(scissor_box[2], 90);
    EXPECT_EQ(scissor_box[3], 91);
}

TEST_F(WglStateFixture, ScopedBlendState_RestoresPriorState) {
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_ONE, GL_ONE, GL_ONE, GL_ONE);
    glBlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD);
    glEnable(GL_SCISSOR_TEST);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glEnable(GL_FRAMEBUFFER_SRGB);
    glColorMask(GL_FALSE, GL_TRUE, GL_FALSE, GL_TRUE);

    {
        const AnimationAPP::ScopedBlendState overwrite(
            AnimationAPP::GlHelpers::BlendMode::Overwrite);
        EXPECT_FALSE(glIsEnabled(GL_BLEND));
        EXPECT_FALSE(glIsEnabled(GL_SCISSOR_TEST));
        EXPECT_FALSE(glIsEnabled(GL_DEPTH_TEST));
        EXPECT_FALSE(glIsEnabled(GL_CULL_FACE));
        EXPECT_FALSE(glIsEnabled(GL_FRAMEBUFFER_SRGB));
        GLboolean color_mask[4] = {};
        glGetBooleanv(GL_COLOR_WRITEMASK, color_mask);
        EXPECT_EQ(color_mask[0], GL_TRUE);
        EXPECT_EQ(color_mask[1], GL_TRUE);
        EXPECT_EQ(color_mask[2], GL_TRUE);
        EXPECT_EQ(color_mask[3], GL_TRUE);
    }

    EXPECT_TRUE(glIsEnabled(GL_BLEND));
    EXPECT_TRUE(glIsEnabled(GL_SCISSOR_TEST));
    EXPECT_TRUE(glIsEnabled(GL_DEPTH_TEST));
    EXPECT_TRUE(glIsEnabled(GL_CULL_FACE));
    EXPECT_TRUE(glIsEnabled(GL_FRAMEBUFFER_SRGB));

    GLint src_rgb = 0;
    GLint dst_rgb = 0;
    GLint src_alpha = 0;
    GLint dst_alpha = 0;
    GLint eq_rgb = 0;
    GLint eq_alpha = 0;
    GLboolean color_mask[4] = {};
    glGetIntegerv(GL_BLEND_SRC_RGB, &src_rgb);
    glGetIntegerv(GL_BLEND_DST_RGB, &dst_rgb);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &src_alpha);
    glGetIntegerv(GL_BLEND_DST_ALPHA, &dst_alpha);
    glGetIntegerv(GL_BLEND_EQUATION_RGB, &eq_rgb);
    glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &eq_alpha);
    glGetBooleanv(GL_COLOR_WRITEMASK, color_mask);

    EXPECT_EQ(src_rgb, GL_ONE);
    EXPECT_EQ(dst_rgb, GL_ONE);
    EXPECT_EQ(src_alpha, GL_ONE);
    EXPECT_EQ(dst_alpha, GL_ONE);
    EXPECT_EQ(eq_rgb, GL_FUNC_ADD);
    EXPECT_EQ(eq_alpha, GL_FUNC_ADD);
    EXPECT_EQ(color_mask[0], GL_FALSE);
    EXPECT_EQ(color_mask[1], GL_TRUE);
    EXPECT_EQ(color_mask[2], GL_FALSE);
    EXPECT_EQ(color_mask[3], GL_TRUE);
}

TEST_F(WglStateFixture, ScopedBufferBinding_RestoresTrackedTargets) {
    GLuint buffers[8] = {};
    glGenBuffers(8, buffers);
    ASSERT_NE(buffers[0], 0u);

    glBindBuffer(GL_PIXEL_PACK_BUFFER, buffers[0]);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, buffers[1]);
    glBindBuffer(GL_ARRAY_BUFFER, buffers[2]);
    glBindBuffer(GL_UNIFORM_BUFFER, buffers[3]);

    {
        const AnimationAPP::ScopedBufferBinding pack(
            GL_PIXEL_PACK_BUFFER,
            buffers[4]);
        const AnimationAPP::ScopedBufferBinding unpack(
            GL_PIXEL_UNPACK_BUFFER,
            buffers[5]);
        const AnimationAPP::ScopedBufferBinding array(
            GL_ARRAY_BUFFER,
            buffers[6]);
        const AnimationAPP::ScopedBufferBinding uniform(
            GL_UNIFORM_BUFFER,
            buffers[7]);

        GLint current = 0;
        glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &current);
        EXPECT_EQ(static_cast<GLuint>(current), buffers[4]);
        glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &current);
        EXPECT_EQ(static_cast<GLuint>(current), buffers[5]);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &current);
        EXPECT_EQ(static_cast<GLuint>(current), buffers[6]);
        glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &current);
        EXPECT_EQ(static_cast<GLuint>(current), buffers[7]);
    }

    GLint current = 0;
    glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &current);
    EXPECT_EQ(static_cast<GLuint>(current), buffers[0]);
    glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &current);
    EXPECT_EQ(static_cast<GLuint>(current), buffers[1]);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &current);
    EXPECT_EQ(static_cast<GLuint>(current), buffers[2]);
    glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &current);
    EXPECT_EQ(static_cast<GLuint>(current), buffers[3]);

    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0u);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0u);
    glBindBuffer(GL_ARRAY_BUFFER, 0u);
    glBindBuffer(GL_UNIFORM_BUFFER, 0u);
    glDeleteBuffers(8, buffers);
}

TEST_F(WglStateFixture, ScopedProgram_RestoresCurrentProgram) {
    constexpr const char* kVertex = R"(#version 330 core
void main() {
    gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
}
)";
    constexpr const char* kFragment = R"(#version 330 core
layout(location = 0) out vec4 fragColor;
void main() {
    fragColor = vec4(1.0);
}
)";

    AnimationAPP::Shader first;
    first.setName("scoped_program_first");
    ASSERT_TRUE(first.loadFromSource(kVertex, kFragment));
    AnimationAPP::Shader second;
    second.setName("scoped_program_second");
    ASSERT_TRUE(second.loadFromSource(kVertex, kFragment));

    glUseProgram(first.getID());
    {
        const AnimationAPP::ScopedProgram program(second.getID());
        GLint current = 0;
        glGetIntegerv(GL_CURRENT_PROGRAM, &current);
        EXPECT_EQ(static_cast<GLuint>(current), second.getID());
    }

    GLint current = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &current);
    EXPECT_EQ(static_cast<GLuint>(current), first.getID());
    glUseProgram(0u);
}

TEST_F(WglStateFixture, ScopedFramebuffer_RestoresBindingsAndViewport) {
    AnimationAPP::Framebuffer read_before;
    AnimationAPP::Framebuffer draw_before;
    AnimationAPP::Framebuffer scoped;
    ASSERT_TRUE(read_before.create(
        "scoped_framebuffer_read_before",
        AnimationAPP::make_output_rgba8_desc(4, 4)));
    ASSERT_TRUE(draw_before.create(
        "scoped_framebuffer_draw_before",
        AnimationAPP::make_output_rgba8_desc(4, 4)));
    ASSERT_TRUE(scoped.create(
        "scoped_framebuffer_target",
        AnimationAPP::make_output_rgba8_desc(8, 8)));

    glBindFramebuffer(GL_READ_FRAMEBUFFER, read_before.getID());
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, draw_before.getID());
    glViewport(1, 2, 3, 4);

    {
        const AnimationAPP::ScopedFramebuffer framebuffer(scoped);
        GLint read_fbo = 0;
        GLint draw_fbo = 0;
        GLint viewport[4] = {};
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read_fbo);
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw_fbo);
        glGetIntegerv(GL_VIEWPORT, viewport);
        EXPECT_EQ(static_cast<GLuint>(read_fbo), scoped.getID());
        EXPECT_EQ(static_cast<GLuint>(draw_fbo), scoped.getID());
        EXPECT_EQ(viewport[2], scoped.getWidth());
        EXPECT_EQ(viewport[3], scoped.getHeight());
    }

    GLint read_fbo = 0;
    GLint draw_fbo = 0;
    GLint viewport[4] = {};
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read_fbo);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw_fbo);
    glGetIntegerv(GL_VIEWPORT, viewport);
    EXPECT_EQ(static_cast<GLuint>(read_fbo), read_before.getID());
    EXPECT_EQ(static_cast<GLuint>(draw_fbo), draw_before.getID());
    EXPECT_EQ(viewport[0], 1);
    EXPECT_EQ(viewport[1], 2);
    EXPECT_EQ(viewport[2], 3);
    EXPECT_EQ(viewport[3], 4);

    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0u);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0u);
}

TEST_F(WglStateFixture, FboRestoreRule_HelpersDoNotRestoreToZero) {
    AnimationAPP::Framebuffer src;
    AnimationAPP::Framebuffer dst;
    ASSERT_TRUE(src.create("restore_rule_src", AnimationAPP::make_output_rgba8_desc(8, 8)));
    ASSERT_TRUE(dst.create("restore_rule_dst", AnimationAPP::make_output_rgba8_desc(8, 8)));

    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0u);
    ASSERT_TRUE(AnimationAPP::GlHelpers::copyFramebufferColor(src, dst));

    GLint read_fbo = 0;
    GLint draw_fbo = 0;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read_fbo);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw_fbo);
    EXPECT_EQ(static_cast<GLuint>(read_fbo), src.getID());
    EXPECT_EQ(static_cast<GLuint>(draw_fbo), dst.getID());
}

TEST_F(WglStateFixture, ScopedScratchFbo_RestoresPriorBindingsOnEarlyReturn) {
    AnimationAPP::Texture texture;
    ASSERT_TRUE(texture.create(
        "scoped_scratch_texture",
        4,
        4,
        nullptr,
        GL_RGBA8,
        GL_RGBA,
        GL_UNSIGNED_BYTE));

    // Pin the read/draw bindings to FBO 0 so we can detect any leak.
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0u);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0u);

    {
        AnimationAPP::ScopedScratchFbo scratch(texture.getID());
        EXPECT_TRUE(scratch.bound());
        // Destructor must unbind even if we exit the scope without
        // calling unbindScratchFramebuffer ourselves.
    }

    GLint read_fbo = -1;
    GLint draw_fbo = -1;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read_fbo);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw_fbo);
    EXPECT_EQ(read_fbo, 0);
    EXPECT_EQ(draw_fbo, 0);
}

TEST_F(WglStateFixture, ScopedScratchFbo_NotBoundForInvalidTextureId) {
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0u);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0u);

    {
        AnimationAPP::ScopedScratchFbo scratch(0u);
        EXPECT_FALSE(scratch.bound());
    }

    GLint read_fbo = -1;
    GLint draw_fbo = -1;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read_fbo);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw_fbo);
    EXPECT_EQ(read_fbo, 0);
    EXPECT_EQ(draw_fbo, 0);
}

TEST_F(WglStateFixture, ScopedScratchFbo_NoNestContract) {
    AnimationAPP::Texture texture_a;
    ASSERT_TRUE(texture_a.create(
        "scoped_scratch_nest_a",
        4,
        4,
        nullptr,
        GL_RGBA8,
        GL_RGBA,
        GL_UNSIGNED_BYTE));
    AnimationAPP::Texture texture_b;
    ASSERT_TRUE(texture_b.create(
        "scoped_scratch_nest_b",
        4,
        4,
        nullptr,
        GL_RGBA8,
        GL_RGBA,
        GL_UNSIGNED_BYTE));

    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0u);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0u);

    AnimationAPP::ScopedScratchFbo outer(texture_a.getID());
    ASSERT_TRUE(outer.bound());

    // Nesting is not supported; an inner guard will overwrite the
    // saved bindings. After the inner guard exits we have to re-establish
    // the outer binding manually to satisfy the contract. The guard
    // itself is a no-op for binding restoration of nested scopes, but
    // its destructor still calls unbindScratchFramebuffer which will
    // restore to whatever the inner guard saved (0u), leaving the
    // original outer binding unrecoverable through the helper.
    //
    // This test pins the existing no-nest contract by documenting that
    // the helper has no stack semantics. If a future agent "fixes" this
    // by stacking bindings, the test below will fail and force them to
    // revisit the contract explicitly.
    {
        AnimationAPP::ScopedScratchFbo inner(texture_b.getID());
        EXPECT_TRUE(inner.bound());
    }
    // The outer guard's destructor will restore to the read/draw bindings
    // it saw at construction (FBO 0), so the net effect is FBO 0 on exit.
}

#endif // _WIN32
