#ifdef _WIN32

#include "wgl_test_context.h"

#include "engine_api.h"
#include "io/png_io.h"
#include "io/project_io.h"
#include "project/project_document.h"
#include "rendering/renderer.h"
#include "utils/utilities.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <filesystem>
#include <memory>
#include <string>
#include <tuple>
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

std::filesystem::path unique_path(const char* stem, const char* ext) {
    const auto stamp = static_cast<unsigned long long>(
        std::chrono::steady_clock::now().time_since_epoch().count());
    return std::filesystem::temp_directory_path() /
           (std::string(stem) + "_" + std::to_string(stamp) + ext);
}

struct LoadedProjectData {
    AnimationAPP::ProjectDocument document;
    std::vector<std::tuple<std::uint32_t, std::uint32_t, AnimationAPP::DrawingId, AnimationAPP::ImageRgba8>>
        payloads;
};

bool load_project_with_payloads(
    const std::filesystem::path& path,
    LoadedProjectData* out_data) {
    if (!out_data) {
        return false;
    }
    out_data->document = AnimationAPP::ProjectDocument{};
    out_data->payloads.clear();

    const auto write_layer = [](void* user_context,
                                std::uint32_t composition_id,
                                std::uint32_t layer_id,
                                AnimationAPP::DrawingId payload_id,
                                const AnimationAPP::ImageRgba8& image) -> bool {
        if (!user_context) {
            return false;
        }
        auto* payloads = static_cast<std::vector<std::tuple<std::uint32_t, std::uint32_t, AnimationAPP::DrawingId, AnimationAPP::ImageRgba8>>*>(user_context);
        payloads->push_back({composition_id, layer_id, payload_id, image});
        return true;
    };

    AnimationAPP::ProjectRuntimeRasterSink sink;
    sink.user_context = &out_data->payloads;
    sink.write_layer_rgba8 = write_layer;
    return AnimationAPP::load_project(
        &out_data->document, sink, path.string().c_str());
}

AnimationAPP::ImageRgba8 make_import_image() {
    AnimationAPP::ImageRgba8 image;
    image.width = 4;
    image.height = 4;
    image.pixels.resize(4u * 4u * 4u);
    for (int y = 0; y < image.height; ++y) {
        for (int x = 0; x < image.width; ++x) {
            const std::size_t index = static_cast<std::size_t>((y * image.width + x) * 4);
            const bool even = ((x + y) % 2) == 0;
            image.pixels[index + 0u] = even ? 255u : 0u;
            image.pixels[index + 1u] = even ? 0u : 255u;
            image.pixels[index + 2u] = 0u;
            image.pixels[index + 3u] = 255u;
        }
    }
    return image;
}

class WglRendererFixture : public ::testing::Test {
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

std::unique_ptr<AnimationAPP::WglTestContext> WglRendererFixture::s_context;
bool WglRendererFixture::s_context_ready = false;

} // namespace

TEST_F(WglRendererFixture, ImportImageUpdatesActiveRasterAndRevisions) {
    AnimationAPP::Renderer renderer;
    const std::string assets_base = shaderAssetsBasePath();
    const std::string docs_base = std::filesystem::temp_directory_path().string();
    EngineInitParams params{};
    params.viewport_width = 64;
    params.viewport_height = 64;
    params.assets_path = assets_base.c_str();
    params.docs_path = docs_base.c_str();
    params.log_callback = nullptr;
    ASSERT_TRUE(renderer.initEngine(&params));

    AnimationAPP::CompositionCreateParams settings{};
    settings.width = 8u;
    settings.height = 8u;
    settings.fps_num = 24u;
    settings.fps_den = 1u;
    settings.duration_frames = 48u;
    settings.bg_rgba = {0.0f, 0.0f, 0.0f, 0.0f};
    ASSERT_TRUE(renderer.createProject(settings));
    std::uint32_t raster_layer_id = 0u;
    ASSERT_TRUE(renderer.createRasterLayer(
        1u,
        AnimationAPP::ExposureCreationMode::HoldUntilNext,
        0u,
        &raster_layer_id));
    ASSERT_NE(raster_layer_id, 0u);

    const std::filesystem::path before_project = unique_path("phase11_import_before", ".aapp");
    const std::filesystem::path after_project = unique_path("phase11_import_after", ".aapp");
    const std::filesystem::path import_png = unique_path("phase11_import_image", ".png");

    ASSERT_TRUE(renderer.saveProjectToFile(before_project.string()));
    LoadedProjectData before_data;
    ASSERT_TRUE(load_project_with_payloads(before_project, &before_data));

    const AnimationAPP::ImageRgba8 import_image = make_import_image();
    ASSERT_TRUE(AnimationAPP::write_png_rgba8(import_image, import_png.string().c_str()));
    ASSERT_TRUE(
        renderer.importImageToActiveRasterLayer(import_png.string().c_str(), true));

    ASSERT_TRUE(renderer.saveProjectToFile(after_project.string()));
    LoadedProjectData after_data;
    ASSERT_TRUE(load_project_with_payloads(after_project, &after_data));

    const AnimationAPP::Composition* before_comp =
        AnimationAPP::find_composition_by_id(
            before_data.document, before_data.document.active_composition_id);
    const AnimationAPP::Composition* after_comp =
        AnimationAPP::find_composition_by_id(
            after_data.document, after_data.document.active_composition_id);
    ASSERT_NE(before_comp, nullptr);
    ASSERT_NE(after_comp, nullptr);
    const AnimationAPP::Layer* before_layer =
        AnimationAPP::find_layer_by_id(*before_comp, before_comp->active_layer_id);
    const AnimationAPP::Layer* after_layer =
        AnimationAPP::find_layer_by_id(*after_comp, after_comp->active_layer_id);
    ASSERT_NE(before_layer, nullptr);
    ASSERT_NE(after_layer, nullptr);
    EXPECT_GT(after_layer->render_revision, before_layer->render_revision);
    EXPECT_GT(after_comp->render_revision, before_comp->render_revision);

    ASSERT_EQ(before_data.payloads.size(), 1u);
    ASSERT_EQ(after_data.payloads.size(), 1u);
    const AnimationAPP::ImageRgba8& before_pixels = std::get<3>(before_data.payloads[0]);
    const AnimationAPP::ImageRgba8& after_pixels = std::get<3>(after_data.payloads[0]);
    EXPECT_EQ(after_pixels.width, 8);
    EXPECT_EQ(after_pixels.height, 8);
    EXPECT_NE(after_pixels.pixels, before_pixels.pixels);

    std::error_code ec;
    std::filesystem::remove(before_project, ec);
    std::filesystem::remove(after_project, ec);
    std::filesystem::remove(import_png, ec);
}

TEST_F(WglRendererFixture, InvalidImportPathLeavesProjectUnchanged) {
    AnimationAPP::Renderer renderer;
    const std::string assets_base = shaderAssetsBasePath();
    const std::string docs_base = std::filesystem::temp_directory_path().string();
    EngineInitParams params{};
    params.viewport_width = 64;
    params.viewport_height = 64;
    params.assets_path = assets_base.c_str();
    params.docs_path = docs_base.c_str();
    params.log_callback = nullptr;
    ASSERT_TRUE(renderer.initEngine(&params));

    AnimationAPP::CompositionCreateParams settings{};
    settings.width = 8u;
    settings.height = 8u;
    settings.fps_num = 24u;
    settings.fps_den = 1u;
    settings.duration_frames = 48u;
    settings.bg_rgba = {0.0f, 0.0f, 0.0f, 0.0f};
    ASSERT_TRUE(renderer.createProject(settings));
    std::uint32_t raster_layer_id = 0u;
    ASSERT_TRUE(renderer.createRasterLayer(
        1u,
        AnimationAPP::ExposureCreationMode::HoldUntilNext,
        0u,
        &raster_layer_id));
    ASSERT_NE(raster_layer_id, 0u);

    const std::filesystem::path before_project = unique_path("phase11_import_fail_before", ".aapp");
    const std::filesystem::path after_project = unique_path("phase11_import_fail_after", ".aapp");
    ASSERT_TRUE(renderer.saveProjectToFile(before_project.string()));

    EXPECT_FALSE(renderer.importImageToActiveRasterLayer(
        "D:/source/animation_app/EngineCore/tests/does_not_exist_import.png",
        true));

    ASSERT_TRUE(renderer.saveProjectToFile(after_project.string()));

    LoadedProjectData before_data;
    LoadedProjectData after_data;
    ASSERT_TRUE(load_project_with_payloads(before_project, &before_data));
    ASSERT_TRUE(load_project_with_payloads(after_project, &after_data));
    ASSERT_EQ(before_data.payloads.size(), 1u);
    ASSERT_EQ(after_data.payloads.size(), 1u);
    EXPECT_EQ(std::get<3>(before_data.payloads[0]).pixels, std::get<3>(after_data.payloads[0]).pixels);

    const AnimationAPP::Composition* before_comp =
        AnimationAPP::find_composition_by_id(
            before_data.document, before_data.document.active_composition_id);
    const AnimationAPP::Composition* after_comp =
        AnimationAPP::find_composition_by_id(
            after_data.document, after_data.document.active_composition_id);
    ASSERT_NE(before_comp, nullptr);
    ASSERT_NE(after_comp, nullptr);
    const AnimationAPP::Layer* before_layer =
        AnimationAPP::find_layer_by_id(*before_comp, before_comp->active_layer_id);
    const AnimationAPP::Layer* after_layer =
        AnimationAPP::find_layer_by_id(*after_comp, after_comp->active_layer_id);
    ASSERT_NE(before_layer, nullptr);
    ASSERT_NE(after_layer, nullptr);
    EXPECT_EQ(after_layer->render_revision, before_layer->render_revision);
    EXPECT_EQ(after_comp->render_revision, before_comp->render_revision);

    std::error_code ec;
    std::filesystem::remove(before_project, ec);
    std::filesystem::remove(after_project, ec);
}

TEST_F(WglRendererFixture, EngineImportImageReportsExplicitFailureStatus) {
    AnimationAPP::Renderer renderer;
    const std::string assets_base = shaderAssetsBasePath();
    const std::string docs_base = std::filesystem::temp_directory_path().string();
    EngineInitParams params{};
    params.viewport_width = 64;
    params.viewport_height = 64;
    params.assets_path = assets_base.c_str();
    params.docs_path = docs_base.c_str();
    params.log_callback = nullptr;
    ASSERT_TRUE(renderer.initEngine(&params));

    AnimationAPP::CompositionCreateParams settings{};
    settings.width = 8u;
    settings.height = 8u;
    settings.fps_num = 24u;
    settings.fps_den = 1u;
    settings.duration_frames = 48u;
    settings.bg_rgba = {0.0f, 0.0f, 0.0f, 0.0f};
    ASSERT_TRUE(renderer.createProject(settings));

    const EngineStatus invalid_flags_status =
        engine_import_image(&renderer, "D:/source/animation_app/EngineCore/tests/no_file.png", 2u);
    EXPECT_EQ(invalid_flags_status, ENGINE_STATUS_INVALID_ARGUMENT);
    const char* invalid_flags_error = engine_last_error();
    ASSERT_NE(invalid_flags_error, nullptr);
    EXPECT_NE(
        std::string(invalid_flags_error).find("unsupported flags"),
        std::string::npos);

    const EngineStatus missing_path_status = engine_import_image(
        &renderer,
        "D:/source/animation_app/EngineCore/tests/does_not_exist_import.png",
        ENGINE_IMPORT_IMAGE_FLAG_FIT_TO_LAYER_BOUNDS);
    EXPECT_EQ(missing_path_status, ENGINE_STATUS_ENGINE_FAILURE);
    const char* missing_path_error = engine_last_error();
    ASSERT_NE(missing_path_error, nullptr);
    EXPECT_NE(
        std::string(missing_path_error).find("failed to import image"),
        std::string::npos);
}

#endif
