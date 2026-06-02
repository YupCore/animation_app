#ifdef _WIN32

#include "wgl_test_context.h"

#include "project/effect.h"
#include "rendering/passes/effect_pass.h"
#include "rendering/render_target_desc.h"
#include "rendering/gl/gl_helpers.h"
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

#endif

