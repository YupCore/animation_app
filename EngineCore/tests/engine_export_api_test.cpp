#ifdef _WIN32

#include "wgl_test_context.h"

#include "engine_api.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace {

bool h264_software_encoder_id_is_expected(const char* encoder_id) {
    return std::strcmp(encoder_id, "libopenh264") == 0;
}

std::filesystem::path engine_core_root() {
    return std::filesystem::path(__FILE__).parent_path().parent_path();
}

std::string engine_assets_path() {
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
    std::filesystem::path path = std::filesystem::temp_directory_path() /
        ("animationapp_engine_export_" + std::to_string(stamp));
    std::filesystem::create_directories(path);
    std::string result = path.string();
    std::replace(result.begin(), result.end(), '\\', '/');
    return result;
}

class EngineExportApiFixture : public ::testing::Test {
protected:
    static void SetUpTestSuite() {
        s_context = std::make_unique<AnimationAPP::WglTestContext>();
        s_context_ready = s_context && s_context->initialize();
    }

    static void TearDownTestSuite() {
        s_context.reset();
        s_context_ready = false;
    }

    void SetUp() override {
        if (!s_context_ready || !s_context || !s_context->makeCurrent()) {
            GTEST_SKIP() << "WGL test context unavailable";
        }
    }

    void TearDown() override {
        if (m_handle) {
            engine_destroy(m_handle);
            m_handle = nullptr;
        }
        if (!m_docs_path.empty()) {
            std::error_code ec;
            std::filesystem::remove_all(m_docs_path, ec);
        }
    }

    void create_engine() {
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

    void create_project() {
        EngineCompositionSettingsParams params =
            engine_composition_settings_params_defaults_v1();
        params.width = 64u;
        params.height = 48u;
        params.duration_frames = 90u;
        ASSERT_EQ(engine_create_project(m_handle, &params), ENGINE_STATUS_OK)
            << (engine_last_error() ? engine_last_error() : "");
    }

    EngineMediaExportRequest default_export_request() {
        m_output_path =
            (std::filesystem::temp_directory_path() / "animationapp-export-test.mp4")
                .string();
        EngineMediaExportRequest request = engine_media_export_request_defaults_v1();
        request.composition_id = 1u;
        request.output_path = m_output_path.c_str();
        return request;
    }

    static std::unique_ptr<AnimationAPP::WglTestContext> s_context;
    static bool s_context_ready;

    void* m_handle = nullptr;
    std::string m_assets_path;
    std::string m_docs_path;
    std::string m_output_path;
};

std::unique_ptr<AnimationAPP::WglTestContext> EngineExportApiFixture::s_context;
bool EngineExportApiFixture::s_context_ready = false;

} // namespace

TEST(EngineExportApiContractTest, DefaultsProvideVersionedStructContract) {
    const EngineMediaExportCapabilities capabilities =
        engine_media_export_capabilities_defaults_v1();
    EXPECT_EQ(capabilities.struct_size, sizeof(EngineMediaExportCapabilities));
    EXPECT_EQ(capabilities.version, ENGINE_MEDIA_EXPORT_CAPABILITIES_VERSION_1);
    EXPECT_EQ(capabilities.capability_count, 0u);

    const EngineMediaExportCapability capability =
        engine_media_export_capability_defaults_v1();
    EXPECT_EQ(capability.struct_size, sizeof(EngineMediaExportCapability));
    EXPECT_EQ(capability.version, ENGINE_MEDIA_EXPORT_CAPABILITY_VERSION_1);
    EXPECT_EQ(capability.container, 0u);
    EXPECT_EQ(capability.codec, 0u);
    EXPECT_EQ(capability.hardware_encoder_id[0], '\0');
    EXPECT_EQ(capability.software_encoder_id[0], '\0');

    const EngineMediaExportRequest request =
        engine_media_export_request_defaults_v1();
    EXPECT_EQ(request.struct_size, sizeof(EngineMediaExportRequest));
    EXPECT_EQ(request.version, ENGINE_MEDIA_EXPORT_REQUEST_VERSION_1);
    EXPECT_EQ(
        request.container,
        static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CONTAINER_MP4));
    EXPECT_EQ(
        request.codec,
        static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CODEC_H264));
    EXPECT_EQ(
        request.encoder_mode,
        static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_ENCODER_MODE_AUTO));
    EXPECT_EQ(
        request.rate_control,
        static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_RATE_CONTROL_CBR));
    EXPECT_FLOAT_EQ(request.bitrate_mbps, 12.0f);
    EXPECT_EQ(request.include_audio, 1u);

    const EngineMediaExportProgress progress =
        engine_media_export_progress_defaults_v1();
    EXPECT_EQ(progress.struct_size, sizeof(EngineMediaExportProgress));
    EXPECT_EQ(progress.version, ENGINE_MEDIA_EXPORT_PROGRESS_VERSION_1);
    EXPECT_EQ(
        progress.state,
        static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_STATE_IDLE));
    EXPECT_EQ(progress.output_path[0], '\0');
    EXPECT_EQ(progress.error_text[0], '\0');
}

TEST_F(EngineExportApiFixture, CapabilitiesQueryReturnsVersionedEntries) {
    create_engine();

    EngineMediaExportCapabilities capabilities =
        engine_media_export_capabilities_defaults_v1();
    ASSERT_EQ(
        engine_get_media_export_capabilities(
            m_handle,
            &capabilities,
            nullptr,
            0u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_GE(capabilities.capability_count, 1u);

    std::vector<EngineMediaExportCapability> entries(capabilities.capability_count);
    ASSERT_EQ(
        engine_get_media_export_capabilities(
            m_handle,
            &capabilities,
            entries.data(),
            static_cast<std::uint32_t>(entries.size())),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    bool found_h264 = false;
    bool found_vp8 = false;
    bool found_vp9 = false;
    bool found_webm_av1 = false;
    for (const EngineMediaExportCapability& entry : entries) {
        EXPECT_EQ(entry.struct_size, sizeof(EngineMediaExportCapability));
        EXPECT_EQ(entry.version, ENGINE_MEDIA_EXPORT_CAPABILITY_VERSION_1);
        EXPECT_TRUE(
            entry.has_hardware_encoder != 0u ||
            entry.has_software_encoder != 0u);
        EXPECT_EQ(entry.supports_audio, 1u);

        if (entry.container ==
                static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CONTAINER_MP4) &&
            entry.codec ==
                static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CODEC_H264)) {
            found_h264 = true;
            EXPECT_EQ(entry.has_software_encoder, 1u);
            EXPECT_TRUE(h264_software_encoder_id_is_expected(
                entry.software_encoder_id));
            EXPECT_STREQ(entry.audio_encoder_id, "aac");
            if (entry.has_hardware_encoder != 0u) {
                EXPECT_STREQ(entry.hardware_encoder_id, "h264_nvenc");
            }
        }
        if (entry.container ==
                static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CONTAINER_WEBM) &&
            entry.codec ==
                static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CODEC_VP8)) {
            found_vp8 = true;
            EXPECT_EQ(entry.has_software_encoder, 1u);
            EXPECT_STREQ(entry.software_encoder_id, "libvpx");
            EXPECT_STREQ(entry.audio_encoder_id, "libopus");
            EXPECT_EQ(entry.has_hardware_encoder, 0u);
        }
        if (entry.container ==
                static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CONTAINER_WEBM) &&
            entry.codec ==
                static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CODEC_VP9)) {
            found_vp9 = true;
            EXPECT_EQ(entry.has_software_encoder, 1u);
            EXPECT_STREQ(entry.software_encoder_id, "libvpx-vp9");
            EXPECT_EQ(entry.has_hardware_encoder, 0u);
        }
        if (entry.container ==
                static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CONTAINER_WEBM) &&
            entry.codec ==
                static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CODEC_AV1)) {
            found_webm_av1 = true;
            EXPECT_EQ(entry.has_software_encoder, 1u);
            EXPECT_STREQ(entry.software_encoder_id, "libaom-av1");
            if (entry.has_hardware_encoder != 0u) {
                EXPECT_STREQ(entry.hardware_encoder_id, "av1_nvenc");
            }
        }
    }
    EXPECT_TRUE(found_h264);
    EXPECT_TRUE(found_vp8);
    EXPECT_TRUE(found_vp9);
    EXPECT_TRUE(found_webm_av1);
}

TEST_F(EngineExportApiFixture, StartExportValidatesRequestVersionAndProgressOutputVersion) {
    create_engine();

    EngineMediaExportRequest request = engine_media_export_request_defaults_v1();
    request.version = 999u;
    request.composition_id = 1u;
    request.output_path = "D:/temp/out.mp4";
    EXPECT_EQ(
        engine_start_media_export(m_handle, &request),
        ENGINE_STATUS_UNSUPPORTED);

    EngineMediaExportProgress progress = engine_media_export_progress_defaults_v1();
    progress.version = 999u;
    EXPECT_EQ(
        engine_poll_media_export(m_handle, &progress),
        ENGINE_STATUS_UNSUPPORTED);
}

TEST_F(EngineExportApiFixture, StartExportSetsActiveProgressAndRejectsSecondStart) {
    create_engine();
    create_project();

    EngineMediaExportRequest request = default_export_request();
    ASSERT_EQ(
        engine_start_media_export(m_handle, &request),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineMediaExportProgress progress = engine_media_export_progress_defaults_v1();
    ASSERT_EQ(
        engine_poll_media_export(m_handle, &progress),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(
        progress.state,
        static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_STATE_ACTIVE));
    EXPECT_EQ(progress.composition_id, 1u);
    EXPECT_EQ(progress.total_frames, 90);
    EXPECT_EQ(progress.completed_frames, 1);
    EXPECT_STREQ(progress.output_path, m_output_path.c_str());
    EXPECT_TRUE(
        std::string(progress.resolved_encoder_id) == "h264_nvenc" ||
        h264_software_encoder_id_is_expected(progress.resolved_encoder_id));
    EXPECT_NE(progress.resolved_encoder_name[0], '\0');

    EXPECT_EQ(
        engine_start_media_export(m_handle, &request),
        ENGINE_STATUS_ENGINE_FAILURE);
    ASSERT_NE(engine_last_error(), nullptr);
    EXPECT_NE(
        std::string(engine_last_error()).find("already active"),
        std::string::npos);
}

TEST_F(EngineExportApiFixture, ActiveExportBlocksMutationsButAllowsReadOnlyQueries) {
    create_engine();
    create_project();

    EngineMediaExportRequest request = default_export_request();
    ASSERT_EQ(
        engine_start_media_export(m_handle, &request),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 96u;
    create_params.height = 54u;
    create_params.duration_frames = 60u;
    EXPECT_EQ(
        engine_create_composition(m_handle, &create_params, nullptr),
        ENGINE_STATUS_INVALID_ARGUMENT);

    std::uint32_t composition_id = 0u;
    EXPECT_EQ(
        engine_create_composition(m_handle, &create_params, &composition_id),
        ENGINE_STATUS_ENGINE_FAILURE);
    ASSERT_NE(engine_last_error(), nullptr);
    EXPECT_NE(
        std::string(engine_last_error()).find("media export is active"),
        std::string::npos);

    EngineResponse response = engine_post_command(
        m_handle,
        ENGINE_COMMAND_DELETE_UNUSED_RASTER_PAYLOADS,
        nullptr,
        0u);
    EXPECT_NE(response.statusCode, 0);
    ASSERT_NE(engine_last_error(), nullptr);
    EXPECT_NE(
        std::string(engine_last_error()).find("media export is active"),
        std::string::npos);

    EngineProjectSnapshot snapshot = engine_project_snapshot_defaults_v1();
    EXPECT_EQ(
        engine_get_project_snapshot(m_handle, &snapshot, nullptr, 0u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(snapshot.composition_count, 1u);
    EXPECT_EQ(snapshot.active_composition_id, 1u);
}

#endif
