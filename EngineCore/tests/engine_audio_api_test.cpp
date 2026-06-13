#ifdef _WIN32

#include "gl_test_fixture.h"

#include "engine_api.h"
#include "test_image_write.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <process.h>
#include <string_view>
#include <string>
#include <thread>
#include <vector>

namespace {

std::filesystem::path engine_core_root()
{
    return std::filesystem::path(__FILE__).parent_path().parent_path();
}

std::string engine_assets_path()
{
    std::string path = (engine_core_root() / "assets").string();
    std::replace(path.begin(), path.end(), '\\', '/');
    if (!path.empty() && path.back() != '/') {
        path.push_back('/');
    }
    return path;
}

std::string unique_docs_path()
{
    const auto stamp = static_cast<unsigned long long>(
        std::chrono::steady_clock::now().time_since_epoch().count());
    std::filesystem::path path = std::filesystem::temp_directory_path() /
        ("animationapp_engine_audio_" + std::to_string(stamp));
    std::filesystem::create_directories(path);
    std::string result = path.string();
    std::replace(result.begin(), result.end(), '\\', '/');
    return result;
}

std::filesystem::path ffmpeg_exe_path()
{
    return engine_core_root() / "vendor" / "ffmpeg-win64-lgpl" / "bin" /
        "ffmpeg.exe";
}

std::filesystem::path unique_media_file_path(const char* stem, const char* extension)
{
    const auto stamp = static_cast<unsigned long long>(
        std::chrono::steady_clock::now().time_since_epoch().count());
    return std::filesystem::temp_directory_path() /
        (std::string(stem) + "_" + std::to_string(stamp) + extension);
}

AnimationAPP::ImageRgba8 make_solid_frame(
    int width,
    int height,
    std::uint8_t r,
    std::uint8_t g,
    std::uint8_t b)
{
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

bool write_png_file(
    const std::filesystem::path& file,
    const AnimationAPP::ImageRgba8& image)
{
    std::vector<std::uint8_t> bytes;
    if (!AnimationAPP::write_image_rgba8_for_test(&bytes, image, "png")) {
        return false;
    }
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        return false;
    }
    out.write(
        reinterpret_cast<const char*>(bytes.data()),
        static_cast<std::streamsize>(bytes.size()));
    return out.good();
}

bool write_test_wav_file(const std::filesystem::path& file)
{
    constexpr std::uint32_t kSampleRate = 48000u;
    constexpr std::uint16_t kChannels = 2u;
    constexpr std::uint16_t kBitsPerSample = 16u;
    constexpr std::uint32_t kFrameCount = 48000u;
    constexpr double kFrequency = 440.0;
    constexpr double kTwoPi = 6.28318530717958647692;

    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        return false;
    }
    const std::uint32_t data_bytes =
        kFrameCount * kChannels * (kBitsPerSample / 8u);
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

    for (std::uint32_t frame = 0u; frame < kFrameCount; ++frame) {
        const double phase =
            kTwoPi * kFrequency * static_cast<double>(frame) /
            static_cast<double>(kSampleRate);
        const std::int16_t sample = static_cast<std::int16_t>(
            std::sin(phase) * 12000.0);
        out.write(reinterpret_cast<const char*>(&sample), sizeof(sample));
        out.write(reinterpret_cast<const char*>(&sample), sizeof(sample));
    }
    return out.good();
}

bool write_video_with_audio_file(const std::filesystem::path& file)
{
    const std::filesystem::path ffmpeg = ffmpeg_exe_path();
    if (!std::filesystem::is_regular_file(ffmpeg)) {
        return false;
    }
    const std::filesystem::path source_folder =
        file.parent_path() / (file.stem().string() + "_src");
    const std::filesystem::path frame_pattern = source_folder / "frame_%04d.png";
    const std::filesystem::path audio_file = source_folder / "tone.wav";
    std::error_code ec;
    std::filesystem::remove_all(source_folder, ec);
    std::filesystem::create_directories(source_folder, ec);
    if (ec) {
        return false;
    }
    for (int frame = 0; frame < 12; ++frame) {
        char name[64] = {};
        std::snprintf(name, sizeof(name), "frame_%04d.png", frame);
        if (!write_png_file(
                source_folder / name,
                make_solid_frame(
                    64,
                    48,
                    static_cast<std::uint8_t>(0x40 + frame * 8),
                    static_cast<std::uint8_t>(0x60 + frame * 4),
                    static_cast<std::uint8_t>(0xA0 - frame * 3)))) {
            std::filesystem::remove_all(source_folder, ec);
            return false;
        }
    }
    if (!write_test_wav_file(audio_file)) {
        std::filesystem::remove_all(source_folder, ec);
        return false;
    }
    const std::vector<std::string> args = {
        ffmpeg.string(),
        "-y",
        "-loglevel",
        "error",
        "-framerate",
        "12",
        "-i",
        frame_pattern.string(),
        "-i",
        audio_file.string(),
        "-shortest",
        "-c:v",
        "ffv1",
        "-pix_fmt",
        "yuv420p",
        "-c:a",
        "pcm_s16le",
        file.string(),
    };
    std::vector<const char*> argv;
    argv.reserve(args.size() + 1u);
    for (const std::string& arg : args) {
        argv.push_back(arg.c_str());
    }
    argv.push_back(nullptr);
    const bool ok = _spawnv(_P_WAIT, ffmpeg.string().c_str(), argv.data()) == 0;
    std::filesystem::remove_all(source_folder, ec);
    return ok;
}

class EngineAudioApiFixture : public animationapp_test::GlTestFixture {
protected:
    void TearDown() override
    {
        if (m_handle) {
            engine_shutdown_audio_playback(m_handle);
            engine_destroy(m_handle);
            m_handle = nullptr;
        }
        if (!m_docs_path.empty()) {
            std::error_code ec;
            std::filesystem::remove_all(m_docs_path, ec);
        }
        GlTestFixture::TearDown();
    }

    void create_engine()
    {
        m_assets_path = engine_assets_path();
        m_docs_path = unique_docs_path();
        EngineInitParams params{};
        params.viewport_width = 32;
        params.viewport_height = 32;
        params.assets_path = m_assets_path.c_str();
        params.docs_path = m_docs_path.c_str();
        params.log_callback = nullptr;
        m_handle = engine_create(&params);
        ASSERT_NE(m_handle, nullptr) << (engine_last_error() ? engine_last_error() : "");
    }

    void* m_handle = nullptr;
    std::string m_assets_path;
    std::string m_docs_path;
};

} // namespace

TEST(EngineAudioApiContractTest, DefaultsProvideVersionedStatusContract)
{
    const EngineAudioPlaybackStatus status =
        engine_audio_playback_status_defaults_v1();
    EXPECT_EQ(status.struct_size, sizeof(EngineAudioPlaybackStatus));
    EXPECT_EQ(status.version, ENGINE_AUDIO_PLAYBACK_STATUS_VERSION_1);
    EXPECT_EQ(status.device_ready, 0u);
    EXPECT_EQ(
        status.state,
        static_cast<std::uint32_t>(ENGINE_AUDIO_PLAYBACK_STATE_STOPPED));
    EXPECT_EQ(status.timeline_sample_cursor, 0);
    EXPECT_DOUBLE_EQ(status.timeline_seconds, 0.0);
    EXPECT_EQ(status.underrun_count, 0u);
}

TEST_F(EngineAudioApiFixture, PlaybackDeviceStartsAndRealtimeCallbackAdvancesStatus)
{
    create_engine();

    ASSERT_EQ(engine_initialize_audio_playback(m_handle), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineAudioPlaybackStatus initial =
        engine_audio_playback_status_defaults_v1();
    ASSERT_EQ(
        engine_query_audio_playback_status(m_handle, &initial),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(initial.device_ready, 1u);
    ASSERT_EQ(
        initial.state,
        static_cast<std::uint32_t>(ENGINE_AUDIO_PLAYBACK_STATE_STOPPED));

    ASSERT_EQ(engine_play_audio_from(m_handle, 0.25), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    std::this_thread::sleep_for(std::chrono::milliseconds(120));

    EngineAudioPlaybackStatus playing =
        engine_audio_playback_status_defaults_v1();
    ASSERT_EQ(
        engine_query_audio_playback_status(m_handle, &playing),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(
        playing.state,
        static_cast<std::uint32_t>(ENGINE_AUDIO_PLAYBACK_STATE_PLAYING));
    EXPECT_GT(playing.timeline_sample_cursor, initial.timeline_sample_cursor);
    EXPECT_GT(playing.timeline_seconds, 0.25);

    ASSERT_EQ(engine_pause_audio(m_handle), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EngineAudioPlaybackStatus paused =
        engine_audio_playback_status_defaults_v1();
    ASSERT_EQ(
        engine_query_audio_playback_status(m_handle, &paused),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(
        paused.state,
        static_cast<std::uint32_t>(ENGINE_AUDIO_PLAYBACK_STATE_PAUSED));

    ASSERT_EQ(engine_seek_audio(m_handle, 1.5), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EngineAudioPlaybackStatus seeked =
        engine_audio_playback_status_defaults_v1();
    ASSERT_EQ(
        engine_query_audio_playback_status(m_handle, &seeked),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(seeked.timeline_sample_cursor, 72000);
    EXPECT_DOUBLE_EQ(seeked.timeline_seconds, 1.5);

    ASSERT_EQ(engine_stop_audio(m_handle), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EngineAudioPlaybackStatus stopped =
        engine_audio_playback_status_defaults_v1();
    ASSERT_EQ(
        engine_query_audio_playback_status(m_handle, &stopped),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(
        stopped.state,
        static_cast<std::uint32_t>(ENGINE_AUDIO_PLAYBACK_STATE_STOPPED));
    EXPECT_EQ(stopped.timeline_sample_cursor, 0);
    EXPECT_DOUBLE_EQ(stopped.timeline_seconds, 0.0);
}

TEST_F(EngineAudioApiFixture, ImportMediaFileKeepsContainerAudioOnVisualImportedEntry)
{
    create_engine();
    EngineCompositionSettingsParams composition =
        engine_composition_settings_params_defaults_v1();
    composition.width = 320u;
    composition.height = 180u;
    composition.fps_numerator = 24u;
    composition.fps_denominator = 1u;
    composition.duration_frames = 120u;
    ASSERT_EQ(engine_create_project(m_handle, &composition), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    const std::filesystem::path media_path =
        unique_media_file_path("animationapp_import_audio", ".mkv");
    ASSERT_TRUE(write_video_with_audio_file(media_path));

    EngineMediaImportFileParams params =
        engine_media_import_file_params_defaults_v1();
    const std::string media_path_string = media_path.string();
    params.path = media_path_string.c_str();
    EngineImportedMediaBatch batch = engine_imported_media_batch_defaults_v1();
    ASSERT_EQ(
        engine_import_media_file(m_handle, &params, &batch),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(batch.item_count, 1u);

    const EngineImportedMediaSummary& imported = batch.items[0];
    EXPECT_EQ(
        imported.source_type,
        static_cast<std::uint32_t>(ENGINE_MEDIA_SOURCE_TYPE_VIDEO));
    EXPECT_EQ(imported.can_create_media_layer, 1u);
    EXPECT_EQ(imported.can_create_audio_layer, 1u);
    EXPECT_GT(imported.audio_stream_index, 0u);
    EXPECT_GT(imported.audio_sample_rate, 0u);
    EXPECT_GT(imported.audio_channel_count, 0u);
    EXPECT_GT(imported.audio_duration_seconds, 0.0);
    EXPECT_EQ(imported.has_audio, 1u);
    EXPECT_EQ(imported.has_video, 1u);

    engine_release_imported_media_batch(&batch);
    std::error_code ec;
    std::filesystem::remove(media_path, ec);
}

TEST_F(EngineAudioApiFixture, CreateAudioLayerAddsAudioLayerToComposition)
{
    create_engine();
    EngineCompositionSettingsParams composition =
        engine_composition_settings_params_defaults_v1();
    composition.width = 320u;
    composition.height = 180u;
    composition.fps_numerator = 24u;
    composition.fps_denominator = 1u;
    composition.duration_frames = 120u;
    ASSERT_EQ(engine_create_project(m_handle, &composition), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    const std::filesystem::path media_path =
        unique_media_file_path("animationapp_audio_layer", ".wav");
    ASSERT_TRUE(write_test_wav_file(media_path));

    EngineMediaImportFileParams import_params =
        engine_media_import_file_params_defaults_v1();
    const std::string media_path_string = media_path.string();
    import_params.path = media_path_string.c_str();
    EngineImportedMediaBatch batch = engine_imported_media_batch_defaults_v1();
    ASSERT_EQ(
        engine_import_media_file(m_handle, &import_params, &batch),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(batch.item_count, 1u);
    ASSERT_EQ(
        batch.items[0].source_type,
        static_cast<std::uint32_t>(ENGINE_MEDIA_SOURCE_TYPE_AUDIO));

    EngineAudioLayerCreateParams create_params =
        engine_audio_layer_create_params_defaults_v1();
    create_params.composition_id = 1u;
    create_params.label_slot = 7u;
    create_params.source_id = batch.items[0].source_id;
    create_params.stream_index = batch.items[0].stream_index;
    create_params.start_frame = 8;
    create_params.layer_duration_frames = 24u;
    create_params.gain = 0.8f;
    create_params.pan = -0.25f;
    create_params.muted = 0u;
    create_params.solo = 0u;

    std::uint32_t layer_id = 0u;
    ASSERT_EQ(
        engine_create_audio_layer(m_handle, &create_params, &layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_GT(layer_id, 0u);

    EngineCompositionLayerList list = engine_composition_layer_list_defaults_v1();
    ASSERT_EQ(
        engine_get_composition_layers(m_handle, 1u, &list, nullptr, 0u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(list.layer_count, 1u);

    std::vector<EngineLayerSummary> layers(list.layer_count);
    for (EngineLayerSummary& layer : layers) {
        layer = engine_layer_summary_defaults_v1();
    }
    ASSERT_EQ(
        engine_get_composition_layers(
            m_handle,
            1u,
            &list,
            layers.data(),
            static_cast<std::uint32_t>(layers.size())),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(list.active_layer_id, layer_id);
    EXPECT_EQ(layers[0].layer_id, layer_id);
    EXPECT_EQ(layers[0].kind, static_cast<std::uint32_t>(ENGINE_LAYER_KIND_AUDIO));
    EXPECT_EQ(layers[0].start_frame, 8);
    EXPECT_EQ(layers[0].end_frame_exclusive, 32);

    engine_release_imported_media_batch(&batch);
    std::error_code ec;
    std::filesystem::remove(media_path, ec);
}

TEST_F(EngineAudioApiFixture, RemoveImportedAudioAcceptsAudioSourceType)
{
    create_engine();
    EngineCompositionSettingsParams composition =
        engine_composition_settings_params_defaults_v1();
    composition.width = 320u;
    composition.height = 180u;
    composition.fps_numerator = 24u;
    composition.fps_denominator = 1u;
    composition.duration_frames = 120u;
    ASSERT_EQ(engine_create_project(m_handle, &composition), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    const std::filesystem::path media_path =
        unique_media_file_path("animationapp_audio_remove", ".wav");
    ASSERT_TRUE(write_test_wav_file(media_path));

    EngineMediaImportFileParams import_params =
        engine_media_import_file_params_defaults_v1();
    const std::string media_path_string = media_path.string();
    import_params.path = media_path_string.c_str();
    EngineImportedMediaBatch batch = engine_imported_media_batch_defaults_v1();
    ASSERT_EQ(
        engine_import_media_file(m_handle, &import_params, &batch),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(batch.item_count, 1u);
    ASSERT_EQ(
        batch.items[0].source_type,
        static_cast<std::uint32_t>(ENGINE_MEDIA_SOURCE_TYPE_AUDIO));

    EngineImportedMediaRemoveParams remove_params =
        engine_imported_media_remove_params_defaults_v1();
    remove_params.source_type =
        static_cast<std::uint32_t>(ENGINE_MEDIA_SOURCE_TYPE_AUDIO);
    remove_params.primary_uri = batch.items[0].primary_uri;
    remove_params.match_source_type = 1u;
    ASSERT_EQ(
        engine_remove_imported_media(m_handle, &remove_params),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineImportedMediaBatch after = engine_imported_media_batch_defaults_v1();
    ASSERT_EQ(
        engine_get_project_imported_media(m_handle, &after),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(after.item_count, 0u);

    engine_release_imported_media_batch(&after);
    engine_release_imported_media_batch(&batch);
    std::error_code ec;
    std::filesystem::remove(media_path, ec);
}

TEST_F(EngineAudioApiFixture, AudioClockDrivesPresentationPumpWhenAudible)
{
    create_engine();
    EngineCompositionSettingsParams composition =
        engine_composition_settings_params_defaults_v1();
    composition.width = 320u;
    composition.height = 180u;
    composition.fps_numerator = 24u;
    composition.fps_denominator = 1u;
    composition.duration_frames = 120u;
    ASSERT_EQ(engine_create_project(m_handle, &composition), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    const std::filesystem::path media_path =
        unique_media_file_path("animationapp_audio_clock", ".wav");
    ASSERT_TRUE(write_test_wav_file(media_path));

    EngineMediaImportFileParams import_params =
        engine_media_import_file_params_defaults_v1();
    const std::string media_path_string = media_path.string();
    import_params.path = media_path_string.c_str();
    EngineImportedMediaBatch batch = engine_imported_media_batch_defaults_v1();
    ASSERT_EQ(
        engine_import_media_file(m_handle, &import_params, &batch),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(batch.item_count, 1u);

    EngineAudioLayerCreateParams create_params =
        engine_audio_layer_create_params_defaults_v1();
    create_params.composition_id = 1u;
    create_params.source_id = batch.items[0].source_id;
    create_params.stream_index = batch.items[0].stream_index;
    create_params.layer_duration_frames = 120u;
    std::uint32_t layer_id = 0u;
    ASSERT_EQ(
        engine_create_audio_layer(m_handle, &create_params, &layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    int audio_started = 0;
    ASSERT_EQ(
        engine_start_preview_audio_if_audible(m_handle, &audio_started),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(audio_started, 1);

    std::this_thread::sleep_for(std::chrono::milliseconds(120));

    std::vector<std::uint8_t> pixels(32u * 32u * 4u, 0u);
    EnginePresentationPumpParams pump =
        engine_presentation_pump_params_defaults();
    pump.playback_active = 1;
    pump.playback_advance_frames = 0u;
    pump.allow_frame_drop = 1;

    EnginePresentationPumpResult result{};
    result.struct_size =
        static_cast<std::uint32_t>(sizeof(EnginePresentationPumpResult));
    ASSERT_EQ(
        engine_pump_presentation(m_handle, &pump, pixels.data(), 0, &result),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(result.audio_clock_active, 1);
    EXPECT_EQ(result.playback_frame_advanced, 1);
    EXPECT_GT(result.queued_frame_index, 0);

    engine_release_imported_media_batch(&batch);
    std::error_code ec;
    std::filesystem::remove(media_path, ec);
}

TEST_F(EngineAudioApiFixture, NoDropPlaybackIgnoresAudioClockFrameSkips)
{
    create_engine();
    EngineCompositionSettingsParams composition =
        engine_composition_settings_params_defaults_v1();
    composition.width = 320u;
    composition.height = 180u;
    composition.fps_numerator = 30u;
    composition.fps_denominator = 1u;
    composition.duration_frames = 120u;
    ASSERT_EQ(engine_create_project(m_handle, &composition), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    const std::filesystem::path media_path =
        unique_media_file_path("animationapp_audio_no_drop_clock", ".wav");
    ASSERT_TRUE(write_test_wav_file(media_path));

    EngineMediaImportFileParams import_params =
        engine_media_import_file_params_defaults_v1();
    const std::string media_path_string = media_path.string();
    import_params.path = media_path_string.c_str();
    EngineImportedMediaBatch batch = engine_imported_media_batch_defaults_v1();
    ASSERT_EQ(
        engine_import_media_file(m_handle, &import_params, &batch),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(batch.item_count, 1u);

    EngineAudioLayerCreateParams create_params =
        engine_audio_layer_create_params_defaults_v1();
    create_params.composition_id = 1u;
    create_params.source_id = batch.items[0].source_id;
    create_params.stream_index = batch.items[0].stream_index;
    create_params.layer_duration_frames = 120u;
    std::uint32_t layer_id = 0u;
    ASSERT_EQ(
        engine_create_audio_layer(m_handle, &create_params, &layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    int audio_started = 0;
    ASSERT_EQ(
        engine_start_preview_audio_if_audible(m_handle, &audio_started),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(audio_started, 1);

    std::this_thread::sleep_for(std::chrono::milliseconds(120));

    std::vector<std::uint8_t> pixels(32u * 32u * 4u, 0u);
    EnginePresentationPumpParams pump =
        engine_presentation_pump_params_defaults();
    pump.playback_active = 1;
    pump.playback_advance_frames = 1u;
    pump.allow_frame_drop = 0;

    EnginePresentationPumpResult result{};
    result.struct_size =
        static_cast<std::uint32_t>(sizeof(EnginePresentationPumpResult));
    ASSERT_EQ(
        engine_pump_presentation(m_handle, &pump, pixels.data(), 0, &result),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(result.audio_clock_active, 0);
    EXPECT_EQ(result.playback_frame_advanced, 1);
    EXPECT_EQ(result.queued_frame_index, 1);

    engine_release_imported_media_batch(&batch);
    std::error_code ec;
    std::filesystem::remove(media_path, ec);
}

TEST_F(EngineAudioApiFixture, NoDropPlaybackWrapsPreviewAudioOnLoop)
{
    create_engine();
    EngineCompositionSettingsParams composition =
        engine_composition_settings_params_defaults_v1();
    composition.width = 320u;
    composition.height = 180u;
    composition.fps_numerator = 30u;
    composition.fps_denominator = 1u;
    composition.duration_frames = 4u;
    ASSERT_EQ(engine_create_project(m_handle, &composition), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    ASSERT_EQ(engine_set_active_frame(m_handle, 1u, 2), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(engine_play_audio_from(m_handle, 0.0), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<std::uint8_t> pixels(32u * 32u * 4u, 0u);
    EnginePresentationPumpParams pump =
        engine_presentation_pump_params_defaults();
    pump.playback_active = 1;
    pump.playback_advance_frames = 3u;
    pump.allow_frame_drop = 0;

    EnginePresentationPumpResult result{};
    result.struct_size =
        static_cast<std::uint32_t>(sizeof(EnginePresentationPumpResult));
    ASSERT_EQ(
        engine_pump_presentation(m_handle, &pump, pixels.data(), 0, &result),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(result.playback_frame_advanced, 1);
    EXPECT_EQ(result.queued_frame_index, 1);

    EngineAudioPlaybackStatus status =
        engine_audio_playback_status_defaults_v1();
    ASSERT_EQ(
        engine_query_audio_playback_status(m_handle, &status),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(status.state, ENGINE_AUDIO_PLAYBACK_STATE_PLAYING);
    EXPECT_EQ(status.timeline_sample_cursor, 1600);
    EXPECT_NEAR(status.timeline_seconds, 1.0 / 30.0, 0.0001);
}

TEST_F(EngineAudioApiFixture, VideoOnlyPresentationPumpKeepsFrameAdvanceCadence)
{
    create_engine();
    EngineCompositionSettingsParams composition =
        engine_composition_settings_params_defaults_v1();
    composition.width = 320u;
    composition.height = 180u;
    composition.fps_numerator = 24u;
    composition.fps_denominator = 1u;
    composition.duration_frames = 120u;
    ASSERT_EQ(engine_create_project(m_handle, &composition), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    int audio_started = 1;
    ASSERT_EQ(
        engine_start_preview_audio_if_audible(m_handle, &audio_started),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(audio_started, 0);

    std::vector<std::uint8_t> pixels(32u * 32u * 4u, 0u);
    EnginePresentationPumpParams pump =
        engine_presentation_pump_params_defaults();
    pump.playback_active = 1;
    pump.playback_advance_frames = 1u;

    EnginePresentationPumpResult result{};
    result.struct_size =
        static_cast<std::uint32_t>(sizeof(EnginePresentationPumpResult));
    ASSERT_EQ(
        engine_pump_presentation(m_handle, &pump, pixels.data(), 0, &result),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(result.audio_clock_active, 0);
    EXPECT_EQ(result.playback_frame_advanced, 1);
    EXPECT_EQ(result.queued_frame_index, 1);
}

TEST_F(EngineAudioApiFixture, SetAudioLayerPropertiesUpdatesStoredValues)
{
    create_engine();
    EngineCompositionSettingsParams composition =
        engine_composition_settings_params_defaults_v1();
    composition.width = 320u;
    composition.height = 180u;
    composition.fps_numerator = 24u;
    composition.fps_denominator = 1u;
    composition.duration_frames = 120u;
    ASSERT_EQ(engine_create_project(m_handle, &composition), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    const std::filesystem::path media_path =
        unique_media_file_path("animationapp_audio_layer_props", ".wav");
    ASSERT_TRUE(write_test_wav_file(media_path));

    EngineMediaImportFileParams import_params =
        engine_media_import_file_params_defaults_v1();
    const std::string media_path_string = media_path.string();
    import_params.path = media_path_string.c_str();
    EngineImportedMediaBatch batch = engine_imported_media_batch_defaults_v1();
    ASSERT_EQ(
        engine_import_media_file(m_handle, &import_params, &batch),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(batch.item_count, 1u);

    EngineAudioLayerCreateParams create_params =
        engine_audio_layer_create_params_defaults_v1();
    create_params.composition_id = 1u;
    create_params.source_id = batch.items[0].source_id;
    create_params.stream_index = batch.items[0].stream_index;
    create_params.layer_duration_frames = 24u;
    create_params.gain = 0.8f;
    create_params.pan = -0.25f;

    std::uint32_t layer_id = 0u;
    ASSERT_EQ(
        engine_create_audio_layer(m_handle, &create_params, &layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineAudioLayerProperties properties =
        engine_audio_layer_properties_defaults_v1();
    ASSERT_EQ(
        engine_get_audio_layer_properties(m_handle, 1u, layer_id, &properties),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(properties.source_id, batch.items[0].source_id);
    EXPECT_FLOAT_EQ(properties.gain, 0.8f);
    EXPECT_FLOAT_EQ(properties.pan, -0.25f);
    EXPECT_EQ(properties.muted, 0u);
    EXPECT_EQ(properties.solo, 0u);

    properties.gain = 1.25f;
    properties.pan = 0.4f;
    properties.muted = 1u;
    properties.solo = 1u;
    ASSERT_EQ(
        engine_set_audio_layer_properties(m_handle, &properties),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineAudioLayerProperties updated =
        engine_audio_layer_properties_defaults_v1();
    ASSERT_EQ(
        engine_get_audio_layer_properties(m_handle, 1u, layer_id, &updated),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_FLOAT_EQ(updated.gain, 1.25f);
    EXPECT_FLOAT_EQ(updated.pan, 0.4f);
    EXPECT_EQ(updated.muted, 1u);
    EXPECT_EQ(updated.solo, 1u);

    engine_release_imported_media_batch(&batch);
    std::error_code ec;
    std::filesystem::remove(media_path, ec);
}

#endif
