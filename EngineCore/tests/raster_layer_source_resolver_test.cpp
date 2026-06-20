#include "rendering/raster/raster_layer_source_resolver.h"
#include "rendering/composition/layer_composite_pass.h"
#include "rendering/raster/paint_layer_runtime.h"
#include "rendering/raster/tiled_raster_runtime.h"
#include "gl_test_fixture.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <utility>

namespace {

class RasterLayerSourceResolverFixture : public animationapp_test::GlTestFixture {};

AnimationAPP::Layer makeRasterLayer(
    std::uint32_t layer_id,
    std::uint32_t width,
    std::uint32_t height,
    AnimationAPP::DrawingId drawing_id) {
  AnimationAPP::Layer layer;
  layer.id = layer_id;
  layer.kind = AnimationAPP::LayerKind::Raster;
  layer.visible = true;
  layer.opacity = 0.75f;
  layer.content.raster.width = width;
  layer.content.raster.height = height;
  layer.content.raster.exposures.push_back(
      AnimationAPP::ExposureSpan{0, 1, drawing_id});
  return layer;
}

TEST_F(RasterLayerSourceResolverFixture,
       ResolveLayerReturnsRuntimeBackedRasterSource) {
  constexpr AnimationAPP::DrawingId kDrawingId = 99u;

  AnimationAPP::Composition composition;
  composition.id = 7u;
  composition.width = 128u;
  composition.height = 64u;
  composition.layers.push_back(makeRasterLayer(11u, 128u, 64u, kDrawingId));

  AnimationAPP::RasterLayerRuntimeState runtime_state;
  runtime_state.drawing_id = kDrawingId;
  runtime_state.width = 128u;
  runtime_state.height = 64u;
  runtime_state.paint_workspace =
      std::make_unique<AnimationAPP::PaintLayerRuntime>();
  ASSERT_TRUE(runtime_state.paint_workspace->initialize(128, 64));

  std::vector<AnimationAPP::RasterLayerBinding> bindings = {
      AnimationAPP::RasterLayerBinding{
          composition.id,
          composition.layers[0].id,
          kDrawingId,
          0u,
      },
  };
  std::vector<AnimationAPP::RasterLayerRuntimeState> runtime_states;
  runtime_states.push_back(std::move(runtime_state));
  const AnimationAPP::RasterLayerRuntimeLookup lookup{
      &bindings,
      &runtime_states,
  };

  AnimationAPP::RasterLayerSourceResolver resolver(nullptr);
  AnimationAPP::RasterLayerSourceResult source;
  ASSERT_TRUE(resolver.resolveLayer(
      composition,
      composition.layers[0],
      lookup,
      AnimationAPP::FrameTime{0},
      &source));

  ASSERT_NE(source.layer, nullptr);
  EXPECT_EQ(source.layer->id, composition.layers[0].id);
  ASSERT_NE(source.runtime_state, nullptr);
  EXPECT_EQ(source.runtime_state->drawing_id, kDrawingId);
  EXPECT_EQ(source.identity.composition_id, composition.id);
  EXPECT_EQ(source.identity.layer_id, composition.layers[0].id);
  EXPECT_EQ(source.identity.drawing_id, kDrawingId);
  EXPECT_EQ(
      AnimationAPP::resolved_geometry_full_width(
          source.render_transform.source_geometry),
      128u);
  EXPECT_EQ(
      AnimationAPP::resolved_geometry_full_height(
          source.render_transform.source_geometry),
      64u);
}

TEST_F(RasterLayerSourceResolverFixture,
       ResolveCurrentFramebufferReturnsWorkspaceFramebuffer) {
  constexpr AnimationAPP::DrawingId kDrawingId = 120u;

  AnimationAPP::Composition composition;
  composition.id = 9u;
  composition.width = 128u;
  composition.height = 64u;
  composition.layers.push_back(makeRasterLayer(31u, 128u, 64u, kDrawingId));

  AnimationAPP::RasterLayerRuntimeState runtime_state;
  runtime_state.drawing_id = kDrawingId;
  runtime_state.width = 128u;
  runtime_state.height = 64u;
  runtime_state.paint_workspace =
      std::make_unique<AnimationAPP::PaintLayerRuntime>();
  ASSERT_TRUE(runtime_state.paint_workspace->initialize(128, 64));

  std::vector<AnimationAPP::RasterLayerBinding> bindings = {
      AnimationAPP::RasterLayerBinding{
          composition.id,
          composition.layers[0].id,
          kDrawingId,
          0u,
      },
  };
  std::vector<AnimationAPP::RasterLayerRuntimeState> runtime_states;
  runtime_states.push_back(std::move(runtime_state));
  const AnimationAPP::RasterLayerRuntimeLookup lookup{
      &bindings,
      &runtime_states,
  };

  AnimationAPP::RasterLayerSourceResolver resolver(nullptr);
  AnimationAPP::RasterLayerSourceResult source;
  ASSERT_TRUE(resolver.resolveLayer(
      composition,
      composition.layers[0],
      lookup,
      AnimationAPP::FrameTime{0},
      &source));

  const AnimationAPP::Framebuffer* framebuffer = nullptr;
  ASSERT_TRUE(
      resolver.resolveCurrentFramebuffer(0u, source, 0u, false, &framebuffer));
  ASSERT_NE(framebuffer, nullptr);
  EXPECT_TRUE(framebuffer->isValid());
  EXPECT_EQ(framebuffer->getWidth(), 128);
  EXPECT_EQ(framebuffer->getHeight(), 64);
}

TEST_F(RasterLayerSourceResolverFixture,
       ResolveDrawingFramebufferReturnsNullWhenRuntimeIsMissing) {
  const AnimationAPP::RasterLayerRuntimeLookup lookup{};
  AnimationAPP::RasterLayerSourceResolver resolver(nullptr);

  const AnimationAPP::Framebuffer* framebuffer = nullptr;
  ASSERT_TRUE(resolver.resolveDrawingFramebuffer(
      0u,
      lookup,
      5u,
      6u,
      7u,
      0u,
      false,
      &framebuffer));
  EXPECT_EQ(framebuffer, nullptr);
}

TEST_F(RasterLayerSourceResolverFixture,
       ResolveLayerReturnsEmptyWhenFrameIsOutsideLayerRange) {
  constexpr AnimationAPP::DrawingId kDrawingId = 101u;

  AnimationAPP::Composition composition;
  composition.id = 8u;
  composition.width = 64u;
  composition.height = 64u;
  composition.layers.push_back(makeRasterLayer(21u, 64u, 64u, kDrawingId));
  composition.layers[0].frame_range.start_frame = 10;
  composition.layers[0].frame_range.end_frame_exclusive = 20;

  const AnimationAPP::RasterLayerRuntimeLookup lookup{};
  AnimationAPP::RasterLayerSourceResolver resolver(nullptr);
  AnimationAPP::RasterLayerSourceResult source;
  ASSERT_TRUE(resolver.resolveLayer(
      composition,
      composition.layers[0],
      lookup,
      AnimationAPP::FrameTime{3},
      &source));

  EXPECT_EQ(source.layer, nullptr);
  EXPECT_EQ(source.runtime_state, nullptr);
}

TEST_F(RasterLayerSourceResolverFixture,
       ResolveCurrentFramebufferAssemblesTiledRuntimeSource) {
  constexpr AnimationAPP::DrawingId kDrawingId = 333u;

  AnimationAPP::Composition composition;
  composition.id = 12u;
  composition.width = 64u;
  composition.height = 64u;
  composition.layers.push_back(makeRasterLayer(44u, 64u, 64u, kDrawingId));

  AnimationAPP::RasterLayerRuntimeState runtime_state;
  runtime_state.drawing_id = kDrawingId;
  runtime_state.width = 64u;
  runtime_state.height = 64u;
  runtime_state.tiled_runtime =
      std::make_unique<AnimationAPP::TiledRasterRuntime>();
  ASSERT_TRUE(runtime_state.tiled_runtime->initialize(64, 64));
  ASSERT_TRUE(animationapp_test::solidTileRestore(
      *runtime_state.tiled_runtime, {0, 0}, 255u, 0u, 0u, 255u));

  std::vector<AnimationAPP::RasterLayerBinding> bindings = {
      AnimationAPP::RasterLayerBinding{
          composition.id,
          composition.layers[0].id,
          kDrawingId,
          0u,
      },
  };
  std::vector<AnimationAPP::RasterLayerRuntimeState> runtime_states;
  runtime_states.push_back(std::move(runtime_state));
  const AnimationAPP::RasterLayerRuntimeLookup lookup{
      &bindings,
      &runtime_states,
  };

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());
  AnimationAPP::RasterLayerSourceResolver resolver(&composite_pass);
  AnimationAPP::RasterLayerSourceResult source;
  ASSERT_TRUE(resolver.resolveLayer(
      composition,
      composition.layers[0],
      lookup,
      AnimationAPP::FrameTime{0},
      &source));

  const AnimationAPP::Framebuffer* framebuffer = nullptr;
  ASSERT_TRUE(
      resolver.resolveCurrentFramebuffer(0u, source, 0u, false, &framebuffer));
  ASSERT_NE(framebuffer, nullptr);
  EXPECT_TRUE(framebuffer->isValid());
  EXPECT_EQ(framebuffer->getWidth(), 64);
  EXPECT_EQ(framebuffer->getHeight(), 64);
}

TEST_F(RasterLayerSourceResolverFixture,
       ResolveCurrentFramebufferUsesProxyRuntimeForReducedQualityTier) {
  constexpr AnimationAPP::DrawingId kDrawingId = 444u;

  AnimationAPP::Composition composition;
  composition.id = 13u;
  composition.width = 64u;
  composition.height = 64u;
  composition.layers.push_back(makeRasterLayer(45u, 64u, 64u, kDrawingId));

  AnimationAPP::RasterLayerRuntimeState runtime_state;
  runtime_state.drawing_id = kDrawingId;
  runtime_state.width = 64u;
  runtime_state.height = 64u;
  runtime_state.tiled_runtime =
      std::make_unique<AnimationAPP::TiledRasterRuntime>();
  ASSERT_TRUE(runtime_state.tiled_runtime->initialize(64, 64));
  ASSERT_TRUE(animationapp_test::solidTileRestore(
      *runtime_state.tiled_runtime, {0, 0}, 255u, 0u, 0u, 255u));

  runtime_state.proxy_runtimes[0] =
      std::make_unique<AnimationAPP::TiledRasterRuntime>();
  ASSERT_TRUE(runtime_state.proxy_runtimes[0]->initialize(32, 32));
  ASSERT_TRUE(animationapp_test::solidTileRestore(
      *runtime_state.proxy_runtimes[0], {0, 0}, 0u, 255u, 0u, 255u));
  runtime_state.proxy_source_revisions[0] = 1u;

  std::vector<AnimationAPP::RasterLayerBinding> bindings = {
      AnimationAPP::RasterLayerBinding{
          composition.id,
          composition.layers[0].id,
          kDrawingId,
          0u,
      },
  };
  std::vector<AnimationAPP::RasterLayerRuntimeState> runtime_states;
  runtime_states.push_back(std::move(runtime_state));
  const AnimationAPP::RasterLayerRuntimeLookup lookup{
      &bindings,
      &runtime_states,
  };

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());
  AnimationAPP::RasterLayerSourceResolver resolver(&composite_pass);
  AnimationAPP::RasterLayerSourceResult source;
  ASSERT_TRUE(resolver.resolveLayer(
      composition,
      composition.layers[0],
      lookup,
      AnimationAPP::FrameTime{0},
      &source));

  const AnimationAPP::Framebuffer* framebuffer = nullptr;
  ASSERT_TRUE(
      resolver.resolveCurrentFramebuffer(0u, source, 1u, false, &framebuffer));
  ASSERT_NE(framebuffer, nullptr);
  EXPECT_TRUE(framebuffer->isValid());
  EXPECT_EQ(framebuffer->getWidth(), 32);
  EXPECT_EQ(framebuffer->getHeight(), 32);
}

}  // namespace
