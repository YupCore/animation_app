#include "assets/asset_uri.h"
#include "effect_test_packages.h"
#include "test_image_write.h"
#include "io/media/media_importer.h"
#include "project/project_document.h"
#include "rendering/composition/composition_renderer.h"
#include "rendering/composition/layer_composite_pass.h"
#include "rendering/effects/effect_executor.h"
#include "rendering/media/media_frame_upload_cache.h"
#include "rendering/render_target_desc.h"
#include "rendering/render_target_utils.h"
#include "rendering/raster/raster_layer_runtime.h"
#include "gpu/gl_helpers.h"
#include "gl_test_fixture.h"

#include <gtest/gtest.h>

#include <array>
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

fs::path engine_core_root() {
    return fs::path(__FILE__).parent_path().parent_path();
}

fs::path ffmpeg_exe_path() {
    return engine_core_root() / "vendor" / "ffmpeg-win64-lgpl" / "bin" /
           "ffmpeg.exe";
}

fs::path unique_folder(const char* stem) {
    const auto stamp = static_cast<unsigned long long>(
        std::chrono::steady_clock::now().time_since_epoch().count());
    return fs::temp_directory_path() /
           (std::string(stem) + "_" + std::to_string(stamp));
}

AnimationAPP::Effect make_color_multiply_effect(
    float r,
    float g,
    float b,
    float a) {
    AnimationAPP::Effect effect;
    effect.effect_id = "app.effects.color_multiply";
    effect.enabled = true;
    effect.parameters = {
        {"multiplyR", r},
        {"multiplyG", g},
        {"multiplyB", b},
        {"multiplyA", a},
    };
    effect.parameter_slots = {
        "multiplyR",
        "multiplyG",
        "multiplyB",
        "multiplyA",
    };
    return effect;
}

AnimationAPP::Effect make_fast_blur_effect(
    float radius_x,
    float radius_y,
    bool repeat_edge,
    float blend_opacity) {
    AnimationAPP::Effect effect;
    effect.effect_id = "app.effects.fast_blur";
    effect.enabled = true;
    effect.parameters = {
        {"radiusX", radius_x},
        {"radiusY", radius_y},
        {"repeatEdgePixels", repeat_edge},
        {"blendOpacity", AnimationAPP::EffectPercentValue{blend_opacity}},
    };
    effect.parameter_slots = {
        "radiusX",
        "radiusY",
        "repeatEdgePixels",
        "blendOpacity",
    };
    return effect;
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

AnimationAPP::ImageRgba8 make_impulse(
    int width,
    int height,
    std::uint8_t background,
    std::uint8_t impulse) {
    AnimationAPP::ImageRgba8 image = make_solid(
        width,
        height,
        background,
        background,
        background);
    const int center_x = width / 2;
    const int center_y = height / 2;
    const std::size_t index =
        static_cast<std::size_t>((center_y * width + center_x) * 4);
    image.pixels[index + 0u] = impulse;
    image.pixels[index + 1u] = impulse;
    image.pixels[index + 2u] = impulse;
    image.pixels[index + 3u] = 255u;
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

AnimationAPP::Composition make_composition(
    std::uint32_t width,
    std::uint32_t height,
    std::uint32_t duration_frames = 120u,
    std::uint32_t fps_num = 24u,
    std::uint32_t fps_den = 1u) {
    AnimationAPP::Composition composition;
    composition.id = 1u;
    composition.width = width;
    composition.height = height;
    composition.duration_frames = duration_frames;
    composition.fps_num = fps_num;
    composition.fps_den = fps_den;
    composition.bg_rgba = {0.0f, 0.0f, 0.0f, 0.0f};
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

AnimationAPP::Layer make_raster_mask_layer(
    std::uint32_t id,
    std::uint32_t width,
    std::uint32_t height,
    bool visible) {
    AnimationAPP::Layer layer;
    layer.id = id;
    layer.kind = AnimationAPP::LayerKind::Raster;
    layer.visible = visible;
    layer.opacity = 1.0f;
    layer.frame_range.start_frame = 0;
    layer.frame_range.end_frame_exclusive = 120;
    layer.content.raster.width = width;
    layer.content.raster.height = height;
    layer.content.raster.exposures.push_back({0, 120, 1u});
    return layer;
}

std::unique_ptr<AnimationAPP::PaintLayerRuntime> make_left_half_alpha_mask(
    int width,
    int height) {
    constexpr std::uint16_t kHalfZero = 0x0000u;
    constexpr std::uint16_t kHalfOne = 0x3C00u;
    auto runtime = std::make_unique<AnimationAPP::PaintLayerRuntime>();
    EXPECT_TRUE(runtime->initialize(width, height));
    std::vector<std::uint16_t> pixels(
        static_cast<std::size_t>(width * height * 4),
        kHalfZero);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const std::size_t index =
                static_cast<std::size_t>((y * width + x) * 4);
            pixels[index + 3u] = x < width / 2 ? kHalfOne : kHalfZero;
        }
    }
    EXPECT_TRUE(runtime->importLinearRgba16(
        pixels.data(),
        width,
        height,
        true));
    return runtime;
}

std::array<unsigned char, 4u> render_pixel(
    const AnimationAPP::ProjectDocument& document,
    std::uint32_t composition_id,
    AnimationAPP::FrameTime frame,
    int x,
    int y,
    const AnimationAPP::RasterLayerRuntimeLookup* runtime_lookup = nullptr,
    bool wait_for_content = false,
    const AnimationAPP::EffectPackageIndex* effect_package_index = nullptr) {
    AnimationAPP::LayerCompositePass composite_pass;
    EXPECT_TRUE(composite_pass.initialize());

    AnimationAPP::EffectExecutor effect_executor;
    EXPECT_TRUE(effect_executor.initialize());

    AnimationAPP::CompositionRenderer renderer(
        &composite_pass,
        &effect_executor,
        effect_package_index);
    EXPECT_TRUE(renderer.initialize());

    const AnimationAPP::RasterLayerRuntimeLookup empty_runtime_lookup{};
    const AnimationAPP::RasterLayerRuntimeLookup& resolved_runtime_lookup =
        runtime_lookup ? *runtime_lookup : empty_runtime_lookup;
    bool rendered = false;
    std::array<unsigned char, 4u> pixel{};
    for (int attempt = 0; attempt < 80; ++attempt) {
        EXPECT_TRUE(renderer.renderComposition(
            document,
            composition_id,
            frame,
            resolved_runtime_lookup));
        const AnimationAPP::Framebuffer* maybe_output = renderer.currentOutput();
        if (maybe_output && maybe_output->isValid()) {
            const AnimationAPP::Texture* maybe_texture =
                maybe_output->getColorTexture();
            if (maybe_texture) {
                pixel = animationapp_test::readTexturePixelTopLeft(
                    maybe_texture->getID(),
                    maybe_output->getHeight(),
                    x,
                    y);
            }
            if (!renderer.hasPendingMediaDecodeWork() &&
                (!wait_for_content || pixel[3] > 0u)) {
                rendered = true;
                break;
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    EXPECT_TRUE(rendered);

    const AnimationAPP::Framebuffer* output = renderer.currentOutput();
    EXPECT_NE(output, nullptr);
    EXPECT_TRUE(output && output->isValid());
    const AnimationAPP::Texture* texture =
        output ? output->getColorTexture() : nullptr;
    EXPECT_NE(texture, nullptr);

    if (texture && pixel[3] == 0u && !wait_for_content) {
        pixel = animationapp_test::readTexturePixelTopLeft(
            texture->getID(),
            output->getHeight(),
            x,
            y);
    }

    renderer.shutdown();
    effect_executor.shutdown();
    composite_pass.shutdown();
    return pixel;
}

class MediaLayerRendererGlFixture : public animationapp_test::GlTestFixture {};

TEST_F(MediaLayerRendererGlFixture, Nv12UploadSamplesFullChromaPlaneAsLinearRgb) {
    // 4x4 luma plane filled with mid-gray Y=128, 2x2 chroma plane with V=255
    // (max red in the BT.709 matrix) at UV pixel (1, 0). The default
    // Unknown transfer applies the sRGB inverse so the stored value matches
    // the linear-RGB-throughout contract used by the rest of the renderer.
    //
    // For Y=128, U=128, V=128, BT.709 limited, the matrix output is
    // (0.511, 0.511, 0.511). sRGB inverse -> (0.230, 0.230, 0.230), encoded
    // to RGBA8 as ~58.
    //
    // For Y=128, U=128, V=255, R is clamped to 1.0 (sRGB inverse stays at
    // 1.0), G drops to ~0.001 (inverse -> ~0.0001), and B holds at ~0.511
    // (inverse -> 0.230). R encodes to 255, G to 0, B to ~58.
    AnimationAPP::DecodedVideoFrame frame;
    frame.width = 4;
    frame.height = 4;
    frame.has_yuv_planes = true;
    frame.color_range = AnimationAPP::MediaColorRange::Limited;
    frame.color_matrix = AnimationAPP::MediaColorMatrix::BT709;
    frame.color_transfer = AnimationAPP::MediaColorTransfer::Unknown;
    frame.plane_widths[0] = 4;
    frame.plane_heights[0] = 4;
    frame.plane_strides[0] = 4;
    frame.plane_widths[1] = 2;
    frame.plane_heights[1] = 2;
    frame.plane_strides[1] = 4;
    frame.plane_offsets[0] = 0u;
    frame.plane_offsets[1] = 16u;

    frame.plane_data.assign(16u, 128u);
    frame.plane_data.insert(
        frame.plane_data.end(),
        {
            128u, 128u, 128u, 255u,
            128u, 128u, 128u, 128u,
        });

    AnimationAPP::MediaFrameUploadCache cache;
    AnimationAPP::MediaFrameUploadKey key;
    key.source_id = "nv12_chroma_sampling";
    key.width = 4u;
    key.height = 4u;
    key.color_transfer = AnimationAPP::Nv12ColorTransfer::Unknown;
    const AnimationAPP::Framebuffer* framebuffer = nullptr;
    ASSERT_TRUE(cache.upload(key, frame, &framebuffer));
    ASSERT_NE(framebuffer, nullptr);
    ASSERT_TRUE(framebuffer->isValid());
    const AnimationAPP::Texture* texture = framebuffer->getColorTexture();
    ASSERT_NE(texture, nullptr);

    const std::array<unsigned char, 4u> top_left =
        animationapp_test::readTexturePixelTopLeft(
            texture->getID(), framebuffer->getHeight(), 0, 0);
    // Linear-space mid-gray after sRGB inverse, encoded to RGBA8.
    EXPECT_LT(top_left[0], 80u);
    EXPECT_LT(top_left[1], 80u);
    EXPECT_LT(top_left[2], 80u);

    const std::array<unsigned char, 4u> top_right =
        animationapp_test::readTexturePixelTopLeft(
            texture->getID(), framebuffer->getHeight(), 3, 0);
    EXPECT_GT(top_right[0], 190u);
    EXPECT_GT(static_cast<int>(top_right[0]), static_cast<int>(top_right[1]) + 40);
    EXPECT_GT(static_cast<int>(top_right[0]), static_cast<int>(top_right[2]) + 80);
}

// Helper that uploads a uniform Y=128, U=128, V=128 frame with the given
// transfer and returns the encoded 8-bit RGBA pixel at (0, 0). Used by the
// transfer-mode tests below.
static std::array<unsigned char, 4u> upload_uniform_gray_and_read(
    AnimationAPP::Nv12ColorTransfer transfer) {
    AnimationAPP::DecodedVideoFrame frame;
    frame.width = 4;
    frame.height = 4;
    frame.has_yuv_planes = true;
    frame.color_range = AnimationAPP::MediaColorRange::Limited;
    frame.color_matrix = AnimationAPP::MediaColorMatrix::BT709;
    frame.plane_widths[0] = 4;
    frame.plane_heights[0] = 4;
    frame.plane_strides[0] = 4;
    frame.plane_widths[1] = 2;
    frame.plane_heights[1] = 2;
    frame.plane_strides[1] = 4;
    frame.plane_offsets[0] = 0u;
    frame.plane_offsets[1] = 16u;
    frame.plane_data.assign(16u, 128u);
    frame.plane_data.insert(
        frame.plane_data.end(),
        {128u, 128u, 128u, 128u, 128u, 128u, 128u, 128u});

    AnimationAPP::MediaFrameUploadCache cache;
    AnimationAPP::MediaFrameUploadKey key;
    key.source_id = "nv12_transfer_" + std::to_string(static_cast<int>(transfer));
    key.width = 4u;
    key.height = 4u;
    key.color_transfer = transfer;
    const AnimationAPP::Framebuffer* framebuffer = nullptr;
    EXPECT_TRUE(cache.upload(key, frame, &framebuffer));
    EXPECT_NE(framebuffer, nullptr);
    if (!framebuffer || !framebuffer->isValid()) {
        return {0u, 0u, 0u, 0u};
    }
    const AnimationAPP::Texture* texture = framebuffer->getColorTexture();
    EXPECT_NE(texture, nullptr);
    if (!texture) {
        return {0u, 0u, 0u, 0u};
    }
    return animationapp_test::readTexturePixelTopLeft(
        texture->getID(),
        framebuffer->getHeight(),
        0,
        0);
}

TEST_F(MediaLayerRendererGlFixture, Nv12UploadSkipsInverseForLinearTransfer) {
    // Y=128, U=V=128, BT.709 limited. Matrix output is 0.511. With Linear
    // transfer no inverse is applied, so the value is stored as 0.511 in
    // RGBA8 = ~130. With any of the inverse modes it becomes ~0.228 linear,
    // encoded as ~58. The two cases are cleanly separable: 130 vs 58 is
    // well above the GL driver's rounding fuzz.
    const auto pixel = upload_uniform_gray_and_read(
        AnimationAPP::Nv12ColorTransfer::Linear);
    EXPECT_GT(pixel[0], 120u);
    EXPECT_LT(pixel[0], 145u);
    EXPECT_GT(pixel[1], 120u);
    EXPECT_LT(pixel[1], 145u);
    EXPECT_GT(pixel[2], 120u);
    EXPECT_LT(pixel[2], 145u);
}

TEST_F(MediaLayerRendererGlFixture, Nv12UploadAppliesSrgbInverseForSrgbTransfer) {
    // Same source, Srgb transfer. Matrix output 0.511, sRGB inverse ->
    // 0.228, encoded to ~58 in RGBA8.
    const auto pixel = upload_uniform_gray_and_read(
        AnimationAPP::Nv12ColorTransfer::Srgb);
    EXPECT_LT(pixel[0], 80u);
    EXPECT_LT(pixel[1], 80u);
    EXPECT_LT(pixel[2], 80u);
}

TEST_F(MediaLayerRendererGlFixture, Nv12UploadAppliesBt709InverseForBt709Transfer) {
    // Same source, Bt709 transfer. The mid-gray point 0.511 sits well
    // above both OETFs' knee (0.04045 for sRGB, 0.081 for BT.709), so the
    // two inverses converge to the same value here. We assert the
    // post-inverse value lands in the same band as the sRGB case.
    const auto pixel = upload_uniform_gray_and_read(
        AnimationAPP::Nv12ColorTransfer::Bt709);
    EXPECT_LT(pixel[0], 80u);
    EXPECT_LT(pixel[1], 80u);
    EXPECT_LT(pixel[2], 80u);
}

TEST_F(MediaLayerRendererGlFixture, Nv12UploadAppliesSrgbInverseForUnknownTransfer) {
    // The default behavior for a tagged source with no recognized OETF:
    // pick up the sRGB inverse as a best-effort fallback. This is what
    // untagged consumer content gets.
    const auto pixel = upload_uniform_gray_and_read(
        AnimationAPP::Nv12ColorTransfer::Unknown);
    EXPECT_LT(pixel[0], 80u);
    EXPECT_LT(pixel[1], 80u);
    EXPECT_LT(pixel[2], 80u);
}

TEST_F(MediaLayerRendererGlFixture, StaticImageLayerCompositesThroughCompositionRenderer) {
    const fs::path folder = unique_folder("media_layer_renderer_static");
    fs::remove_all(folder);
    fs::create_directories(folder);
    const fs::path file = folder / "still.png";
    ASSERT_FALSE(write_png(file, make_solid(8, 6, 200u, 40u, 20u)).empty());

    AnimationAPP::ProjectDocument document;
    AnimationAPP::Composition composition = make_composition(8u, 6u, 8u);
    composition.layers.push_back(make_media_layer(
        AnimationAPP::MediaSourceType::StaticImage,
        AnimationAPP::AssetURI{
            AnimationAPP::AssetScheme::File,
            file.generic_string()}
            .toString(),
        8u,
        6u));
    document.compositions.push_back(composition);

    const std::array<unsigned char, 4u> pixel =
        render_pixel(document, composition.id, AnimationAPP::FrameTime{0}, 3, 2);
    EXPECT_GT(pixel[0], 140u);
    EXPECT_LT(pixel[1], 16u);
    EXPECT_LT(pixel[2], 8u);
    EXPECT_GT(pixel[3], 240u);

    std::error_code ec;
    fs::remove_all(folder, ec);
}

TEST_F(MediaLayerRendererGlFixture, StaticImageLayerMaskSourceFollowsSelectionAndVisibilityContract) {
    const fs::path folder = unique_folder("media_layer_renderer_mask");
    fs::remove_all(folder);
    fs::create_directories(folder);
    const fs::path file = folder / "still.png";
    ASSERT_FALSE(write_png(file, make_solid(8, 6, 200u, 40u, 20u)).empty());

    AnimationAPP::ProjectDocument document;
    AnimationAPP::Composition composition = make_composition(8u, 6u, 8u);
    AnimationAPP::Layer media_layer = make_media_layer(
        AnimationAPP::MediaSourceType::StaticImage,
        AnimationAPP::AssetURI{
            AnimationAPP::AssetScheme::File,
            file.generic_string()}
            .toString(),
        8u,
        6u);
    media_layer.id = 11u;
    composition.layers.push_back(media_layer);
    composition.layers.push_back(make_raster_mask_layer(12u, 8u, 6u, true));
    document.compositions.push_back(composition);
    ASSERT_TRUE(AnimationAPP::add_layer_mask(
        document,
        composition.id,
        11u,
        12u,
        0u,
        nullptr));

    std::vector<AnimationAPP::RasterLayerRuntimeState> runtime_states(1);
    runtime_states[0].drawing_id = 1u;
    runtime_states[0].width = 8u;
    runtime_states[0].height = 6u;
    runtime_states[0].paint_workspace = make_left_half_alpha_mask(8, 6);
    std::vector<AnimationAPP::RasterLayerBinding> bindings = {
        AnimationAPP::RasterLayerBinding{composition.id, 12u, 1u, 0u},
    };
    AnimationAPP::RasterLayerRuntimeLookup lookup{&bindings, &runtime_states};

    const auto add_left =
        render_pixel(document, composition.id, AnimationAPP::FrameTime{0}, 1, 2, &lookup);
    const auto add_right =
        render_pixel(document, composition.id, AnimationAPP::FrameTime{0}, 6, 2, &lookup);
    EXPECT_GT(add_left[0], 140u);
    EXPECT_GT(add_left[3], 240u);
    EXPECT_LT(add_left[1], 16u);
    EXPECT_LT(add_left[2], 8u);
    EXPECT_LT(add_right[3], 16u);

    ASSERT_FALSE(document.compositions.empty());
    ASSERT_FALSE(document.compositions[0].layers.empty());
    ASSERT_FALSE(document.compositions[0].layers[0].masks.empty());
    document.compositions[0].layers[0].masks[0].inverted = true;
    const auto inverted_left =
        render_pixel(document, composition.id, AnimationAPP::FrameTime{0}, 1, 2, &lookup);
    const auto inverted_right =
        render_pixel(document, composition.id, AnimationAPP::FrameTime{0}, 6, 2, &lookup);
    EXPECT_LT(inverted_left[3], 16u);
    EXPECT_GT(inverted_right[0], 140u);
    EXPECT_GT(inverted_right[3], 240u);

    document.compositions[0].layers[0].masks[0].inverted = false;
    document.compositions[0].layers[0].masks[0].mode =
        AnimationAPP::LayerMaskMode::Subtract;
    const auto subtract_left =
        render_pixel(document, composition.id, AnimationAPP::FrameTime{0}, 1, 2, &lookup);
    const auto subtract_right =
        render_pixel(document, composition.id, AnimationAPP::FrameTime{0}, 6, 2, &lookup);
    EXPECT_LT(subtract_left[3], 16u);
    EXPECT_GT(subtract_right[0], 140u);
    EXPECT_GT(subtract_right[3], 240u);

    document.compositions[0].active_layer_id = 12u;
    document.compositions[0].layers[0].masks[0].mode =
        AnimationAPP::LayerMaskMode::Add;
    const auto selected_source_left =
        render_pixel(document, composition.id, AnimationAPP::FrameTime{0}, 1, 2, &lookup);
    const auto selected_source_right =
        render_pixel(document, composition.id, AnimationAPP::FrameTime{0}, 6, 2, &lookup);
    EXPECT_LT(selected_source_left[0], 16u);
    EXPECT_LT(selected_source_left[1], 16u);
    EXPECT_LT(selected_source_left[2], 16u);
    EXPECT_GT(selected_source_left[3], 240u);
    EXPECT_GT(selected_source_right[0], 140u);
    EXPECT_GT(selected_source_right[3], 240u);

    document.compositions[0].active_layer_id = 0u;
    document.compositions[0].layers[1].visible = false;
    const auto hidden_source_left =
        render_pixel(document, composition.id, AnimationAPP::FrameTime{0}, 1, 2, &lookup);
    const auto hidden_source_right =
        render_pixel(document, composition.id, AnimationAPP::FrameTime{0}, 6, 2, &lookup);
    EXPECT_GT(hidden_source_left[0], 140u);
    EXPECT_GT(hidden_source_left[3], 240u);
    EXPECT_GT(hidden_source_right[0], 140u);
    EXPECT_GT(hidden_source_right[3], 240u);

    std::error_code ec;
    fs::remove_all(folder, ec);
}

TEST_F(MediaLayerRendererGlFixture, ImageSequenceLayerUsesRequestedFrame) {
    const fs::path folder = unique_folder("media_layer_renderer_sequence");
    fs::remove_all(folder);
    fs::create_directories(folder);
    ASSERT_FALSE(write_png(folder / "shot_0000.png", make_solid(8, 6, 20u, 30u, 40u)).empty());
    ASSERT_FALSE(write_png(folder / "shot_0001.png", make_solid(8, 6, 120u, 60u, 40u)).empty());
    ASSERT_FALSE(write_png(folder / "shot_0002.png", make_solid(8, 6, 220u, 90u, 40u)).empty());

    AnimationAPP::Layer layer = make_media_layer(
        AnimationAPP::MediaSourceType::ImageSequence,
        AnimationAPP::AssetURI{
            AnimationAPP::AssetScheme::File,
            (folder / "shot_0000.png").generic_string()}
            .toString(),
        8u,
        6u);
    layer.content.media.sequence_entries = {
        AnimationAPP::AssetURI{
            AnimationAPP::AssetScheme::File,
            (folder / "shot_0000.png").generic_string()}
            .toString(),
        AnimationAPP::AssetURI{
            AnimationAPP::AssetScheme::File,
            (folder / "shot_0001.png").generic_string()}
            .toString(),
        AnimationAPP::AssetURI{
            AnimationAPP::AssetScheme::File,
            (folder / "shot_0002.png").generic_string()}
            .toString(),
    };
    layer.content.media.source_out_frame_exclusive = 3;
    layer.content.media.duration_frames = 3u;

    AnimationAPP::ProjectDocument document;
    AnimationAPP::Composition composition = make_composition(8u, 6u, 8u);
    composition.layers.push_back(layer);
    document.compositions.push_back(composition);

    const std::array<unsigned char, 4u> pixel =
        render_pixel(document, composition.id, AnimationAPP::FrameTime{2}, 2, 2);
    EXPECT_GT(pixel[0], 170u);
    EXPECT_GT(pixel[1], 20u);
    EXPECT_LT(pixel[1], 40u);
    EXPECT_LT(pixel[2], 16u);

    std::error_code ec;
    fs::remove_all(folder, ec);
}

TEST_F(MediaLayerRendererGlFixture, VideoLayerUsesRequestedTimelineFrame) {
    const fs::path folder = unique_folder("media_layer_renderer_video");
    fs::remove_all(folder);
    fs::create_directories(folder);
    const fs::path file = folder / "clip.mp4";
    ASSERT_TRUE(write_h264_test_video(file));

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

    AnimationAPP::ProjectDocument document;
    AnimationAPP::Composition composition = make_composition(64u, 48u, 16u);
    composition.layers.push_back(layer);
    document.compositions.push_back(composition);

    const std::array<unsigned char, 4u> pixel =
        render_pixel(
            document,
            composition.id,
            AnimationAPP::FrameTime{6},
            4,
            4,
            nullptr,
            true);
    EXPECT_GT(pixel[0], 5u);
    EXPECT_GT(pixel[1], 5u);
    EXPECT_GT(pixel[2], 8u);
    EXPECT_LT(pixel[0], 48u);
    EXPECT_LT(pixel[1], 48u);
    EXPECT_LT(pixel[2], 48u);
    EXPECT_GT(pixel[3], 240u);

    std::error_code ec;
    fs::remove_all(folder, ec);
}

TEST_F(MediaLayerRendererGlFixture, MediaLayerEffectsRunOnRenderedSource) {
    const fs::path folder = unique_folder("media_layer_renderer_effect");
    fs::remove_all(folder);
    fs::create_directories(folder);
    const fs::path file = folder / "white.png";
    ASSERT_FALSE(write_png(file, make_solid(8, 6, 255u, 255u, 255u)).empty());

    AnimationAPP::Layer layer = make_media_layer(
        AnimationAPP::MediaSourceType::StaticImage,
        AnimationAPP::AssetURI{
            AnimationAPP::AssetScheme::File,
            file.generic_string()}
            .toString(),
        8u,
        6u);
    AnimationAPP::Effect effect =
        make_color_multiply_effect(0.15f, 0.55f, 0.95f, 1.0f);
    layer.effect_stack.add(effect);

    AnimationAPP::ProjectDocument document;
    AnimationAPP::Composition composition = make_composition(8u, 6u, 8u);
    composition.layers.push_back(layer);
    document.compositions.push_back(composition);

    AnimationAPP::EffectPackageIndex effect_package_index =
        animationapp_test::make_effect_package_index();
    const std::array<unsigned char, 4u> pixel =
        render_pixel(
            document,
            composition.id,
            AnimationAPP::FrameTime{0},
            3,
            2,
            nullptr,
            false,
            &effect_package_index);
    EXPECT_LT(pixel[0], 90u);
    EXPECT_GT(pixel[1], 80u);
    EXPECT_GT(pixel[2], 160u);
    EXPECT_GT(pixel[3], 240u);

    std::error_code ec;
    fs::remove_all(folder, ec);
}

TEST_F(MediaLayerRendererGlFixture, MediaLayerFastBlurSoftensRenderedSource) {
    const fs::path folder = unique_folder("media_layer_renderer_blur");
    fs::remove_all(folder);
    fs::create_directories(folder);
    const fs::path file = folder / "impulse.png";
    ASSERT_FALSE(write_png(file, make_impulse(9, 9, 0u, 255u)).empty());

    AnimationAPP::Layer layer = make_media_layer(
        AnimationAPP::MediaSourceType::StaticImage,
        AnimationAPP::AssetURI{
            AnimationAPP::AssetScheme::File,
            file.generic_string()}
            .toString(),
        9u,
        9u);
    AnimationAPP::Effect effect = make_fast_blur_effect(2.0f, 2.0f, true, 1.0f);
    layer.effect_stack.add(effect);

    AnimationAPP::ProjectDocument document;
    AnimationAPP::Composition composition = make_composition(9u, 9u, 8u);
    composition.layers.push_back(layer);
    document.compositions.push_back(composition);

    AnimationAPP::EffectPackageIndex effect_package_index =
        animationapp_test::make_effect_package_index();
    const std::array<unsigned char, 4u> center =
        render_pixel(
            document,
            composition.id,
            AnimationAPP::FrameTime{0},
            4,
            4,
            nullptr,
            false,
            &effect_package_index);
    const std::array<unsigned char, 4u> neighbor =
        render_pixel(
            document,
            composition.id,
            AnimationAPP::FrameTime{0},
            5,
            4,
            nullptr,
            false,
            &effect_package_index);
    EXPECT_LT(center[0], 255u);
    EXPECT_GT(center[0], neighbor[0]);
    EXPECT_GT(neighbor[0], 0u);
    EXPECT_GT(neighbor[3], 0u);

    std::error_code ec;
    fs::remove_all(folder, ec);
}

TEST_F(MediaLayerRendererGlFixture, MissingMediaLayerSkipsWithoutAbortingComposition) {
    AnimationAPP::ProjectDocument document;
    AnimationAPP::Composition composition = make_composition(8u, 6u, 8u);
    composition.layers.push_back(make_media_layer(
        AnimationAPP::MediaSourceType::StaticImage,
        "file:///D:/missing/still.png",
        8u,
        6u));
    document.compositions.push_back(composition);

    const std::array<unsigned char, 4u> pixel =
        render_pixel(document, composition.id, AnimationAPP::FrameTime{0}, 3, 2);
    EXPECT_EQ(pixel[0], 0u);
    EXPECT_EQ(pixel[1], 0u);
    EXPECT_EQ(pixel[2], 0u);
    EXPECT_EQ(pixel[3], 0u);
}

TEST_F(MediaLayerRendererGlFixture, CompositionPrefixRenderIncludesMediaLayerBelowActive) {
    const fs::path folder = unique_folder("media_layer_renderer_prefix");
    fs::remove_all(folder);
    fs::create_directories(folder);
    const fs::path file = folder / "below.png";
    ASSERT_FALSE(write_png(file, make_solid(8, 6, 200u, 40u, 20u)).empty());

    AnimationAPP::LayerCompositePass composite_pass;
    ASSERT_TRUE(composite_pass.initialize());
    AnimationAPP::EffectExecutor effect_executor;
    ASSERT_TRUE(effect_executor.initialize());
    AnimationAPP::CompositionRenderer renderer(&composite_pass, &effect_executor);
    ASSERT_TRUE(renderer.initialize());

    AnimationAPP::ProjectDocument document;
    AnimationAPP::Composition composition = make_composition(8u, 6u, 8u);
    AnimationAPP::Layer media_layer = make_media_layer(
        AnimationAPP::MediaSourceType::StaticImage,
        AnimationAPP::AssetURI{
            AnimationAPP::AssetScheme::File,
            file.generic_string()}
            .toString(),
        8u,
        6u);
    AnimationAPP::Layer raster_layer;
    raster_layer.id = 22u;
    raster_layer.kind = AnimationAPP::LayerKind::Raster;
    raster_layer.visible = true;
    raster_layer.frame_range.start_frame = 0;
    raster_layer.frame_range.end_frame_exclusive = 8;
    composition.layers.push_back(media_layer);
    composition.layers.push_back(raster_layer);
    document.compositions.push_back(composition);

    AnimationAPP::Framebuffer prefix_target;
    ASSERT_TRUE(prefix_target.create(
        "phase15_prefix_underlay",
        AnimationAPP::make_linear_canvas_desc(8, 6)));
    ASSERT_TRUE(AnimationAPP::ensure_framebuffer_target(
        prefix_target,
        "phase15_prefix_underlay",
        AnimationAPP::make_linear_canvas_desc(8, 6)));
    AnimationAPP::GlHelpers::clearFramebuffer(
        prefix_target,
        0.0f,
        0.0f,
        0.0f,
        0.0f);

    const AnimationAPP::RasterLayerRuntimeLookup runtime_lookup{};
    ASSERT_TRUE(renderer.renderCompositionPrefixToTarget(
        document,
        composition.id,
        runtime_lookup,
        AnimationAPP::FrameTime{0},
        /*layer_end_exclusive=*/1u,
        prefix_target));

    const AnimationAPP::Texture* texture = prefix_target.getColorTexture();
    ASSERT_NE(texture, nullptr);
    const std::array<unsigned char, 4u> below_pixel =
        animationapp_test::readTexturePixelTopLeft(
        texture->getID(),
        prefix_target.getHeight(),
        3,
        2);
    EXPECT_GT(below_pixel[0], 140u);
    EXPECT_LT(below_pixel[1], 16u);
    EXPECT_LT(below_pixel[2], 8u);
    EXPECT_GT(below_pixel[3], 240u);

    renderer.shutdown();
    effect_executor.shutdown();
    composite_pass.shutdown();

    std::error_code ec;
    fs::remove_all(folder, ec);
}

TEST_F(MediaLayerRendererGlFixture, CompositionPrefixRenderRespectsTransformedMediaLayer) {
    const fs::path folder = unique_folder("media_layer_renderer_prefix_transform");
    fs::remove_all(folder);
    fs::create_directories(folder);
    const fs::path file = folder / "still.png";
    ASSERT_FALSE(write_png(file, make_solid(2, 2, 20u, 220u, 60u)).empty());

    AnimationAPP::LayerCompositePass composite_pass;
    ASSERT_TRUE(composite_pass.initialize());
    AnimationAPP::EffectExecutor effect_executor;
    ASSERT_TRUE(effect_executor.initialize());
    AnimationAPP::CompositionRenderer renderer(&composite_pass, &effect_executor);
    ASSERT_TRUE(renderer.initialize());

    AnimationAPP::ProjectDocument document;
    AnimationAPP::Composition composition = make_composition(8u, 8u, 8u);
    AnimationAPP::Layer media_layer = make_media_layer(
        AnimationAPP::MediaSourceType::StaticImage,
        AnimationAPP::AssetURI{
            AnimationAPP::AssetScheme::File,
            file.generic_string()}
            .toString(),
        2u,
        2u);
    media_layer.transform.scale[0] = 2.0f;
    media_layer.transform.scale[1] = 2.0f;
    // Composition center: (3, 3) for an 8x8. Scaled 2x source (now 4x4)
    // lands at composition pixels (1, 1) through (4, 4).
    media_layer.transform.position[0] = -2.0f;
    media_layer.transform.position[1] = -2.0f;
    composition.layers.push_back(media_layer);
    document.compositions.push_back(composition);

    AnimationAPP::Framebuffer prefix_target;
    ASSERT_TRUE(prefix_target.create(
        "phase15_prefix_transform_underlay",
        AnimationAPP::make_linear_canvas_desc(8, 8)));
    ASSERT_TRUE(AnimationAPP::ensure_framebuffer_target(
        prefix_target,
        "phase15_prefix_transform_underlay",
        AnimationAPP::make_linear_canvas_desc(8, 8)));
    AnimationAPP::GlHelpers::clearFramebuffer(
        prefix_target,
        0.0f,
        0.0f,
        0.0f,
        0.0f);

    const AnimationAPP::RasterLayerRuntimeLookup runtime_lookup{};
    ASSERT_TRUE(renderer.renderCompositionPrefixToTarget(
        document,
        composition.id,
        runtime_lookup,
        AnimationAPP::FrameTime{0},
        /*layer_end_exclusive=*/composition.layers.size(),
        prefix_target));

    const AnimationAPP::Texture* texture = prefix_target.getColorTexture();
    ASSERT_NE(texture, nullptr);
    const std::array<unsigned char, 4u> inside_pixel =
        animationapp_test::readTexturePixelTopLeft(
        texture->getID(),
        prefix_target.getHeight(),
        2,
        2);
    EXPECT_LT(inside_pixel[0], 60u);
    EXPECT_GT(inside_pixel[1], 180u);
    EXPECT_LT(inside_pixel[2], 100u);
    EXPECT_GT(inside_pixel[3], 240u);

    const std::array<unsigned char, 4u> outside_pixel =
        animationapp_test::readTexturePixelTopLeft(
        texture->getID(),
        prefix_target.getHeight(),
        7,
        7);
    EXPECT_EQ(outside_pixel[0], 0u);
    EXPECT_EQ(outside_pixel[1], 0u);
    EXPECT_EQ(outside_pixel[2], 0u);
    EXPECT_EQ(outside_pixel[3], 0u);

    renderer.shutdown();
    effect_executor.shutdown();
    composite_pass.shutdown();

    std::error_code ec;
    fs::remove_all(folder, ec);
}

} // namespace
