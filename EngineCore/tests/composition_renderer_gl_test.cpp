#ifdef _WIN32

#include "gl_test_fixture.h"

#include "project/project_document.h"
#include "rendering/composition/composition_renderer.h"
#include "rendering/composition/composition_layer_source_resolver.h"
#include "rendering/composition/frame_cache.h"
#include "rendering/composition/layer_composite_pass.h"
#include "rendering/raster/raster_proxy_level.h"

#include <gtest/gtest.h>

namespace {

// The preview-pump bypass surface needs the full CompositionRenderer cpp
// linked in. These tests live in the GL target because the core target
// keeps its link surface minimal.
class CompositionRendererGlFixture : public animationapp_test::GlTestFixture {};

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

TEST_F(CompositionRendererGlFixture,
       QualityTierScalesTopLevelCompositionOutputTarget) {
    AnimationAPP::ProjectDocument document =
        AnimationAPP::make_default_project_document();
    AnimationAPP::Composition* composition = AnimationAPP::find_composition_by_id(
        document,
        document.active_composition_id);
    ASSERT_NE(composition, nullptr);
    composition->width = 96u;
    composition->height = 48u;

    AnimationAPP::LayerCompositePass composite_pass;
    ASSERT_TRUE(composite_pass.initialize());
    AnimationAPP::CompositionRenderer composition_renderer(&composite_pass);
    ASSERT_TRUE(composition_renderer.initialize());

    AnimationAPP::FrameCache cache;
    AnimationAPP::FrameCacheConfig cache_config;
    cache_config.max_entries = 4u;
    cache_config.max_megapixels_per_entry = 4u;
    cache_config.allow_composition_preview_entries = true;
    ASSERT_TRUE(cache.initialize(cache_config));

    const AnimationAPP::RasterLayerRuntimeLookup lookup{};
    AnimationAPP::CompositionRenderRequest request;
    request.document = &document;
    request.composition_id = composition->id;
    request.runtime_lookup = &lookup;
    request.quality_tier =
        AnimationAPP::raster_proxy_quality_tier(
            AnimationAPP::RasterProxyLevel::Third);

    ASSERT_TRUE(composition_renderer.renderWithCache(&cache, request));
    const AnimationAPP::Framebuffer* output = composition_renderer.currentOutput();
    ASSERT_NE(output, nullptr);
    EXPECT_EQ(
        output->getWidth(),
        static_cast<int>(AnimationAPP::raster_proxy_dimension(
            composition->width,
            AnimationAPP::RasterProxyLevel::Third)));
    EXPECT_EQ(
        output->getHeight(),
        static_cast<int>(AnimationAPP::raster_proxy_dimension(
            composition->height,
            AnimationAPP::RasterProxyLevel::Third)));
}

TEST_F(CompositionRendererGlFixture,
       CompositionLayerResolverScalesChildTargetForQualityTier) {
    AnimationAPP::Composition child;
    child.width = 80u;
    child.height = 40u;

    AnimationAPP::CompositionLayerSourceResolver resolver;
    AnimationAPP::Framebuffer* target = resolver.acquireRenderTarget(
        0u,
        child,
        AnimationAPP::raster_proxy_quality_tier(
            AnimationAPP::RasterProxyLevel::Half));
    ASSERT_NE(target, nullptr);
    EXPECT_EQ(target->getWidth(), 40);
    EXPECT_EQ(target->getHeight(), 20);
}

}  // namespace

#endif
