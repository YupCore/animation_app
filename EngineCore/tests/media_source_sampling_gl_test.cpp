#ifdef _WIN32

#include "wgl_test_context.h"

#include "brush_engine/brush.h"
#include "core/gl_includes.h"
#include "engine/engine_instance.h"
#include "engine_api.h"
#include "io/media_decoder.h"
#include "project/project_document.h"
#include "utils/utilities.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include <glm.hpp>

namespace fs = std::filesystem;

namespace {

fs::path engine_core_root() {
    return fs::path(__FILE__).parent_path().parent_path();
}

std::string shader_assets_path() {
    std::string path = (engine_core_root() / "assets").string();
    std::replace(path.begin(), path.end(), '\\', '/');
    if (!path.empty() && path.back() != '/') {
        path.push_back('/');
    }
    return path;
}

std::string unique_docs_path() {
    const auto stamp = static_cast<unsigned long long>(
        std::chrono::steady_clock::now().time_since_epoch().count());
    fs::path path = fs::temp_directory_path() /
        ("animationapp_phase15_source_sampling_" + std::to_string(stamp));
    fs::create_directories(path);
    std::string result = path.string();
    std::replace(result.begin(), result.end(), '\\', '/');
    return result;
}

AnimationAPP::ImageRgba8 make_solid_image(
    int width,
    int height,
    std::uint8_t r,
    std::uint8_t g,
    std::uint8_t b,
    std::uint8_t a = 255u) {
    AnimationAPP::ImageRgba8 image;
    image.width = width;
    image.height = height;
    image.pixels.assign(
        static_cast<std::size_t>(width) *
            static_cast<std::size_t>(height) * 4u,
        0u);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const std::size_t index =
                static_cast<std::size_t>((y * width + x) * 4);
            image.pixels[index + 0u] = r;
            image.pixels[index + 1u] = g;
            image.pixels[index + 2u] = b;
            image.pixels[index + 3u] = a;
        }
    }
    return image;
}

bool write_png_file(
    const fs::path& file,
    const AnimationAPP::ImageRgba8& image) {
    std::vector<std::uint8_t> bytes;
    if (!AnimationAPP::write_image_rgba8(&bytes, image, "png")) {
        return false;
    }
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    if (!out) {
        return false;
    }
    out.write(
        reinterpret_cast<const char*>(bytes.data()),
        static_cast<std::streamsize>(bytes.size()));
    out.close();
    return out.good();
}

std::array<unsigned char, 4u> read_texture_pixel_top_left(
    GLuint texture_id,
    int texture_height,
    int x,
    int y) {
    GLuint fbo = 0u;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(
        GL_FRAMEBUFFER,
        GL_COLOR_ATTACHMENT0,
        GL_TEXTURE_2D,
        texture_id,
        0);
    std::array<unsigned char, 4u> pixel{};
    glReadPixels(
        x,
        texture_height - 1 - y,
        1,
        1,
        GL_RGBA,
        GL_UNSIGNED_BYTE,
        pixel.data());
    glBindFramebuffer(GL_FRAMEBUFFER, 0u);
    glDeleteFramebuffers(1, &fbo);
    return pixel;
}

class MediaSourceSamplingGlFixture : public ::testing::Test {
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
        AnimationAPP::Utilities::setBasePaths(shader_assets_path(), "");
    }

    void TearDown() override {
        std::error_code ec;
        fs::remove_all(m_docs_path, ec);
        fs::remove_all(m_media_folder, ec);
    }

    bool create_engine() {
        m_assets_path = shader_assets_path();
        m_docs_path = unique_docs_path();
        EngineInitParams params{};
        params.viewport_width = m_viewport_size;
        params.viewport_height = m_viewport_size;
        params.assets_path = m_assets_path.c_str();
        params.docs_path = m_docs_path.c_str();
        params.log_callback = nullptr;
        if (!m_renderer.initEngine(&params)) {
            return false;
        }
        AnimationAPP::CompositionCreateParams settings{};
        settings.width = m_viewport_size;
        settings.height = m_viewport_size;
        settings.fps_num = 24u;
        settings.fps_den = 1u;
        settings.duration_frames = 24u;
        settings.bg_rgba = {0.0f, 0.0f, 0.0f, 0.0f};
        return m_renderer.createProject(settings);
    }

    std::uint32_t create_underlay_media_layer(
        const std::string& filename,
        int width,
        int height,
        std::uint8_t r,
        std::uint8_t g,
        std::uint8_t b,
        std::uint8_t a = 255u) {
        if (m_media_folder.empty()) {
            m_media_folder = (fs::path(m_docs_path) / "media").string();
            std::replace(m_media_folder.begin(), m_media_folder.end(), '\\', '/');
            fs::create_directories(m_media_folder);
        }
        const fs::path file = fs::path(m_media_folder) / filename;
        if (!write_png_file(
                file,
                make_solid_image(width, height, r, g, b, a))) {
            return 0u;
        }
        AnimationAPP::ImportedMediaSource source{};
        const std::string file_path = file.string();
        if (!m_renderer.importMediaFile(
                1u,
                file_path,
                &source)) {
            return 0u;
        }
        std::uint32_t layer_id = 0u;
        if (!m_renderer.createMediaLayer(
                1u,
                source,
                AnimationAPP::FrameIndex{0},
                24u,
                /*label_slot=*/1u,
                "underlay media",
                &layer_id)) {
            return 0u;
        }
        return layer_id;
    }

    static std::unique_ptr<AnimationAPP::WglTestContext> s_context;
    static bool s_context_ready;

    AnimationAPP::EngineInstance m_renderer;
    std::string m_assets_path;
    std::string m_docs_path;
    std::string m_media_folder;
    int m_viewport_size = 32;
};

std::unique_ptr<AnimationAPP::WglTestContext>
    MediaSourceSamplingGlFixture::s_context;
bool MediaSourceSamplingGlFixture::s_context_ready = false;

TEST_F(MediaSourceSamplingGlFixture, SmudgeUnderlaySamplesMediaLayerBelowActivePaint) {
    ASSERT_TRUE(create_engine());

    const std::uint32_t media_layer_id = create_underlay_media_layer(
        "phase15_underlay.png",
        8,
        8,
        200u,
        40u,
        20u);
    ASSERT_NE(media_layer_id, 0u);

    std::uint32_t raster_layer_id = 0u;
    ASSERT_TRUE(m_renderer.createRasterLayer(
        1u,
        AnimationAPP::ExposureCreationMode::HoldUntilNext,
        /*label_slot=*/2u,
        &raster_layer_id));
    ASSERT_NE(raster_layer_id, 0u);
    ASSERT_TRUE(m_renderer.createBlankFrame(
        1u,
        raster_layer_id,
        AnimationAPP::FrameTime{0}));
    ASSERT_TRUE(m_renderer.setActiveFrame(1u, AnimationAPP::FrameTime{0}));

    AnimationAPP::BrushSettings smudge;
    smudge.name = "Phase15 Media Underlay Smudge";
    smudge.type = AnimationAPP::BrushType::Smudge;
    smudge.blendMode = AnimationAPP::BlendMode::Normal;
    smudge.size = AnimationAPP::ParameterSettings(
        4.0f,
        AnimationAPP::InputSource::Constant);
    smudge.opacity = AnimationAPP::ParameterSettings(
        1.0f,
        AnimationAPP::InputSource::Constant);
    smudge.flow = AnimationAPP::ParameterSettings(
        1.0f,
        AnimationAPP::InputSource::Constant);
    smudge.hardness = AnimationAPP::ParameterSettings(
        1.0f,
        AnimationAPP::InputSource::Constant);
    smudge.spacing = AnimationAPP::ParameterSettings(
        0.05f,
        AnimationAPP::InputSource::Constant);
    smudge.rotationMode = AnimationAPP::RotationMode::Fixed;
    smudge.color = glm::vec4(0.0f);
    smudge.smudge.mode = AnimationAPP::SmudgeMode::Smear;
    smudge.smudge.pickup = AnimationAPP::ParameterSettings(
        1.0f,
        AnimationAPP::InputSource::Constant);
    smudge.smudge.length = AnimationAPP::ParameterSettings(
        1.0f,
        AnimationAPP::InputSource::Constant);
    smudge.smudge.radius = AnimationAPP::ParameterSettings(
        0.75f,
        AnimationAPP::InputSource::Constant);
    smudge.smudge.colorBlend = AnimationAPP::ParameterSettings(
        0.0f,
        AnimationAPP::InputSource::Constant);
    ASSERT_EQ(m_renderer.applyBrushSettings(smudge), 0);

    ASSERT_TRUE(m_renderer.setActiveLayer(1u, raster_layer_id));

    auto pointer = engine_pointer_event_v2_defaults();
    pointer.kind = static_cast<std::uint16_t>(ENGINE_POINTER_KIND_STYLUS);
    pointer.coordinate_space =
        static_cast<std::uint16_t>(ENGINE_POINTER_SPACE_CANVAS_DOCUMENT_PIXELS);
    pointer.pressure = 1.0f;
    pointer.x = 16.0f;
    pointer.y = 16.0f;
    pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_DOWN);
    ASSERT_TRUE(m_renderer.handlePointer(pointer));
    pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_MOVE);
    pointer.x = 18.0f;
    pointer.y = 16.0f;
    ASSERT_TRUE(m_renderer.handlePointer(pointer));
    pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_UP);
    ASSERT_TRUE(m_renderer.handlePointer(pointer));

    ASSERT_EQ(
        m_renderer.renderFrame(),
        AnimationAPP::RenderFrameResult::kPublished);

    AnimationAPP::PaintLayerRuntime* runtime =
        m_renderer.getActivePaintLayerRuntime();
    ASSERT_NE(runtime, nullptr);
    std::vector<std::uint8_t> pixels;
    ASSERT_TRUE(runtime->exportSrgbRgba8(&pixels));
    ASSERT_FALSE(pixels.empty());
    bool any_red_smear = false;
    bool any_alpha = false;
    for (std::size_t index = 0; index + 3u < pixels.size(); index += 4u) {
        const std::uint8_t r = pixels[index + 0u];
        const std::uint8_t g = pixels[index + 1u];
        const std::uint8_t b = pixels[index + 2u];
        const std::uint8_t a = pixels[index + 3u];
        if (r > 32u && r > g + 32u && r > b + 32u) {
            any_red_smear = true;
        }
        if (a > 0u) {
            any_alpha = true;
        }
    }
    EXPECT_TRUE(any_alpha)
        << "smudge over media underlay should produce non-zero coverage";
    EXPECT_TRUE(any_red_smear)
        << "smudge should sample the red media below the active paint layer";
}

TEST_F(MediaSourceSamplingGlFixture, ActiveMediaLayerSilentlyRejectsPointerStroke) {
    ASSERT_TRUE(create_engine());

    const std::uint32_t media_layer_id = create_underlay_media_layer(
        "phase15_active.png",
        8,
        8,
        60u,
        180u,
        90u);
    ASSERT_NE(media_layer_id, 0u);

    ASSERT_TRUE(m_renderer.setActiveLayer(1u, media_layer_id));

    EngineViewportCameraContext camera =
        engine_viewport_camera_context_defaults_v1();
    camera.viewport_width = static_cast<std::uint32_t>(m_viewport_size);
    camera.viewport_height = static_cast<std::uint32_t>(m_viewport_size);
    camera.composition_width = static_cast<std::uint32_t>(m_viewport_size);
    camera.composition_height = static_cast<std::uint32_t>(m_viewport_size);
    camera.device_pixel_ratio = 1.0f;
    ASSERT_TRUE(m_renderer.setViewportCameraContext(camera));

    std::vector<std::uint8_t> before_pixels(
        static_cast<std::size_t>(m_viewport_size) *
            static_cast<std::size_t>(m_viewport_size) * 4u,
        0u);
    {
        EngineThumbnailRequest request = engine_thumbnail_request_defaults_v1();
        request.source_kind = ENGINE_THUMBNAIL_SOURCE_COMPOSITION;
        request.source_id = 1u;
        request.output_size = static_cast<std::uint32_t>(m_viewport_size);
        request.crop_mode = ENGINE_THUMBNAIL_CROP_FULL_FRAME;
        ASSERT_TRUE(
            m_renderer.renderThumbnailRgba8(
                request,
                before_pixels.data(),
                before_pixels.size(),
                nullptr));
    }

    auto pointer = engine_pointer_event_v2_defaults();
    pointer.kind = static_cast<std::uint16_t>(ENGINE_POINTER_KIND_STYLUS);
    pointer.coordinate_space =
        static_cast<std::uint16_t>(
            ENGINE_POINTER_SPACE_CANVAS_DOCUMENT_PIXELS);
    pointer.pressure = 1.0f;
    pointer.x = 12.0f;
    pointer.y = 12.0f;
    pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_DOWN);
    ASSERT_TRUE(m_renderer.handlePointer(pointer));
    pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_MOVE);
    pointer.x = 20.0f;
    pointer.y = 20.0f;
    ASSERT_TRUE(m_renderer.handlePointer(pointer));
    pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_UP);
    ASSERT_TRUE(m_renderer.handlePointer(pointer));

    std::vector<std::uint8_t> after_pixels(
        static_cast<std::size_t>(m_viewport_size) *
            static_cast<std::size_t>(m_viewport_size) * 4u,
        0u);
    {
        EngineThumbnailRequest request = engine_thumbnail_request_defaults_v1();
        request.source_kind = ENGINE_THUMBNAIL_SOURCE_COMPOSITION;
        request.source_id = 1u;
        request.output_size = static_cast<std::uint32_t>(m_viewport_size);
        request.crop_mode = ENGINE_THUMBNAIL_CROP_FULL_FRAME;
        ASSERT_TRUE(
            m_renderer.renderThumbnailRgba8(
                request,
                after_pixels.data(),
                after_pixels.size(),
                nullptr));
    }

    EXPECT_TRUE(std::equal(
        before_pixels.begin(),
        before_pixels.end(),
        after_pixels.begin(),
        after_pixels.end()))
        << "pointer on a media-active layer must not mutate the rendered frame";

    AnimationAPP::PaintLayerRuntime* runtime =
        m_renderer.getActivePaintLayerRuntime();
    EXPECT_EQ(runtime, nullptr)
        << "no paint layer runtime should exist for a media-active layer";
}

TEST_F(MediaSourceSamplingGlFixture, ActiveMediaLayerDoesNotAllocateBrushRuntimeOnDown) {
    ASSERT_TRUE(create_engine());

    const std::uint32_t media_layer_id = create_underlay_media_layer(
        "phase15_no_alloc.png",
        8,
        8,
        200u,
        200u,
        200u);
    ASSERT_NE(media_layer_id, 0u);
    ASSERT_TRUE(m_renderer.setActiveLayer(1u, media_layer_id));

    auto pointer = engine_pointer_event_v2_defaults();
    pointer.kind = static_cast<std::uint16_t>(ENGINE_POINTER_KIND_STYLUS);
    pointer.coordinate_space =
        static_cast<std::uint16_t>(
            ENGINE_POINTER_SPACE_CANVAS_DOCUMENT_PIXELS);
    pointer.pressure = 1.0f;
    pointer.x = 8.0f;
    pointer.y = 8.0f;
    pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_DOWN);
    ASSERT_TRUE(m_renderer.handlePointer(pointer));
    pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_MOVE);
    pointer.x = 24.0f;
    pointer.y = 24.0f;
    ASSERT_TRUE(m_renderer.handlePointer(pointer));
    pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_UP);
    ASSERT_TRUE(m_renderer.handlePointer(pointer));

    EXPECT_EQ(m_renderer.getActivePaintLayerRuntime(), nullptr);
}

} // namespace

#endif // _WIN32
