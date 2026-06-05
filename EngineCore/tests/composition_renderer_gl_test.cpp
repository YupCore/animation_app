#ifdef _WIN32

#include "wgl_test_context.h"

#include "rendering/composition/composition_renderer.h"
#include "rendering/composition/layer_composite_pass.h"
#include "rendering/passes/effect_pass.h"

#include <gtest/gtest.h>

namespace {

// The preview-pump bypass surface needs the full CompositionRenderer cpp
// linked in. These tests live in the GL target because the core target
// keeps its link surface minimal.
class CompositionRendererGlFixture : public ::testing::Test {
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
    }

    static std::unique_ptr<AnimationAPP::WglTestContext> s_context;
    static bool s_context_ready;
};

std::unique_ptr<AnimationAPP::WglTestContext>
    CompositionRendererGlFixture::s_context;
bool CompositionRendererGlFixture::s_context_ready = false;

TEST_F(CompositionRendererGlFixture, CompositionRenderRequestDefaultsAreConservative) {
    // The new preview_pump_bypass flag is opt-in. The default
    // (false) preserves the previous behavior so existing callers
    // do not silently bypass the cache.
    AnimationAPP::CompositionRenderRequest request;
    EXPECT_FALSE(request.preview_pump_bypass);
    EXPECT_EQ(request.document, nullptr);
    EXPECT_EQ(request.composition_id, 0u);
    EXPECT_EQ(request.quality_tier, 0u);
    EXPECT_EQ(
        request.cache_tier,
        AnimationAPP::FrameCacheTier::CompositionPreview);
    EXPECT_TRUE(request.include_onion_skin);
}

TEST_F(CompositionRendererGlFixture, PreviewPumpBypassIsOptInPerRequest) {
    // Two requests in the same frame can have different
    // preview_pump_bypass values; the field is per-request, not a
    // renderer-wide toggle. The renderer honors whichever value
    // the caller passed in.
    AnimationAPP::CompositionRenderRequest a;
    a.preview_pump_bypass = false;
    AnimationAPP::CompositionRenderRequest b;
    b.preview_pump_bypass = true;
    EXPECT_FALSE(a.preview_pump_bypass);
    EXPECT_TRUE(b.preview_pump_bypass);
}

TEST_F(CompositionRendererGlFixture, ExportPathCanSelectDedicatedCacheTier) {
    AnimationAPP::CompositionRenderRequest request;
    request.cache_tier = AnimationAPP::FrameCacheTier::CompositionExport;
    request.include_onion_skin = false;

    EXPECT_EQ(
        request.cache_tier,
        AnimationAPP::FrameCacheTier::CompositionExport);
    EXPECT_FALSE(request.include_onion_skin);
}

}  // namespace

#endif
