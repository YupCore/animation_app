#ifdef _WIN32

#include "gl_test_fixture.h"

#include "project/project_document.h"
#include "rendering/raster/raster_layer_runtime.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <utility>
#include <vector>

namespace {

struct RasterRuntimeDocument {
    AnimationAPP::ProjectDocument document;
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
};

RasterRuntimeDocument make_raster_runtime_document(
    std::vector<AnimationAPP::ExposureSpan> exposures) {
    RasterRuntimeDocument result;
    result.document = AnimationAPP::make_default_project_document();
    AnimationAPP::Composition* composition = AnimationAPP::find_composition_by_id(
        result.document,
        result.document.active_composition_id);
    EXPECT_NE(composition, nullptr);
    if (!composition) {
        return result;
    }
    EXPECT_NE(AnimationAPP::create_raster_layer(
                  result.document,
                  composition->id,
                  AnimationAPP::ExposureCreationMode::HoldUntilNext),
              nullptr);
    composition = AnimationAPP::find_composition_by_id(
        result.document,
        result.document.active_composition_id);
    EXPECT_NE(composition, nullptr);
    if (!composition) {
        return result;
    }
    AnimationAPP::Layer* layer =
        AnimationAPP::find_layer_by_id(*composition, composition->active_layer_id);
    EXPECT_NE(layer, nullptr);
    AnimationAPP::RasterLayer* raster =
        layer ? AnimationAPP::raster_content(*layer) : nullptr;
    if (!layer || !raster) {
        return result;
    }

    composition->duration_frames = 12u;
    composition->active_frame.frame_index = 0;
    layer->frame_range.start_frame = 0;
    layer->frame_range.end_frame_exclusive = 12;

    raster->width = 16u;
    raster->height = 16u;
    raster->exposures = std::move(exposures);

    result.composition_id = composition->id;
    result.layer_id = layer->id;
    return result;
}

class RasterLayerRuntimeGlFixture : public animationapp_test::GlTestFixture {};

} // namespace

TEST_F(RasterLayerRuntimeGlFixture, ContextRestoreRecreatesDrawingRuntime) {
    RasterRuntimeDocument fixture = make_raster_runtime_document({
        {0, 2, 11u},
    });

    AnimationAPP::RasterLayerRuntimeTable runtimes;
    ASSERT_TRUE(runtimes.rebuild(fixture.document));

    const AnimationAPP::RasterLayerRuntimeKey key{
        fixture.composition_id,
        fixture.layer_id,
        11u,
    };
    ASSERT_TRUE(runtimes.ensureDrawingRuntime(key, 16u, 16u));
    AnimationAPP::RasterLayerRuntimeState* runtime = runtimes.find(key);
    ASSERT_NE(runtime, nullptr);
    ASSERT_NE(runtime->tiled_runtime, nullptr);
    ASSERT_TRUE(runtime->tiled_runtime->isInitialized());
    EXPECT_EQ(runtime->paint_workspace, nullptr);

    ASSERT_TRUE(runtimes.acquireEditWorkspace(
        key,
        16u,
        16u,
        nullptr));
    ASSERT_NE(runtime->paint_workspace, nullptr);
    ASSERT_TRUE(runtime->paint_workspace->isValid());

    runtimes.backupAndReleaseGpuResourcesForPlatformBackup();
    runtimes.recreateGpuResourcesForContextRestore();

    runtime = runtimes.find(key);
    ASSERT_NE(runtime, nullptr);
    ASSERT_NE(runtime->paint_workspace, nullptr);
    EXPECT_TRUE(runtime->paint_workspace->isValid());
    ASSERT_TRUE(runtimes.releaseEditWorkspace(11u));
    EXPECT_EQ(runtime->paint_workspace, nullptr);
}

#endif
