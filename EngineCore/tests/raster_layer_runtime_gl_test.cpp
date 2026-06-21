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

TEST_F(RasterLayerRuntimeGlFixture, ResidencyBudgetEvictsInactiveFullResAndProxyRuntime) {
    RasterRuntimeDocument fixture = make_raster_runtime_document({
        {0, 2, 11u},
        {2, 4, 12u},
    });

    AnimationAPP::RasterLayerRuntimeTable runtimes;
    ASSERT_TRUE(runtimes.rebuild(fixture.document));

    const AnimationAPP::RasterLayerRuntimeKey key_a{
        fixture.composition_id,
        fixture.layer_id,
        11u,
    };
    const AnimationAPP::RasterLayerRuntimeKey key_b{
        fixture.composition_id,
        fixture.layer_id,
        12u,
    };
    ASSERT_TRUE(runtimes.ensureDrawingRuntime(key_a, 16u, 16u));
    ASSERT_TRUE(runtimes.ensureDrawingRuntime(key_b, 16u, 16u));

    AnimationAPP::RasterLayerRuntimeState* runtime_a = runtimes.find(key_a);
    AnimationAPP::RasterLayerRuntimeState* runtime_b = runtimes.find(key_b);
    ASSERT_NE(runtime_a, nullptr);
    ASSERT_NE(runtime_b, nullptr);
    ASSERT_NE(runtime_a->tiled_runtime, nullptr);
    ASSERT_NE(runtime_b->tiled_runtime, nullptr);
    runtime_a->has_cold_store_backing = true;
    runtime_b->has_cold_store_backing = true;
    ASSERT_NE(runtime_a->tiled_runtime->ensureTile({0, 0}), nullptr);
    ASSERT_NE(runtime_b->tiled_runtime->ensureTile({0, 0}), nullptr);

    auto proxy = std::make_unique<AnimationAPP::TiledRasterRuntime>();
    ASSERT_TRUE(proxy->initialize(8, 8));
    ASSERT_NE(proxy->ensureTile({0, 0}), nullptr);
    runtime_a->proxy_runtimes[0] = std::move(proxy);

    const AnimationAPP::RasterRuntimeResidencyStats before =
        runtimes.residencyStats();
    EXPECT_EQ(before.resident_full_res_tiles, 2u);
    EXPECT_EQ(before.resident_proxy_tiles, 1u);
    EXPECT_GT(before.resident_full_res_bytes, 0u);
    EXPECT_GT(before.resident_proxy_bytes, 0u);

    AnimationAPP::RasterRuntimeResidencyBudget budget =
        runtimes.residencyBudget();
    budget.max_full_res_bytes =
        runtime_b->tiled_runtime->approximateResidentBytes();
    budget.max_proxy_bytes = 1u;
    runtimes.setResidencyBudget(budget);

    ASSERT_TRUE(runtimes.enforceResidencyBudget(12u));

    const AnimationAPP::RasterRuntimeResidencyStats after =
        runtimes.residencyStats();
    EXPECT_EQ(after.resident_full_res_tiles, 1u);
    EXPECT_EQ(after.resident_proxy_tiles, 0u);
    EXPECT_LT(after.resident_full_res_bytes, before.resident_full_res_bytes);
    EXPECT_LT(after.resident_proxy_bytes, before.resident_proxy_bytes);
    EXPECT_EQ(runtime_a->tiled_runtime->tileCount(), 0u);
    EXPECT_EQ(runtime_a->proxy_runtimes[0], nullptr);
    EXPECT_EQ(runtime_b->tiled_runtime->tileCount(), 1u);
}

#endif
