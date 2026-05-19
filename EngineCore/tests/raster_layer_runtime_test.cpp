#ifdef _WIN32

#include "wgl_test_context.h"

#include "project/project_document.h"
#include "rendering/raster_layer_runtime.h"
#include "utils/utilities.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace {

struct RasterRuntimeDocument {
    AnimationAPP::ProjectDocument document;
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
};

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
    if (!layer || layer->raster_layer_index >= composition->raster_layers.size()) {
        return result;
    }

    composition->duration_frames = 12u;
    composition->active_frame.frame_index = 0;
    layer->frame_range.start_frame = 0;
    layer->frame_range.end_frame_exclusive = 12;

    AnimationAPP::RasterLayer& raster =
        composition->raster_layers[layer->raster_layer_index];
    raster.width = 16u;
    raster.height = 16u;
    raster.exposures = std::move(exposures);

    result.composition_id = composition->id;
    result.layer_id = layer->id;
    return result;
}

class RasterLayerRuntimeGlFixture : public ::testing::Test {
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
        AnimationAPP::Utilities::setBasePaths(shader_assets_base_path(), "");
    }

    static std::unique_ptr<AnimationAPP::WglTestContext> s_context;
    static bool s_context_ready;
};

std::unique_ptr<AnimationAPP::WglTestContext> RasterLayerRuntimeGlFixture::s_context;
bool RasterLayerRuntimeGlFixture::s_context_ready = false;

} // namespace

TEST(RasterLayerRuntimeTest, LinkedExposureSpansCreateOneRuntimeBinding) {
    RasterRuntimeDocument fixture = make_raster_runtime_document({
        {0, 2, 7u},
        {2, 2, 7u},
    });

    EXPECT_EQ(AnimationAPP::count_raster_runtime_entries(fixture.document), 1u);

    AnimationAPP::RasterLayerRuntimeTable runtimes;
    ASSERT_TRUE(runtimes.rebuild(fixture.document));
    EXPECT_EQ(runtimes.bindingCount(), 1u);
    EXPECT_EQ(runtimes.stateCount(), 1u);

    const AnimationAPP::RasterLayerRuntimeLookup lookup = runtimes.lookup();
    EXPECT_NE(lookup.find(fixture.composition_id, fixture.layer_id, 7u), nullptr);
}

TEST(RasterLayerRuntimeTest, IndependentDrawingsCreateSeparateRuntimeBindings) {
    RasterRuntimeDocument fixture = make_raster_runtime_document({
        {0, 2, 7u},
        {2, 2, 9u},
    });

    EXPECT_EQ(AnimationAPP::count_raster_runtime_entries(fixture.document), 2u);

    AnimationAPP::RasterLayerRuntimeTable runtimes;
    ASSERT_TRUE(runtimes.rebuild(fixture.document));
    EXPECT_EQ(runtimes.bindingCount(), 2u);
    EXPECT_EQ(runtimes.stateCount(), 2u);

    const AnimationAPP::RasterLayerRuntimeLookup lookup = runtimes.lookup();
    EXPECT_NE(lookup.find(fixture.composition_id, fixture.layer_id, 7u), nullptr);
    EXPECT_NE(lookup.find(fixture.composition_id, fixture.layer_id, 9u), nullptr);
}

TEST(RasterLayerRuntimeTest, BlankExposureSpansCreateNoRuntimeBinding) {
    RasterRuntimeDocument fixture = make_raster_runtime_document({
        {0, 2, AnimationAPP::kInvalidDrawingId},
    });

    EXPECT_EQ(AnimationAPP::count_raster_runtime_entries(fixture.document), 0u);

    AnimationAPP::RasterLayerRuntimeTable runtimes;
    ASSERT_TRUE(runtimes.rebuild(fixture.document));
    EXPECT_EQ(runtimes.bindingCount(), 0u);
    EXPECT_EQ(runtimes.stateCount(), 0u);
}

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
    ASSERT_NE(runtime->paint_runtime, nullptr);
    ASSERT_TRUE(runtime->paint_runtime->isValid());

    runtimes.backupAndReleaseGpuResourcesForContextLoss();
    runtimes.recreateGpuResourcesForContextRestore();

    runtime = runtimes.find(key);
    ASSERT_NE(runtime, nullptr);
    ASSERT_NE(runtime->paint_runtime, nullptr);
    EXPECT_TRUE(runtime->paint_runtime->isValid());
}

#endif
