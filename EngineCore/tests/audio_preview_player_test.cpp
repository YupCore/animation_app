#include "audio/audio_preview_player.h"
#include "assets/asset_uri.h"
#include "project/project_document.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <vector>

namespace {

constexpr double kTwoPi = 6.28318530717958647692;

std::filesystem::path unique_audio_file_path(const char* tag)
{
    const auto stamp = static_cast<unsigned long long>(
        std::chrono::steady_clock::now().time_since_epoch().count());
    return std::filesystem::temp_directory_path() /
        (std::string("animationapp_audio_preview_") + tag + "_" +
         std::to_string(stamp) + ".wav");
}

template <typename SampleFn>
bool write_test_wav_file(
    const std::filesystem::path& path,
    std::uint32_t frame_count,
    SampleFn sample_fn)
{
    constexpr std::uint32_t kSampleRate = 48000u;
    constexpr std::uint16_t kChannels = 2u;
    constexpr std::uint16_t kBitsPerSample = 16u;

    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        return false;
    }

    const std::uint32_t data_bytes =
        frame_count * kChannels * (kBitsPerSample / 8u);
    const std::uint32_t riff_bytes = 36u + data_bytes;
    const std::uint32_t byte_rate =
        kSampleRate * kChannels * (kBitsPerSample / 8u);
    const std::uint16_t block_align =
        static_cast<std::uint16_t>(kChannels * (kBitsPerSample / 8u));

    out.write("RIFF", 4);
    out.write(reinterpret_cast<const char*>(&riff_bytes), sizeof(riff_bytes));
    out.write("WAVE", 4);
    out.write("fmt ", 4);
    const std::uint32_t fmt_size = 16u;
    const std::uint16_t format_tag = 1u;
    out.write(reinterpret_cast<const char*>(&fmt_size), sizeof(fmt_size));
    out.write(reinterpret_cast<const char*>(&format_tag), sizeof(format_tag));
    out.write(reinterpret_cast<const char*>(&kChannels), sizeof(kChannels));
    out.write(reinterpret_cast<const char*>(&kSampleRate), sizeof(kSampleRate));
    out.write(reinterpret_cast<const char*>(&byte_rate), sizeof(byte_rate));
    out.write(reinterpret_cast<const char*>(&block_align), sizeof(block_align));
    out.write(
        reinterpret_cast<const char*>(&kBitsPerSample),
        sizeof(kBitsPerSample));
    out.write("data", 4);
    out.write(reinterpret_cast<const char*>(&data_bytes), sizeof(data_bytes));

    for (std::uint32_t frame = 0u; frame < frame_count; ++frame) {
        const auto sample = sample_fn(frame);
        const std::int16_t left = static_cast<std::int16_t>(
            (std::clamp)(sample.first, -1.0f, 1.0f) * 12000.0f);
        const std::int16_t right = static_cast<std::int16_t>(
            (std::clamp)(sample.second, -1.0f, 1.0f) * 12000.0f);
        out.write(reinterpret_cast<const char*>(&left), sizeof(left));
        out.write(reinterpret_cast<const char*>(&right), sizeof(right));
    }
    return out.good();
}

AnimationAPP::ImportedMediaSource make_imported_audio_source(
    std::uint64_t source_id,
    const std::filesystem::path& path,
    std::uint32_t frame_count)
{
    AnimationAPP::ImportedMediaSource imported;
    imported.source_id = source_id;
    imported.content.source_type = AnimationAPP::MediaSourceType::Audio;
    imported.content.primary_uri =
        AnimationAPP::AssetURI{AnimationAPP::AssetScheme::File, path.string()}
            .toString();
    imported.content.stream_index = 0u;
    imported.content.duration_frames = frame_count;
    imported.content.source_in_frame = 0;
    imported.content.source_out_frame_exclusive = frame_count;
    imported.content.source_in_seconds = 0.0;
    imported.content.source_out_seconds =
        static_cast<double>(frame_count) /
        static_cast<double>(AnimationAPP::kAudioPreviewSampleRate);
    imported.content.playback_rate = 1.0f;
    imported.content.timing_mode =
        AnimationAPP::MediaTimingMode::PreserveSourceTiming;
    imported.display_name = path.filename().string();
    imported.default_layer_duration_frames = frame_count;
    imported.has_audio = true;
    imported.audio_stream_index = 0u;
    imported.can_create_audio_layer = true;
    imported.audio_sample_rate = AnimationAPP::kAudioPreviewSampleRate;
    imported.audio_channel_count = 2u;
    imported.audio_duration_seconds = imported.content.source_out_seconds;
    return imported;
}

AnimationAPP::AudioLayerMixItem make_test_layer(
    std::uint64_t source_id,
    std::int64_t timeline_end_sample,
    float pan = 0.0f)
{
    AnimationAPP::AudioLayerMixItem layer;
    layer.layer_id = 1u;
    layer.source_id = source_id;
    layer.timeline_start_sample = 0;
    layer.timeline_end_sample = timeline_end_sample;
    layer.gain = 1.0f;
    layer.pan = pan;
    return layer;
}

TEST(AudioPreviewPlayerTest, DebugRenderAdvancesPlayingClock)
{
    const std::filesystem::path wav_path = unique_audio_file_path("clock");
    ASSERT_TRUE(write_test_wav_file(
        wav_path,
        20000u,
        [](std::uint32_t frame) {
            const double phase =
                kTwoPi * 330.0 * static_cast<double>(frame) /
                static_cast<double>(AnimationAPP::kAudioPreviewSampleRate);
            const float sample = static_cast<float>(std::sin(phase));
            return std::pair<float, float>{sample, sample};
        }));
    const auto imported = make_imported_audio_source(4u, wav_path, 20000u);

    AnimationAPP::AudioPreviewPlayer player;
    player.syncImportedSources({imported});
    player.publishMixItems({make_test_layer(imported.source_id, 20000)});
    player.playFrom(0.25);

    std::vector<float> output(48u * 2u, 0.0f);
    player.renderFramesForTest(48u, output.data());

    const AnimationAPP::AudioPlaybackStatus status = player.queryStatus();
    EXPECT_EQ(status.state, AnimationAPP::AudioPlaybackState::Playing);
    EXPECT_FALSE(status.device_ready);
    EXPECT_NEAR(status.timeline_seconds, 0.251, 0.0002);

    std::error_code ec;
    std::filesystem::remove(wav_path, ec);
}

TEST(AudioPreviewPlayerTest, PauseAndStopFreezeOrResetTimeline)
{
    const std::filesystem::path wav_path = unique_audio_file_path("pause");
    ASSERT_TRUE(write_test_wav_file(
        wav_path,
        30000u,
        [](std::uint32_t frame) {
            const double phase =
                kTwoPi * 220.0 * static_cast<double>(frame) /
                static_cast<double>(AnimationAPP::kAudioPreviewSampleRate);
            const float sample = static_cast<float>(std::sin(phase));
            return std::pair<float, float>{sample, sample};
        }));
    const auto imported = make_imported_audio_source(6u, wav_path, 30000u);

    AnimationAPP::AudioPreviewPlayer player;
    player.syncImportedSources({imported});
    player.publishMixItems({make_test_layer(imported.source_id, 30000)});
    player.playFrom(0.5);

    std::vector<float> playing_output(16u * 2u, 0.0f);
    player.renderFramesForTest(16u, playing_output.data());
    player.pause();

    const double paused_seconds = player.queryStatus().timeline_seconds;
    std::vector<float> paused_output(16u * 2u, 1.0f);
    player.renderFramesForTest(16u, paused_output.data());

    EXPECT_DOUBLE_EQ(player.queryStatus().timeline_seconds, paused_seconds);
    for (float sample : paused_output) {
        EXPECT_FLOAT_EQ(sample, 0.0f);
    }

    player.stop();
    const AnimationAPP::AudioPlaybackStatus stopped = player.queryStatus();
    EXPECT_EQ(stopped.state, AnimationAPP::AudioPlaybackState::Stopped);
    EXPECT_EQ(stopped.timeline_sample_cursor, 0);
    EXPECT_DOUBLE_EQ(stopped.timeline_seconds, 0.0);

    std::error_code ec;
    std::filesystem::remove(wav_path, ec);
}

TEST(AudioPreviewPlayerTest, PublishedMixItemsDrivePlaybackPath)
{
    const std::filesystem::path wav_path = unique_audio_file_path("pan");
    ASSERT_TRUE(write_test_wav_file(
        wav_path,
        64u,
        [](std::uint32_t frame) {
            const double phase =
                kTwoPi * 440.0 * static_cast<double>(frame) /
                static_cast<double>(AnimationAPP::kAudioPreviewSampleRate);
            const float sample = static_cast<float>(std::sin(phase));
            return std::pair<float, float>{sample, sample};
        }));
    const auto imported = make_imported_audio_source(8u, wav_path, 64u);

    AnimationAPP::AudioPreviewPlayer player;
    player.syncImportedSources({imported});
    player.publishMixItems({make_test_layer(imported.source_id, 64, 1.0f)});
    player.playFrom(0.0);

    std::vector<float> output(64u * 2u, 0.0f);
    player.renderFramesForTest(64u, output.data());

    EXPECT_EQ(player.queryStatus().timeline_sample_cursor, 64);
    EXPECT_NEAR(output[2], 0.0f, 0.001f);
    EXPECT_NE(output[3], 0.0f);

    std::error_code ec;
    std::filesystem::remove(wav_path, ec);
}

TEST(AudioPreviewPlayerTest, RealDecodedAudioSourceFeedsPreviewMixPath)
{
    const std::filesystem::path wav_path = unique_audio_file_path("decoded");
    ASSERT_TRUE(write_test_wav_file(
        wav_path,
        4800u,
        [](std::uint32_t frame) {
            const double phase =
                kTwoPi * 330.0 * static_cast<double>(frame) /
                static_cast<double>(AnimationAPP::kAudioPreviewSampleRate);
            const float sample = static_cast<float>(std::sin(phase));
            return std::pair<float, float>{sample, sample};
        }));
    const auto imported = make_imported_audio_source(91u, wav_path, 4800u);

    AnimationAPP::AudioLayerMixItem layer;
    layer.layer_id = 7u;
    layer.source_id = imported.source_id;
    layer.timeline_start_sample = 0;
    layer.timeline_end_sample = 256;

    AnimationAPP::AudioPreviewPlayer player;
    player.syncImportedSources({imported});
    player.publishMixItems({layer});
    player.playFrom(0.0);

    std::vector<float> output(64u * 2u, 0.0f);
    player.renderFramesForTest(64u, output.data());

    EXPECT_EQ(player.queryStatus().underrun_count, 0u);
    EXPECT_NE(output[2], 0.0f);

    std::error_code ec;
    std::filesystem::remove(wav_path, ec);
}

} // namespace
