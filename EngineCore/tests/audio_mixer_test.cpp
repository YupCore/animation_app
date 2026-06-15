#include "audio/audio_mixer.h"
#include "audio/audio_source_cache.h"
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
        (std::string("animationapp_audio_mixer_") + tag + "_" +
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

bool mix_with_local_source(
    const AnimationAPP::ImportedMediaSource& imported,
    std::vector<AnimationAPP::AudioLayerMixItem> layers,
    std::int64_t timeline_start_sample,
    std::uint32_t frame_count,
    std::vector<float>* output)
{
    AnimationAPP::AudioSourceCache cache;
    cache.syncImportedSources({imported});
    EXPECT_TRUE(cache.primeForLayers(layers));
    output->assign(
        static_cast<std::size_t>(frame_count) *
            AnimationAPP::kAudioPreviewChannelCount,
        0.0f);
    return AnimationAPP::mix_timeline_audio(
        cache,
        layers,
        timeline_start_sample,
        frame_count,
        output->data());
}

bool mix_with_local_sources(
    std::vector<AnimationAPP::ImportedMediaSource> imported,
    std::vector<AnimationAPP::AudioLayerMixItem> layers,
    std::int64_t timeline_start_sample,
    std::uint32_t frame_count,
    std::vector<float>* output)
{
    AnimationAPP::AudioSourceCache cache;
    cache.syncImportedSources(imported);
    EXPECT_TRUE(cache.primeForLayers(layers));
    output->assign(
        static_cast<std::size_t>(frame_count) *
            AnimationAPP::kAudioPreviewChannelCount,
        0.0f);
    return AnimationAPP::mix_timeline_audio(
        cache,
        layers,
        timeline_start_sample,
        frame_count,
        output->data());
}

TEST(AudioMixerTest, MixesAlignedLayersWithPanIntoStereoOutput)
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
    const auto imported = make_imported_audio_source(3u, wav_path, 64u);

    std::vector<AnimationAPP::AudioLayerMixItem> layers;
    AnimationAPP::AudioLayerMixItem centered;
    centered.layer_id = 1u;
    centered.source_id = imported.source_id;
    centered.timeline_start_sample = 0;
    centered.timeline_end_sample = 64;
    centered.gain = 1.0f;
    centered.pan = 0.0f;
    layers.push_back(centered);

    AnimationAPP::AudioLayerMixItem hard_right = centered;
    hard_right.layer_id = 2u;
    hard_right.pan = 1.0f;
    layers.push_back(hard_right);

    std::vector<float> output;
    const bool result = mix_with_local_source(
        imported,
        layers,
        0,
        64u,
        &output);

    EXPECT_TRUE(result);
    EXPECT_NEAR(output[2], output[3] * 0.5f, 0.001f);
    EXPECT_NEAR(output[3], output[2] * 2.0f, 0.001f);

    std::error_code ec;
    std::filesystem::remove(wav_path, ec);
}

TEST(AudioMixerTest, HonorsMuteAndSoloBeforeAccumulating)
{
    const std::filesystem::path wav_path = unique_audio_file_path("solo");
    ASSERT_TRUE(write_test_wav_file(
        wav_path,
        64u,
        [](std::uint32_t) { return std::pair<float, float>{1.0f, 1.0f}; }));
    const auto imported = make_imported_audio_source(5u, wav_path, 64u);

    std::vector<AnimationAPP::AudioLayerMixItem> layers;
    AnimationAPP::AudioLayerMixItem non_solo;
    non_solo.layer_id = 1u;
    non_solo.source_id = imported.source_id;
    non_solo.timeline_start_sample = 0;
    non_solo.timeline_end_sample = 64;
    non_solo.gain = 1.0f;
    non_solo.pan = 0.0f;
    layers.push_back(non_solo);

    AnimationAPP::AudioLayerMixItem solo_left = non_solo;
    solo_left.layer_id = 2u;
    solo_left.solo = true;
    solo_left.pan = -1.0f;
    layers.push_back(solo_left);

    AnimationAPP::AudioLayerMixItem muted = non_solo;
    muted.layer_id = 3u;
    muted.muted = true;
    muted.pan = 1.0f;
    layers.push_back(muted);

    std::vector<float> output;
    const bool result = mix_with_local_source(
        imported,
        layers,
        0,
        64u,
        &output);

    EXPECT_TRUE(result);
    EXPECT_NE(output[2], 0.0f);
    EXPECT_NEAR(output[3], 0.0f, 0.001f);

    std::error_code ec;
    std::filesystem::remove(wav_path, ec);
}

TEST(AudioMixerTest, EvaluatesAnimatedAudioGainAcrossPlaybackTime)
{
    constexpr float kExpectedPeakAmplitude = 12000.0f / 32768.0f;
    const std::filesystem::path wav_path = unique_audio_file_path("gain");
    ASSERT_TRUE(write_test_wav_file(
        wav_path,
        AnimationAPP::kAudioPreviewSampleRate,
        [](std::uint32_t) { return std::pair<float, float>{1.0f, 1.0f}; }));
    const auto imported = make_imported_audio_source(
        9u,
        wav_path,
        AnimationAPP::kAudioPreviewSampleRate);

    AnimationAPP::AudioLayerMixItem layer;
    layer.layer_id = 1u;
    layer.source_id = imported.source_id;
    layer.composition_fps_num = 1u;
    layer.composition_fps_den = 1u;
    layer.timeline_start_sample = 0;
    layer.timeline_end_sample = AnimationAPP::kAudioPreviewSampleRate;
    layer.gain = 0.25f;
    layer.gain_channel.domain = AnimationAPP::PropertyDomain::LayerAudio;
    layer.gain_channel.slot_index = 0u;
    layer.gain_channel.component_index = 0u;
    layer.gain_channel.keyframes.push_back(
        {AnimationAPP::FrameTime{0},
         0.0f,
         AnimationAPP::AnimationInterpolationMode::Linear});
    layer.gain_channel.keyframes.push_back(
        {AnimationAPP::FrameTime{1},
         1.0f,
         AnimationAPP::AnimationInterpolationMode::Linear});

    std::vector<float> output;
    const bool result = mix_with_local_source(
        imported,
        {layer},
        0,
        AnimationAPP::kAudioPreviewSampleRate,
        &output);

    EXPECT_TRUE(result);
    EXPECT_NEAR(output[0], 0.0f, 0.001f);
    EXPECT_NEAR(
        output[static_cast<std::size_t>(AnimationAPP::kAudioPreviewSampleRate / 2u) * 2u],
        kExpectedPeakAmplitude * 0.5f,
        0.01f);
    EXPECT_NEAR(
        output[(static_cast<std::size_t>(AnimationAPP::kAudioPreviewSampleRate) - 1u) * 2u],
        kExpectedPeakAmplitude,
        0.01f);

    std::error_code ec;
    std::filesystem::remove(wav_path, ec);
}

TEST(AudioMixerTest, EvaluatesAnimatedMutedAndSoloAcrossPlaybackTime)
{
    constexpr float kLayerAAmplitude = 8000.0f / 32768.0f;
    constexpr float kLayerBAmplitude = 4000.0f / 32768.0f;
    const std::filesystem::path wav_path_a = unique_audio_file_path("mute-a");
    const std::filesystem::path wav_path_b = unique_audio_file_path("mute-b");
    ASSERT_TRUE(write_test_wav_file(
        wav_path_a,
        AnimationAPP::kAudioPreviewSampleRate,
        [](std::uint32_t) { return std::pair<float, float>{1.0f, 1.0f}; }));
    ASSERT_TRUE(write_test_wav_file(
        wav_path_b,
        AnimationAPP::kAudioPreviewSampleRate,
        [](std::uint32_t) { return std::pair<float, float>{1.0f, 1.0f}; }));
    const auto imported_a = make_imported_audio_source(
        11u,
        wav_path_a,
        AnimationAPP::kAudioPreviewSampleRate);
    const auto imported_b = make_imported_audio_source(
        12u,
        wav_path_b,
        AnimationAPP::kAudioPreviewSampleRate);

    AnimationAPP::AudioLayerMixItem layer_a;
    layer_a.layer_id = 1u;
    layer_a.source_id = imported_a.source_id;
    layer_a.composition_fps_num = 1u;
    layer_a.composition_fps_den = 1u;
    layer_a.timeline_start_sample = 0;
    layer_a.timeline_end_sample = AnimationAPP::kAudioPreviewSampleRate;
    layer_a.gain = kLayerAAmplitude / (12000.0f / 32768.0f);
    layer_a.muted_channel.domain = AnimationAPP::PropertyDomain::LayerAudio;
    layer_a.muted_channel.slot_index = 2u;
    layer_a.muted_channel.component_index = 0u;
    layer_a.muted_channel.keyframes.push_back(
        {AnimationAPP::FrameTime{0},
         1.0f,
         AnimationAPP::AnimationInterpolationMode::Hold});
    layer_a.muted_channel.keyframes.push_back(
        {AnimationAPP::FrameTime{1},
         0.0f,
         AnimationAPP::AnimationInterpolationMode::Hold});

    AnimationAPP::AudioLayerMixItem layer_b;
    layer_b.layer_id = 2u;
    layer_b.source_id = imported_b.source_id;
    layer_b.composition_fps_num = 1u;
    layer_b.composition_fps_den = 1u;
    layer_b.timeline_start_sample = 0;
    layer_b.timeline_end_sample = AnimationAPP::kAudioPreviewSampleRate;
    layer_b.gain = kLayerBAmplitude / (12000.0f / 32768.0f);
    layer_b.solo_channel.domain = AnimationAPP::PropertyDomain::LayerAudio;
    layer_b.solo_channel.slot_index = 3u;
    layer_b.solo_channel.component_index = 0u;
    layer_b.solo_channel.keyframes.push_back(
        {AnimationAPP::FrameTime{0},
         0.0f,
         AnimationAPP::AnimationInterpolationMode::Hold});
    layer_b.solo_channel.keyframes.push_back(
        {AnimationAPP::FrameTime{1},
         1.0f,
         AnimationAPP::AnimationInterpolationMode::Hold});

    std::vector<float> output;
    const bool result = mix_with_local_sources(
        {imported_a, imported_b},
        {layer_a, layer_b},
        0,
        AnimationAPP::kAudioPreviewSampleRate,
        &output);

    EXPECT_TRUE(result);
    EXPECT_NEAR(output[0], kLayerBAmplitude, 0.01f);
    EXPECT_NEAR(
        output[(static_cast<std::size_t>(AnimationAPP::kAudioPreviewSampleRate) - 1u) * 2u],
        kLayerBAmplitude,
        0.01f);

    std::error_code ec;
    std::filesystem::remove(wav_path_a, ec);
    std::filesystem::remove(wav_path_b, ec);
}

} // namespace
