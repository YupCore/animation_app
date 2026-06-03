#ifdef _WIN32

#include "wgl_test_context.h"

#include "project/effect.h"
#include "rendering/gl/gl_helpers.h"
#include "rendering/passes/effect_pass.h"
#include "rendering/presentation/readback_buffer.h"
#include "rendering/render_target_desc.h"
#include "utils/utilities.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace {

std::filesystem::path engineCoreRoot() {
    return std::filesystem::path(__FILE__).parent_path().parent_path();
}

std::string shaderAssetsBasePath() {
    std::string path = (engineCoreRoot() / "assets").string();
    std::replace(path.begin(), path.end(), '\\', '/');
    if (!path.empty() && path.back() != '/') {
        path.push_back('/');
    }
    return path;
}

class WglEffectFixture : public ::testing::Test {
protected:
    static void SetUpTestSuite() {
        s_context = std::make_unique<AnimationAPP::WglTestContext>();
        s_context_ready = s_context->initialize();
    }

    static void TearDownTestSuite() {
        s_context.reset();
        s_context_ready = false;
    }

    void SetUp() override {
        if (!s_context_ready || !s_context || !s_context->makeCurrent()) {
            GTEST_SKIP() << "WGL test context unavailable";
        }
        AnimationAPP::Utilities::setBasePaths(shaderAssetsBasePath(), "");
        while (glGetError() != GL_NO_ERROR) {
        }
    }

    static std::unique_ptr<AnimationAPP::WglTestContext> s_context;
    static bool s_context_ready;
};

std::unique_ptr<AnimationAPP::WglTestContext> WglEffectFixture::s_context;
bool WglEffectFixture::s_context_ready = false;

struct ScopedEffectPass {
    ~ScopedEffectPass() {
        pass.shutdown();
    }

    AnimationAPP::EffectPass pass;
};

std::vector<unsigned char> read_single_pixel(
    const AnimationAPP::Framebuffer& framebuffer) {
    const AnimationAPP::Texture* texture = framebuffer.getColorTexture();
    if (!texture || !texture->isValid()) {
        return {};
    }
    return texture->read(0, 0, 1, 1);
}

std::vector<unsigned char> read_pixel_top_to_bottom(
    const AnimationAPP::Framebuffer& framebuffer,
    int x,
    int y) {
    if (!framebuffer.isValid() ||
        x < 0 || y < 0 ||
        x >= framebuffer.getWidth() ||
        y >= framebuffer.getHeight()) {
        return {};
    }

    std::vector<unsigned char> pixels(
        static_cast<std::size_t>(framebuffer.getWidth() * framebuffer.getHeight() * 4),
        0u);
    AnimationAPP::ReadbackBuffer scratch;
    if (!AnimationAPP::GlHelpers::readFramebufferRgba8TopToBottom(
            framebuffer,
            scratch,
            pixels.data(),
            framebuffer.getWidth() * 4)) {
        return {};
    }

    const std::size_t offset =
        static_cast<std::size_t>((y * framebuffer.getWidth() + x) * 4);
    return std::vector<unsigned char>(
        pixels.begin() + static_cast<std::ptrdiff_t>(offset),
        pixels.begin() + static_cast<std::ptrdiff_t>(offset + 4u));
}

bool clear_scissored_rect(
    const AnimationAPP::Framebuffer& framebuffer,
    int x,
    int y,
    int width,
    int height,
    float r,
    float g,
    float b,
    float a) {
    if (!framebuffer.isValid()) {
        return false;
    }
    AnimationAPP::GlHelpers::bindFramebuffer(framebuffer, true, GL_FRAMEBUFFER);
    AnimationAPP::GlHelpers::setScissorRect(x, y, width, height);
    AnimationAPP::GlHelpers::clearBoundBuffers(r, g, b, a, false);
    AnimationAPP::GlHelpers::disableScissor();
    AnimationAPP::GlHelpers::bindDefaultFramebuffer();
    return glGetError() == GL_NO_ERROR;
}

} // namespace

TEST_F(WglEffectFixture, EffectPass_PostConditionCheck) {
    AnimationAPP::Framebuffer src;
    AnimationAPP::Framebuffer dst;
    ASSERT_TRUE(src.create("effect_src", AnimationAPP::make_composition_output_desc(1, 1)));
    ASSERT_TRUE(dst.create("effect_dst", AnimationAPP::make_composition_output_desc(1, 1)));
    AnimationAPP::GlHelpers::clearFramebuffer(src, 0.8f, 0.4f, 0.2f, 0.6f);

    ScopedEffectPass pass;
    ASSERT_TRUE(pass.pass.initialize());

    AnimationAPP::Effect effect;
    effect.type = AnimationAPP::EffectType::kColorMultiply;
    effect.enabled = true;
    effect.param0 = 0.5f;
    effect.param1 = 0.25f;
    effect.param2 = 1.0f;
    effect.param3 = 0.5f;

    ASSERT_TRUE(pass.pass.applyColorMultiply(src, dst, effect, glm::mat4(1.0f)));
    const std::vector<unsigned char> pixel = read_single_pixel(dst);
    ASSERT_EQ(pixel.size(), 4u);
    EXPECT_NEAR(pixel[0], 102, 2);
    EXPECT_NEAR(pixel[1], 25, 2);
    EXPECT_NEAR(pixel[2], 51, 2);
    EXPECT_NEAR(pixel[3], 76, 2);
}

TEST_F(WglEffectFixture, DisabledEffectIsNoOp) {
    AnimationAPP::Framebuffer src;
    AnimationAPP::Framebuffer dst;
    ASSERT_TRUE(src.create("effect_noop_src", AnimationAPP::make_composition_output_desc(1, 1)));
    ASSERT_TRUE(dst.create("effect_noop_dst", AnimationAPP::make_composition_output_desc(1, 1)));
    AnimationAPP::GlHelpers::clearFramebuffer(src, 0.15f, 0.7f, 0.35f, 0.9f);

    ScopedEffectPass pass;
    ASSERT_TRUE(pass.pass.initialize());

    AnimationAPP::Effect effect;
    effect.type = AnimationAPP::EffectType::kColorMultiply;
    effect.enabled = false;
    effect.param0 = 0.0f;
    effect.param1 = 0.0f;
    effect.param2 = 0.0f;
    effect.param3 = 0.0f;

    ASSERT_TRUE(pass.pass.applyColorMultiply(src, dst, effect, glm::mat4(1.0f)));
    const std::vector<unsigned char> pixel = read_single_pixel(dst);
    ASSERT_EQ(pixel.size(), 4u);
    EXPECT_NEAR(pixel[0], 38, 2);
    EXPECT_NEAR(pixel[1], 179, 2);
    EXPECT_NEAR(pixel[2], 89, 2);
    EXPECT_NEAR(pixel[3], 230, 2);
}

TEST_F(WglEffectFixture, TwoEffectSequenceIsDeterministic) {
    AnimationAPP::Framebuffer src;
    AnimationAPP::Framebuffer a;
    AnimationAPP::Framebuffer b;
    ASSERT_TRUE(src.create("effect_det_src", AnimationAPP::make_composition_output_desc(1, 1)));
    ASSERT_TRUE(a.create("effect_det_a", AnimationAPP::make_composition_output_desc(1, 1)));
    ASSERT_TRUE(b.create("effect_det_b", AnimationAPP::make_composition_output_desc(1, 1)));
    AnimationAPP::GlHelpers::clearFramebuffer(src, 0.7f, 0.5f, 0.3f, 1.0f);

    ScopedEffectPass pass;
    ASSERT_TRUE(pass.pass.initialize());

    AnimationAPP::Effect effect_one;
    effect_one.type = AnimationAPP::EffectType::kColorMultiply;
    effect_one.param0 = 0.25f;
    effect_one.param1 = 0.5f;
    effect_one.param2 = 0.75f;
    effect_one.param3 = 1.0f;

    AnimationAPP::Effect effect_two;
    effect_two.type = AnimationAPP::EffectType::kColorMultiply;
    effect_two.param0 = 1.0f;
    effect_two.param1 = 0.5f;
    effect_two.param2 = 0.5f;
    effect_two.param3 = 1.0f;

    ASSERT_TRUE(pass.pass.applyColorMultiply(src, a, effect_one, glm::mat4(1.0f)));
    ASSERT_TRUE(pass.pass.applyColorMultiply(a, b, effect_two, glm::mat4(1.0f)));
    const std::vector<unsigned char> first = read_single_pixel(b);
    ASSERT_EQ(first.size(), 4u);

    ASSERT_TRUE(pass.pass.applyColorMultiply(src, a, effect_one, glm::mat4(1.0f)));
    ASSERT_TRUE(pass.pass.applyColorMultiply(a, b, effect_two, glm::mat4(1.0f)));
    const std::vector<unsigned char> second = read_single_pixel(b);
    ASSERT_EQ(second.size(), 4u);
    EXPECT_EQ(first, second);
}

TEST_F(WglEffectFixture, FastBlurSoftensImpulse) {
    AnimationAPP::Framebuffer src;
    AnimationAPP::Framebuffer dst;
    AnimationAPP::Framebuffer scratch;
    ASSERT_TRUE(src.create("effect_blur_src", AnimationAPP::make_composition_output_desc(7, 7)));
    ASSERT_TRUE(dst.create("effect_blur_dst", AnimationAPP::make_composition_output_desc(7, 7)));
    ASSERT_TRUE(scratch.create("effect_blur_scratch", AnimationAPP::make_composition_output_desc(7, 7)));
    AnimationAPP::GlHelpers::clearFramebuffer(src, 0.0f, 0.0f, 0.0f, 0.0f);
    ASSERT_TRUE(clear_scissored_rect(src, 3, 3, 1, 1, 1.0f, 1.0f, 1.0f, 1.0f));

    ScopedEffectPass pass;
    ASSERT_TRUE(pass.pass.initialize());

    AnimationAPP::Effect effect;
    effect.type = AnimationAPP::EffectType::kFastBlur;
    effect.enabled = true;
    effect.param0 = 2.0f;
    effect.param1 = 2.0f;
    effect.param2 = 1.0f;
    effect.param3 = 1.0f;

    ASSERT_TRUE(pass.pass.applyFastBlur(src, dst, scratch, effect, glm::mat4(1.0f)));
    const std::vector<unsigned char> center =
        read_pixel_top_to_bottom(dst, 3, 3);
    const std::vector<unsigned char> neighbor =
        read_pixel_top_to_bottom(dst, 4, 3);
    ASSERT_EQ(center.size(), 4u);
    ASSERT_EQ(neighbor.size(), 4u);
    EXPECT_GT(center[0], neighbor[0]);
    EXPECT_LT(center[0], 255u);
    EXPECT_GT(neighbor[0], 0u);
    EXPECT_GT(neighbor[3], 0u);
}

TEST_F(WglEffectFixture, FastBlurRepeatEdgePixelsKeepsBordersBrighter) {
    AnimationAPP::Framebuffer src;
    AnimationAPP::Framebuffer dst_repeat;
    AnimationAPP::Framebuffer dst_zero;
    AnimationAPP::Framebuffer scratch;
    ASSERT_TRUE(src.create("effect_blur_edge_src", AnimationAPP::make_composition_output_desc(5, 1)));
    ASSERT_TRUE(dst_repeat.create("effect_blur_edge_repeat", AnimationAPP::make_composition_output_desc(5, 1)));
    ASSERT_TRUE(dst_zero.create("effect_blur_edge_zero", AnimationAPP::make_composition_output_desc(5, 1)));
    ASSERT_TRUE(scratch.create("effect_blur_edge_scratch", AnimationAPP::make_composition_output_desc(5, 1)));
    AnimationAPP::GlHelpers::clearFramebuffer(src, 1.0f, 1.0f, 1.0f, 1.0f);

    ScopedEffectPass pass;
    ASSERT_TRUE(pass.pass.initialize());

    AnimationAPP::Effect repeat_edge = {};
    repeat_edge.type = AnimationAPP::EffectType::kFastBlur;
    repeat_edge.param0 = 2.0f;
    repeat_edge.param1 = 2.0f;
    repeat_edge.param2 = 1.0f;
    repeat_edge.param3 = 1.0f;
    ASSERT_TRUE(pass.pass.applyFastBlur(
        src,
        dst_repeat,
        scratch,
        repeat_edge,
        glm::mat4(1.0f)));

    AnimationAPP::Effect zero_outside = repeat_edge;
    zero_outside.param2 = 0.0f;
    ASSERT_TRUE(pass.pass.applyFastBlur(
        src,
        dst_zero,
        scratch,
        zero_outside,
        glm::mat4(1.0f)));

    const std::vector<unsigned char> repeat_border =
        read_pixel_top_to_bottom(dst_repeat, 0, 0);
    const std::vector<unsigned char> zero_border =
        read_pixel_top_to_bottom(dst_zero, 0, 0);
    ASSERT_EQ(repeat_border.size(), 4u);
    ASSERT_EQ(zero_border.size(), 4u);
    EXPECT_GT(repeat_border[0], zero_border[0]);
    EXPECT_GT(repeat_border[3], zero_border[3]);
}

#endif
