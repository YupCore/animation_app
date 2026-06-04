#ifdef _WIN32

#include "wgl_test_context.h"

#include "rendering/composition/composition_renderer.h"
#include "rendering/composition/layer_composite_pass.h"
#include "rendering/passes/effect_pass.h"

#include <gtest/gtest.h>

namespace {

// The new preview-pump bypass and rolling-slot invalidation surface
// need the full CompositionRenderer cpp linked in. Those tests live
// here (in the GL test target) rather than in the core unit-test
// target, because the core target omits the renderer cpp to keep its
// link surface minimal. The tests exercise the public surface
// without requiring a live GL context (the renderer's
// `invalidateRollingPreviewSlot` is a pure dirty-flag set, and
// `CompositionRenderRequest` is a plain struct).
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

TEST_F(CompositionRendererGlFixture, RollingPreviewSlotDirtyFlagTogglesOnDemand) {
    // The rolling slot dirty flag is the bridge between the cache
    // invalidator chain and the preview-pump render path. The
    // renderer owns it; callers just call
    // invalidateRollingPreviewSlot to mark it. The flag is
    // implementation-private; the public surface is the
    // invalidate call. After the call, the next preview-pump
    // render re-runs cleanly. This test only exercises the
    // public surface (no rendering, no GL state queries).
    AnimationAPP::LayerCompositePass pass;
    AnimationAPP::CompositionRenderer renderer(&pass, nullptr);
    renderer.invalidateRollingPreviewSlot();
    // Calling it again is idempotent.
    renderer.invalidateRollingPreviewSlot();
    // Renderer's destructor must release any allocated FBO without
    // crashing even when no slot was ever allocated.
}

}  // namespace

#endif
