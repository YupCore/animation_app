#include "rendering/media/media_source_resolver.h"

#include <gtest/gtest.h>

namespace {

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

} // namespace
