#include "rendering/media/media_source_resolver.h"
#include "test_image_write.h"

#include "io/media/media_importer.h"

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>

namespace {

namespace fs = std::filesystem;

AnimationAPP::Composition make_composition(
    std::uint32_t fps_num,
    std::uint32_t fps_den) {
    AnimationAPP::Composition composition;
    composition.id = 1u;
    composition.width = 1920u;
    composition.height = 1080u;
    composition.duration_frames = 240u;
    composition.fps_num = fps_num;
    composition.fps_den = fps_den;
    return composition;
}

AnimationAPP::Layer make_media_layer() {
    AnimationAPP::Layer layer;
    layer.id = 9u;
    layer.kind = AnimationAPP::LayerKind::Media;
    layer.visible = true;
    layer.opacity = 1.0f;
    layer.frame_range.start_frame = 10;
    layer.frame_range.end_frame_exclusive = 110;
    layer.content.media.primary_uri = "file:///D:/missing/clip.mov";
    layer.content.media.width = 640u;
    layer.content.media.height = 360u;
    layer.content.media.duration_frames = 100u;
    layer.content.media.source_in_frame = 0;
    layer.content.media.source_out_frame_exclusive = 100;
    layer.content.media.source_in_seconds = 0.0;
    layer.content.media.source_out_seconds = 100.0 / 24.0;
    layer.content.media.playback_rate = 1.0f;
    layer.content.media.alpha_mode = AnimationAPP::MediaAlphaMode::Straight;
    return layer;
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

fs::path unique_folder(const char* stem) {
    const auto stamp = static_cast<unsigned long long>(
        std::chrono::steady_clock::now().time_since_epoch().count());
    return fs::temp_directory_path() /
           (std::string(stem) + "_" + std::to_string(stamp));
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

TEST(MediaSourceResolverTest, MapPreserveSourceTimingUsesCompositionSeconds) {
    AnimationAPP::Composition composition = make_composition(24u, 1u);
    AnimationAPP::Layer layer = make_media_layer();
    AnimationAPP::MediaLayerContent& media = layer.content.media;
    media.source_type = AnimationAPP::MediaSourceType::Video;
    media.source_fps_num = 12u;
    media.source_fps_den = 1u;
    media.source_in_seconds = 0.5;
    media.source_out_seconds = 10.0;
    media.timing_mode = AnimationAPP::MediaTimingMode::PreserveSourceTiming;

    AnimationAPP::MediaFrameRequest request;
    ASSERT_TRUE(AnimationAPP::map_media_frame_request(
        composition,
        layer,
        media,
        AnimationAPP::FrameTime{34},
        &request));
    EXPECT_EQ(
        request.sampling_mode,
        AnimationAPP::MediaFrameSamplingMode::SourceSeconds);
    EXPECT_NEAR(request.source_seconds, 1.5, 1e-6);
    EXPECT_EQ(request.source_frame_index, 18);
    EXPECT_EQ(request.cache_time_units, 18);
}

TEST(MediaSourceResolverTest, MapPreserveSourceTimingBucketsRepeatedVideoSamples) {
    AnimationAPP::Composition composition = make_composition(24u, 1u);
    AnimationAPP::Layer layer = make_media_layer();
    AnimationAPP::MediaLayerContent& media = layer.content.media;
    media.source_type = AnimationAPP::MediaSourceType::Video;
    media.source_fps_num = 12u;
    media.source_fps_den = 1u;
    media.source_in_seconds = 0.0;
    media.source_out_seconds = 10.0;
    media.timing_mode = AnimationAPP::MediaTimingMode::PreserveSourceTiming;

    AnimationAPP::MediaFrameRequest first;
    ASSERT_TRUE(AnimationAPP::map_media_frame_request(
        composition,
        layer,
        media,
        AnimationAPP::FrameTime{10},
        &first));
    AnimationAPP::MediaFrameRequest second;
    ASSERT_TRUE(AnimationAPP::map_media_frame_request(
        composition,
        layer,
        media,
        AnimationAPP::FrameTime{11},
        &second));

    EXPECT_EQ(first.sampling_mode, AnimationAPP::MediaFrameSamplingMode::SourceSeconds);
    EXPECT_EQ(second.sampling_mode, AnimationAPP::MediaFrameSamplingMode::SourceSeconds);
    EXPECT_NE(first.source_seconds, second.source_seconds);
    EXPECT_EQ(first.source_frame_index, second.source_frame_index);
    EXPECT_EQ(first.cache_time_units, second.cache_time_units);
}

TEST(MediaSourceResolverTest, SixtyFpsCompositionBucketsThirtyFpsVideoSamples) {
    AnimationAPP::Composition composition = make_composition(60u, 1u);
    AnimationAPP::Layer layer = make_media_layer();
    layer.frame_range.start_frame = 0;
    layer.frame_range.end_frame_exclusive = 120;
    AnimationAPP::MediaLayerContent& media = layer.content.media;
    media.source_type = AnimationAPP::MediaSourceType::Video;
    media.source_fps_num = 30u;
    media.source_fps_den = 1u;
    media.source_in_seconds = 0.0;
    media.source_out_seconds = 4.0;
    media.source_in_frame = 0;
    media.source_out_frame_exclusive = 120;
    media.timing_mode = AnimationAPP::MediaTimingMode::PreserveSourceTiming;

    AnimationAPP::MediaFrameRequest first;
    ASSERT_TRUE(AnimationAPP::map_media_frame_request(
        composition,
        layer,
        media,
        AnimationAPP::FrameTime{0},
        &first));
    AnimationAPP::MediaFrameRequest second;
    ASSERT_TRUE(AnimationAPP::map_media_frame_request(
        composition,
        layer,
        media,
        AnimationAPP::FrameTime{1},
        &second));
    AnimationAPP::MediaFrameRequest third;
    ASSERT_TRUE(AnimationAPP::map_media_frame_request(
        composition,
        layer,
        media,
        AnimationAPP::FrameTime{2},
        &third));

    EXPECT_EQ(first.source_frame_index, 0);
    EXPECT_EQ(second.source_frame_index, 0);
    EXPECT_EQ(third.source_frame_index, 1);
    EXPECT_EQ(first.cache_time_units, second.cache_time_units);
    EXPECT_NE(second.cache_time_units, third.cache_time_units);
}

TEST(MediaSourceResolverTest, MapUseCompositionFpsUsesLayerFrameOffsets) {
    AnimationAPP::Composition composition = make_composition(24u, 1u);
    AnimationAPP::Layer layer = make_media_layer();
    AnimationAPP::MediaLayerContent& media = layer.content.media;
    media.source_type = AnimationAPP::MediaSourceType::ImageSequence;
    media.timing_mode = AnimationAPP::MediaTimingMode::UseCompositionFps;

    AnimationAPP::MediaFrameRequest request;
    ASSERT_TRUE(AnimationAPP::map_media_frame_request(
        composition,
        layer,
        media,
        AnimationAPP::FrameTime{22},
        &request));
    EXPECT_EQ(
        request.sampling_mode,
        AnimationAPP::MediaFrameSamplingMode::SourceFrameIndex);
    EXPECT_EQ(request.source_frame_index, 12);
}

TEST(MediaSourceResolverTest, MapInterpretAsFpsScalesByInterpretRate) {
    AnimationAPP::Composition composition = make_composition(24u, 1u);
    AnimationAPP::Layer layer = make_media_layer();
    AnimationAPP::MediaLayerContent& media = layer.content.media;
    media.source_type = AnimationAPP::MediaSourceType::ImageSequence;
    media.timing_mode = AnimationAPP::MediaTimingMode::InterpretAsFps;
    media.interpret_fps_num = 12u;
    media.interpret_fps_den = 1u;

    AnimationAPP::MediaFrameRequest request;
    ASSERT_TRUE(AnimationAPP::map_media_frame_request(
        composition,
        layer,
        media,
        AnimationAPP::FrameTime{34},
        &request));
    EXPECT_EQ(request.source_frame_index, 12);
}

TEST(MediaSourceResolverTest, MapStretchToLayerRangeSpansEntireSourceRange) {
    AnimationAPP::Composition composition = make_composition(24u, 1u);
    AnimationAPP::Layer layer = make_media_layer();
    layer.frame_range.start_frame = 0;
    layer.frame_range.end_frame_exclusive = 10;
    AnimationAPP::MediaLayerContent& media = layer.content.media;
    media.source_type = AnimationAPP::MediaSourceType::ImageSequence;
    media.timing_mode = AnimationAPP::MediaTimingMode::StretchToLayerRange;
    media.source_in_frame = 100;
    media.source_out_frame_exclusive = 200;
    media.source_out_seconds = 4.0;

    AnimationAPP::MediaFrameRequest request;
    ASSERT_TRUE(AnimationAPP::map_media_frame_request(
        composition,
        layer,
        media,
        AnimationAPP::FrameTime{9},
        &request));
    EXPECT_EQ(request.source_frame_index, 190);
}

TEST(MediaSourceResolverTest, ResolveLayerReturnsMissingSourceStatus) {
    AnimationAPP::Composition composition = make_composition(24u, 1u);
    AnimationAPP::Layer layer = make_media_layer();
    AnimationAPP::MediaLayerContent& media = layer.content.media;
    media.source_type = AnimationAPP::MediaSourceType::StaticImage;
    media.timing_mode = AnimationAPP::MediaTimingMode::UseCompositionFps;

    AnimationAPP::MediaSourceResolver resolver;
    AnimationAPP::MediaLayerSourceResult result;
    ASSERT_TRUE(resolver.resolveLayer(
        composition,
        layer,
        AnimationAPP::FrameTime{10},
        &result));
    EXPECT_EQ(result.layer, &layer);
    EXPECT_EQ(
        result.status,
        AnimationAPP::MediaLayerRuntimeStatus::MissingSource);
    EXPECT_FALSE(result.status_detail.empty());
}

TEST(MediaSourceResolverTest, ResolveLayerSequenceCarriesSampleSourceForRequestedFrame) {
    const fs::path folder = unique_folder("media_source_resolver_core_sequence");
    fs::remove_all(folder);
    fs::create_directories(folder);
    const fs::path frame0 = folder / "shot_0000.png";
    const fs::path frame1 = folder / "shot_0001.png";
    const fs::path frame2 = folder / "shot_0002.png";
    ASSERT_FALSE(write_png(frame0, make_solid(8, 6, 20u, 30u, 40u)).empty());
    ASSERT_FALSE(write_png(frame1, make_solid(8, 6, 40u, 50u, 60u)).empty());
    ASSERT_FALSE(write_png(frame2, make_solid(8, 6, 60u, 70u, 80u)).empty());

    AnimationAPP::Composition composition = make_composition(24u, 1u);
    AnimationAPP::Layer layer = make_media_layer();
    AnimationAPP::MediaLayerContent& media = layer.content.media;
    media.source_type = AnimationAPP::MediaSourceType::ImageSequence;
    media.primary_uri =
        AnimationAPP::AssetURI{
            AnimationAPP::AssetScheme::File,
            frame0.generic_string()}
            .toString();
    media.sequence_entries = {
        AnimationAPP::AssetURI{
            AnimationAPP::AssetScheme::File,
            frame0.generic_string()}
            .toString(),
        AnimationAPP::AssetURI{
            AnimationAPP::AssetScheme::File,
            frame1.generic_string()}
            .toString(),
        AnimationAPP::AssetURI{
            AnimationAPP::AssetScheme::File,
            frame2.generic_string()}
            .toString(),
    };
    media.source_out_frame_exclusive = 3;
    media.duration_frames = 3u;
    media.source_revision = 99u;
    media.timing_mode = AnimationAPP::MediaTimingMode::UseCompositionFps;

    AnimationAPP::MediaSourceResolver resolver;
    AnimationAPP::MediaLayerSourceResult result;
    ASSERT_TRUE(resolver.resolveLayer(
        composition,
        layer,
        AnimationAPP::FrameTime{12},
        &result));
    ASSERT_EQ(result.status, AnimationAPP::MediaLayerRuntimeStatus::Ready);
    EXPECT_EQ(result.frame_request.source_frame_index, 2);
    EXPECT_EQ(
        result.sample_source_id,
        media.sequence_entries[2]);
    EXPECT_EQ(
        fs::path(result.sample_resolved_path).filename().string(),
        "shot_0002.png");
    EXPECT_NE(result.sample_source_revision, 0u);

    std::error_code ec;
    fs::remove_all(folder, ec);
}

TEST(MediaSourceResolverTest, ResolveLayerRevalidatesVisibleLocalSource) {
    const fs::path folder = unique_folder("media_source_resolver_revalidate");
    fs::remove_all(folder);
    fs::create_directories(folder);
    const fs::path file = folder / "still.png";
    ASSERT_FALSE(write_png(file, make_solid(8, 6, 20u, 30u, 40u)).empty());

    AnimationAPP::Composition composition = make_composition(24u, 1u);
    AnimationAPP::Layer layer = make_media_layer();
    AnimationAPP::MediaLayerContent& media = layer.content.media;
    media.source_type = AnimationAPP::MediaSourceType::StaticImage;
    media.primary_uri =
        AnimationAPP::AssetURI{
            AnimationAPP::AssetScheme::File,
            file.generic_string()}
            .toString();
    media.width = 8u;
    media.height = 6u;
    media.source_revision = 7u;
    media.timing_mode = AnimationAPP::MediaTimingMode::UseCompositionFps;

    AnimationAPP::MediaSourceResolver resolver;
    AnimationAPP::MediaLayerSourceResult result;
    ASSERT_TRUE(resolver.resolveLayer(
        composition,
        layer,
        AnimationAPP::FrameTime{10},
        &result));
    ASSERT_EQ(result.status, AnimationAPP::MediaLayerRuntimeStatus::Ready);
    const std::uint64_t first_revision = result.source_revision;
    ASSERT_NE(first_revision, 0u);

    ASSERT_FALSE(write_png(file, make_solid(16, 6, 60u, 70u, 80u)).empty());
    for (int i = 0; i < 60; ++i) {
        ASSERT_TRUE(resolver.resolveLayer(
            composition,
            layer,
            AnimationAPP::FrameTime{10},
            &result));
    }
    EXPECT_EQ(result.status, AnimationAPP::MediaLayerRuntimeStatus::Ready);
    EXPECT_NE(result.source_revision, first_revision);

    std::error_code ec;
    fs::remove_all(folder, ec);
}

TEST(MediaSourceResolverTest, ResolveLayerPreservesPlusInLocalFileUriPath) {
    const fs::path folder = unique_folder("media_source_resolver_plus");
    fs::remove_all(folder);
    const fs::path nested = folder / "4K Video Downloader+";
    fs::create_directories(nested);
    const fs::path file = nested / "Starship Velociraptor.png";
    ASSERT_FALSE(write_png(file, make_solid(8, 6, 20u, 30u, 40u)).empty());

    AnimationAPP::Composition composition = make_composition(24u, 1u);
    AnimationAPP::Layer layer = make_media_layer();
    AnimationAPP::MediaLayerContent& media = layer.content.media;
    media.source_type = AnimationAPP::MediaSourceType::StaticImage;
    media.primary_uri =
        AnimationAPP::AssetURI{
            AnimationAPP::AssetScheme::File,
            file.generic_string()}
            .toString();
    media.width = 8u;
    media.height = 6u;
    media.source_revision = 11u;
    media.timing_mode = AnimationAPP::MediaTimingMode::UseCompositionFps;

    AnimationAPP::MediaSourceResolver resolver;
    AnimationAPP::MediaLayerSourceResult result;
    ASSERT_TRUE(resolver.resolveLayer(
        composition,
        layer,
        AnimationAPP::FrameTime{10},
        &result));
    ASSERT_EQ(result.status, AnimationAPP::MediaLayerRuntimeStatus::Ready);
    EXPECT_NE(result.resolved_path.find('+'), std::string::npos);
    EXPECT_EQ(
        fs::path(result.resolved_path).filename().string(),
        "Starship Velociraptor.png");

    std::error_code ec;
    fs::remove_all(folder, ec);
}

} // namespace
