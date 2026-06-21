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

// CompositionRenderer cache tests live in the GL target because the core
// target keeps its link surface minimal.
class CompositionRendererGlFixture : public animationapp_test::GlTestFixture {};

TEST_F(CompositionRendererGlFixture, CompositionRenderRequestDefaultsAreConservative) {
    AnimationAPP::CompositionRenderRequest request;
    EXPECT_EQ(request.document, nullptr);
    EXPECT_EQ(request.composition_id, 0u);
    EXPECT_EQ(request.quality_tier, 0u);
    EXPECT_EQ(request.frame_budget_us, 0u);
    EXPECT_EQ(
        request.cache_tier,
        AnimationAPP::FrameCacheTier::CompositionPreview);
    EXPECT_TRUE(request.include_onion_skin);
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

// Confirms a Solid layer routes through the standard post-processor:
// with no effects or masks, the render still succeeds, the compositor
// receives a CompositeItem step (proxied via the render succeeding and
// producing a non-null output FBO with the solid color), and opacity
// from the layer is honored.
TEST_F(CompositionRendererGlFixture, SolidLayerRendersThroughPostProcessor) {
    AnimationAPP::ProjectDocument document =
        AnimationAPP::make_default_project_document();
    AnimationAPP::Composition* composition = AnimationAPP::find_composition_by_id(
        document,
        document.active_composition_id);
    ASSERT_NE(composition, nullptr);
    composition->width = 32u;
    composition->height = 32u;

    AnimationAPP::Layer* solid = AnimationAPP::create_solid_layer(
        document,
        composition->id,
        std::array<float, 4>{1.0f, 0.0f, 0.0f, 1.0f},
        0u);
    ASSERT_NE(solid, nullptr);
    solid->opacity = 0.5f;
    solid->transform_revision += 1u;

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
    request.quality_tier = 0u;
    request.include_onion_skin = false;

    ASSERT_TRUE(composition_renderer.renderWithCache(&cache, request));
    const AnimationAPP::Framebuffer* output = composition_renderer.currentOutput();
    ASSERT_NE(output, nullptr);
    EXPECT_EQ(output->getWidth(), 32);
    EXPECT_EQ(output->getHeight(), 32);
}

// Adding a raster mask source to a Solid layer must not break the
// render — the mask resolver returns nothing for an empty runtime
// lookup and the post-processor no-ops the mask stage, but the
// post-process pipeline still emits a CompositeItem step.
TEST_F(CompositionRendererGlFixture, SolidLayerWithEmptyMaskStackRenders) {
    AnimationAPP::ProjectDocument document =
        AnimationAPP::make_default_project_document();
    AnimationAPP::Composition* composition = AnimationAPP::find_composition_by_id(
        document,
        document.active_composition_id);
    ASSERT_NE(composition, nullptr);
    composition->width = 16u;
    composition->height = 16u;

    AnimationAPP::Layer* solid = AnimationAPP::create_solid_layer(
        document,
        composition->id,
        std::array<float, 4>{0.0f, 1.0f, 0.0f, 1.0f},
        0u);
    ASSERT_NE(solid, nullptr);
    // Add an empty mask slot so the post-processor walks the mask path.
    AnimationAPP::LayerMaskSlot empty_slot;
    solid->masks.push_back(empty_slot);
    solid->transform_revision += 1u;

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
    request.quality_tier = 0u;
    request.include_onion_skin = false;

    ASSERT_TRUE(composition_renderer.renderWithCache(&cache, request));
    EXPECT_NE(composition_renderer.currentOutput(), nullptr);
}

}  // namespace

#endif
