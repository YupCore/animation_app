#include "rendering/media/media_source_resolver.h"
#include "test_image_write.h"

#include "io/media/media_importer.h"
#include "common/utilities.h"
#include "wgl_test_context.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <process.h>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

namespace {

std::string shader_assets_base_path() {
    std::string path =
        (fs::path(__FILE__).parent_path().parent_path() / "assets").string();
    std::replace(path.begin(), path.end(), '\\', '/');
    if (!path.empty() && path.back() != '/') {
        path.push_back('/');
    }
    return path;
}

fs::path unique_folder(const char* stem) {
    const auto stamp = static_cast<unsigned long long>(
        std::chrono::steady_clock::now().time_since_epoch().count());
    return fs::temp_directory_path() /
           (std::string(stem) + "_" + std::to_string(stamp));
}

AnimationAPP::ImageRgba8 make_solid(
    int width,
    int height,
    std::uint8_t r,
    std::uint8_t g,
    std::uint8_t b) {
    AnimationAPP::ImageRgba8 image;
    image.width = width;
    image.height = height;
    image.pixels.assign(
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4u,
        0u);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const std::size_t index =
                static_cast<std::size_t>((y * width + x) * 4);
            image.pixels[index + 0u] = r;
            image.pixels[index + 1u] = g;
            image.pixels[index + 2u] = b;
            image.pixels[index + 3u] = 255u;
        }
    }
    return image;
}

fs::path write_png(
    const fs::path& file,
    const AnimationAPP::ImageRgba8& image) {
    std::vector<std::uint8_t> bytes;
    if (!AnimationAPP::write_image_rgba8_for_test(&bytes, image, "png")) {
        return fs::path();
    }
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        return fs::path();
    }
    out.write(
        reinterpret_cast<const char*>(bytes.data()),
        static_cast<std::streamsize>(bytes.size()));
    out.close();
    return file;
}

fs::path engine_core_root() {
    return fs::path(__FILE__).parent_path().parent_path();
}

fs::path ffmpeg_exe_path() {
    return engine_core_root() / "vendor" / "ffmpeg-win64-lgpl" / "bin" /
           "ffmpeg.exe";
}

bool write_h264_test_video(const fs::path& file) {
    const fs::path ffmpeg = ffmpeg_exe_path();
    if (!fs::is_regular_file(ffmpeg)) {
        return false;
    }
    const fs::path frame_folder = file.parent_path() / "frames";
    std::error_code ec;
    fs::remove_all(frame_folder, ec);
    fs::create_directories(frame_folder, ec);
    if (ec) {
        return false;
    }
    for (int i = 0; i < 8; ++i) {
        char name[64] = {};
        std::snprintf(name, sizeof(name), "frame_%04d.png", i);
        if (write_png(
                frame_folder / name,
                make_solid(
                    64,
                    48,
                    static_cast<std::uint8_t>(20 + i * 20),
                    static_cast<std::uint8_t>(40 + i * 5),
                    static_cast<std::uint8_t>(60 + i * 3)))
                .empty()) {
            return false;
        }
    }

    const std::vector<std::string> args = {
        ffmpeg.string(),
        "-y",
        "-loglevel",
        "error",
        "-framerate",
        "8",
        "-i",
        (frame_folder / "frame_%04d.png").string(),
        "-frames:v",
        "8",
        "-c:v",
        "libopenh264",
        "-g",
        "4",
        "-pix_fmt",
        "yuv420p",
        file.string(),
    };
    std::vector<const char*> argv;
    argv.reserve(args.size() + 1u);
    for (const std::string& arg : args) {
        argv.push_back(arg.c_str());
    }
    argv.push_back(nullptr);
    return _spawnv(_P_WAIT, ffmpeg.string().c_str(), argv.data()) == 0;
}

std::vector<unsigned char> read_texture_pixel_top_left(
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
    std::vector<unsigned char> pixel(4u, 0u);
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

AnimationAPP::Composition make_composition() {
    AnimationAPP::Composition composition;
    composition.id = 1u;
    composition.width = 640u;
    composition.height = 360u;
    composition.duration_frames = 120u;
    composition.fps_num = 24u;
    composition.fps_den = 1u;
    return composition;
}

AnimationAPP::Layer make_media_layer(
    AnimationAPP::MediaSourceType source_type,
    const std::string& primary_uri,
    std::uint32_t width,
    std::uint32_t height) {
    AnimationAPP::Layer layer;
    layer.id = 11u;
    layer.kind = AnimationAPP::LayerKind::Media;
    layer.visible = true;
    layer.opacity = 1.0f;
    layer.frame_range.start_frame = 0;
    layer.frame_range.end_frame_exclusive = 120;
    layer.content.media.source_type = source_type;
    layer.content.media.primary_uri = primary_uri;
    layer.content.media.width = width;
    layer.content.media.height = height;
    layer.content.media.duration_frames = 120u;
    layer.content.media.source_in_frame = 0;
    layer.content.media.source_out_frame_exclusive = 120;
    layer.content.media.source_in_seconds = 0.0;
    layer.content.media.source_out_seconds = 5.0;
    layer.content.media.playback_rate = 1.0f;
    layer.content.media.alpha_mode = AnimationAPP::MediaAlphaMode::Straight;
    layer.content.media.timing_mode = AnimationAPP::MediaTimingMode::UseCompositionFps;
    return layer;
}

class MediaSourceResolverGlFixture : public ::testing::Test {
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

std::unique_ptr<AnimationAPP::WglTestContext> MediaSourceResolverGlFixture::s_context;
bool MediaSourceResolverGlFixture::s_context_ready = false;

TEST_F(MediaSourceResolverGlFixture, StaticImageUploadPreservesTopLeftOrientation) {
    const fs::path folder = unique_folder("media_source_resolver_static");
    fs::remove_all(folder);
    fs::create_directories(folder);
    const fs::path file = folder / "still.png";
    ASSERT_FALSE(write_png(file, make_solid(8, 6, 200u, 40u, 20u)).empty());

    AnimationAPP::Composition composition = make_composition();
    AnimationAPP::Layer layer = make_media_layer(
        AnimationAPP::MediaSourceType::StaticImage,
        AnimationAPP::AssetURI{AnimationAPP::AssetScheme::File, file.generic_string()}.toString(),
        8u,
        6u);

    AnimationAPP::MediaSourceResolver resolver;
    AnimationAPP::MediaLayerSourceResult source;
    ASSERT_TRUE(resolver.resolveLayer(
        composition,
        layer,
        AnimationAPP::FrameTime{0},
        &source));
    ASSERT_EQ(source.status, AnimationAPP::MediaLayerRuntimeStatus::Ready);

    const AnimationAPP::Framebuffer* framebuffer = nullptr;
    for (int attempt = 0; attempt < 80 && framebuffer == nullptr; ++attempt) {
        ASSERT_TRUE(resolver.resolveCurrentFramebuffer(source, 0u, &framebuffer));
        if (!framebuffer) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
    ASSERT_NE(framebuffer, nullptr);
    ASSERT_TRUE(framebuffer->isValid());

    const AnimationAPP::Texture* texture = framebuffer->getColorTexture();
    ASSERT_NE(texture, nullptr);
    const std::vector<unsigned char> pixel =
        read_texture_pixel_top_left(texture->getID(), framebuffer->getHeight(), 2, 2);
    ASSERT_EQ(pixel.size(), 4u);
    EXPECT_GT(pixel[0], 140u);
    EXPECT_LT(pixel[1], 16u);
    EXPECT_LT(pixel[2], 8u);

    ASSERT_FALSE(write_png(file, make_solid(8, 6, 10u, 210u, 200u)).empty());

    const AnimationAPP::Framebuffer* cached_framebuffer = nullptr;
    ASSERT_TRUE(resolver.resolveCurrentFramebuffer(source, 0u, &cached_framebuffer));
    ASSERT_EQ(cached_framebuffer, framebuffer);
    const std::vector<unsigned char> cached_pixel =
        read_texture_pixel_top_left(
            cached_framebuffer->getColorTexture()->getID(),
            cached_framebuffer->getHeight(),
            2,
            2);
    ASSERT_EQ(cached_pixel.size(), 4u);
    EXPECT_GT(cached_pixel[0], 140u);
    EXPECT_LT(cached_pixel[1], 16u);
    EXPECT_LT(cached_pixel[2], 8u);

    std::error_code ec;
    fs::remove_all(folder, ec);
}

TEST_F(MediaSourceResolverGlFixture, ImageSequenceUploadResolvesRequestedFrame) {
    const fs::path folder = unique_folder("media_source_resolver_sequence");
    fs::remove_all(folder);
    fs::create_directories(folder);
    ASSERT_FALSE(write_png(folder / "shot_0000.png", make_solid(8, 6, 20u, 30u, 40u)).empty());
    ASSERT_FALSE(write_png(folder / "shot_0001.png", make_solid(8, 6, 120u, 60u, 40u)).empty());
    ASSERT_FALSE(write_png(folder / "shot_0002.png", make_solid(8, 6, 220u, 90u, 40u)).empty());

    AnimationAPP::Composition composition = make_composition();
    AnimationAPP::Layer layer = make_media_layer(
        AnimationAPP::MediaSourceType::ImageSequence,
        AnimationAPP::AssetURI{AnimationAPP::AssetScheme::File, (folder / "shot_0000.png").generic_string()}.toString(),
        8u,
        6u);
    layer.content.media.sequence_entries = {
        AnimationAPP::AssetURI{AnimationAPP::AssetScheme::File, (folder / "shot_0000.png").generic_string()}.toString(),
        AnimationAPP::AssetURI{AnimationAPP::AssetScheme::File, (folder / "shot_0001.png").generic_string()}.toString(),
        AnimationAPP::AssetURI{AnimationAPP::AssetScheme::File, (folder / "shot_0002.png").generic_string()}.toString(),
    };
    layer.content.media.source_out_frame_exclusive = 3;
    layer.content.media.duration_frames = 3u;
    layer.content.media.timing_mode = AnimationAPP::MediaTimingMode::UseCompositionFps;

    AnimationAPP::MediaSourceResolver resolver;
    AnimationAPP::MediaLayerSourceResult source;
    ASSERT_TRUE(resolver.resolveLayer(
        composition,
        layer,
        AnimationAPP::FrameTime{2},
        &source));
    ASSERT_EQ(source.status, AnimationAPP::MediaLayerRuntimeStatus::Ready);
    EXPECT_EQ(source.frame_request.source_frame_index, 2);

    const AnimationAPP::Framebuffer* framebuffer = nullptr;
    for (int attempt = 0; attempt < 80 && framebuffer == nullptr; ++attempt) {
        ASSERT_TRUE(resolver.resolveCurrentFramebuffer(source, 0u, &framebuffer));
        if (!framebuffer) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
    ASSERT_NE(framebuffer, nullptr);

    const std::vector<unsigned char> pixel = read_texture_pixel_top_left(
        framebuffer->getColorTexture()->getID(),
        framebuffer->getHeight(),
        1,
        1);
    ASSERT_EQ(pixel.size(), 4u);
    EXPECT_GT(pixel[0], 170u);
    EXPECT_GT(pixel[1], 20u);
    EXPECT_LT(pixel[1], 40u);
    EXPECT_LT(pixel[2], 16u);

    std::error_code ec;
    fs::remove_all(folder, ec);
}

TEST_F(MediaSourceResolverGlFixture, VideoUploadUsesPreserveSourceTiming) {
    const fs::path folder = unique_folder("media_source_resolver_video");
    fs::remove_all(folder);
    fs::create_directories(folder);
    const fs::path file = folder / "clip.mp4";
    ASSERT_TRUE(write_h264_test_video(file));

    AnimationAPP::Composition composition = make_composition();
    AnimationAPP::Layer layer = make_media_layer(
        AnimationAPP::MediaSourceType::Video,
        AnimationAPP::AssetURI{AnimationAPP::AssetScheme::File, file.generic_string()}.toString(),
        64u,
        48u);
    layer.content.media.source_fps_num = 8u;
    layer.content.media.source_fps_den = 1u;
    layer.content.media.source_out_frame_exclusive = 8;
    layer.content.media.duration_frames = 8u;
    layer.content.media.source_out_seconds = 1.0;
    layer.content.media.timing_mode = AnimationAPP::MediaTimingMode::PreserveSourceTiming;

    AnimationAPP::MediaSourceResolver resolver;
    AnimationAPP::MediaLayerSourceResult source;
    ASSERT_TRUE(resolver.resolveLayer(
        composition,
        layer,
        AnimationAPP::FrameTime{6},
        &source));
    ASSERT_EQ(source.status, AnimationAPP::MediaLayerRuntimeStatus::Ready);
    EXPECT_EQ(
        source.frame_request.sampling_mode,
        AnimationAPP::MediaFrameSamplingMode::SourceSeconds);

    const AnimationAPP::Framebuffer* framebuffer = nullptr;
    for (int attempt = 0; attempt < 80 && framebuffer == nullptr; ++attempt) {
        ASSERT_TRUE(resolver.resolveCurrentFramebuffer(source, 0u, &framebuffer));
        if (!framebuffer) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
    ASSERT_NE(framebuffer, nullptr);

    const std::vector<unsigned char> pixel = read_texture_pixel_top_left(
        framebuffer->getColorTexture()->getID(),
        framebuffer->getHeight(),
        4,
        4);
    ASSERT_EQ(pixel.size(), 4u);
    EXPECT_GT(pixel[0], 5u);
    EXPECT_GT(pixel[1], 5u);
    EXPECT_GT(pixel[2], 8u);
    EXPECT_LT(pixel[0], 60u);
    EXPECT_LT(pixel[1], 60u);
    EXPECT_LT(pixel[2], 60u);

    std::error_code ec;
    fs::remove_all(folder, ec);
}

TEST_F(MediaSourceResolverGlFixture, NoDropPreviewStillAllowsDroppedVideoSamples) {
    const fs::path folder = unique_folder("media_source_resolver_no_drop_video");
    fs::remove_all(folder);
    fs::create_directories(folder);
    const fs::path file = folder / "clip.mp4";
    ASSERT_TRUE(write_h264_test_video(file));

    AnimationAPP::Composition composition = make_composition();
    AnimationAPP::Layer layer = make_media_layer(
        AnimationAPP::MediaSourceType::Video,
        AnimationAPP::AssetURI{
            AnimationAPP::AssetScheme::File,
            file.generic_string()}
            .toString(),
        64u,
        48u);
    layer.content.media.source_fps_num = 8u;
    layer.content.media.source_fps_den = 1u;
    layer.content.media.source_out_frame_exclusive = 8;
    layer.content.media.duration_frames = 8u;
    layer.content.media.source_out_seconds = 1.0;
    layer.content.media.timing_mode =
        AnimationAPP::MediaTimingMode::PreserveSourceTiming;

    AnimationAPP::MediaSourceResolver resolver;
    resolver.setPreviewFrameDropPolicy(false);
    AnimationAPP::MediaLayerSourceResult source;
    ASSERT_TRUE(resolver.resolveLayer(
        composition,
        layer,
        AnimationAPP::FrameTime{6},
        &source));
    ASSERT_EQ(source.status, AnimationAPP::MediaLayerRuntimeStatus::Ready);

    const AnimationAPP::Framebuffer* framebuffer = nullptr;
    for (int attempt = 0; attempt < 80 && framebuffer == nullptr; ++attempt) {
        ASSERT_TRUE(resolver.resolveCurrentFramebuffer(source, 0u, &framebuffer));
        if (!framebuffer) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
    ASSERT_NE(framebuffer, nullptr);
    ASSERT_TRUE(framebuffer->isValid());

    const std::vector<unsigned char> pixel = read_texture_pixel_top_left(
        framebuffer->getColorTexture()->getID(),
        framebuffer->getHeight(),
        4,
        4);
    ASSERT_EQ(pixel.size(), 4u);
    EXPECT_GT(pixel[3], 240u);

    std::error_code ec;
    fs::remove_all(folder, ec);
}

} // namespace
