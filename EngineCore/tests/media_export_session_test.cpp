#ifdef _WIN32

#include "engine/engine_instance.h"
#include "io/media/media_export_session.h"
#include "wgl_test_context.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

fs::path engine_core_root() {
    return fs::path(__FILE__).parent_path().parent_path();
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
    std::string path = (
        fs::temp_directory_path() /
        ("animationapp_media_export_session_" + std::to_string(stamp)))
                           .string();
    std::replace(path.begin(), path.end(), '\\', '/');
    return path;
}

fs::path unique_output_path(const char* stem, const char* ext) {
    const auto stamp = static_cast<unsigned long long>(
        std::chrono::steady_clock::now().time_since_epoch().count());
    return fs::temp_directory_path() /
           (std::string(stem) + "_" + std::to_string(stamp) + ext);
}

bool supports_mp4_h264(AnimationAPP::MediaExportSession& session) {
    EngineMediaExportCapabilities capabilities =
        engine_media_export_capabilities_defaults_v1();
    if (!session.getCapabilities(&capabilities, nullptr, 0u) ||
        capabilities.capability_count == 0u) {
        return false;
    }
    std::vector<EngineMediaExportCapability> entries(capabilities.capability_count);
    for (EngineMediaExportCapability& entry : entries) {
        entry = engine_media_export_capability_defaults_v1();
    }
    if (!session.getCapabilities(
            &capabilities,
            entries.data(),
            static_cast<std::uint32_t>(entries.size()))) {
        return false;
    }
    for (const EngineMediaExportCapability& entry : entries) {
        if (entry.container ==
                static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CONTAINER_MP4) &&
            entry.codec ==
                static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CODEC_H264) &&
            (entry.has_hardware_encoder != 0u ||
             entry.has_software_encoder != 0u)) {
            return true;
        }
    }
    return false;
}

bool has_capability(
    const std::vector<EngineMediaExportCapability>& entries,
    EngineMediaExportContainer container,
    EngineMediaExportCodec codec,
    const char* software_encoder_id) {
    for (const EngineMediaExportCapability& entry : entries) {
        if (entry.container != static_cast<std::uint32_t>(container) ||
            entry.codec != static_cast<std::uint32_t>(codec) ||
            entry.has_software_encoder == 0u) {
            continue;
        }
        if (!software_encoder_id ||
            std::strcmp(entry.software_encoder_id, software_encoder_id) == 0) {
            return true;
        }
    }
    return false;
}

class MediaExportSessionFixture : public ::testing::Test {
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
    }

    std::unique_ptr<AnimationAPP::EngineInstance> create_engine() {
        std::string assets_path = engine_assets_path();
        docs_path_ = unique_docs_path();
        EngineInitParams params{};
        params.viewport_width = 32;
        params.viewport_height = 32;
        params.assets_path = assets_path.c_str();
        params.docs_path = docs_path_.c_str();
        auto engine = AnimationAPP::EngineInstance::create(&params);
        EXPECT_NE(engine, nullptr);
        return engine;
    }

    void TearDown() override {
        std::error_code error_code;
        if (!docs_path_.empty()) {
            fs::remove_all(fs::path(docs_path_), error_code);
            docs_path_.clear();
        }
    }

    static std::unique_ptr<AnimationAPP::WglTestContext> s_context;
    static bool s_context_ready;
    std::string docs_path_;
};

std::unique_ptr<AnimationAPP::WglTestContext> MediaExportSessionFixture::s_context;
bool MediaExportSessionFixture::s_context_ready = false;

} // namespace

TEST_F(MediaExportSessionFixture, CapabilityQueryOnlyReturnsUsablePairs) {
    AnimationAPP::MediaExportSession session;

    EngineMediaExportCapabilities capabilities =
        engine_media_export_capabilities_defaults_v1();
    ASSERT_TRUE(session.getCapabilities(&capabilities, nullptr, 0u));
    ASSERT_GT(capabilities.capability_count, 0u);

    std::vector<EngineMediaExportCapability> entries(capabilities.capability_count);
    for (EngineMediaExportCapability& entry : entries) {
        entry = engine_media_export_capability_defaults_v1();
    }
    ASSERT_TRUE(session.getCapabilities(
        &capabilities,
        entries.data(),
        static_cast<std::uint32_t>(entries.size())));

    for (const EngineMediaExportCapability& entry : entries) {
        EXPECT_TRUE(
            entry.has_hardware_encoder != 0u ||
            entry.has_software_encoder != 0u);
        if (entry.has_hardware_encoder != 0u) {
            EXPECT_NE(entry.hardware_encoder_id[0], '\0');
            EXPECT_NE(entry.hardware_encoder_name[0], '\0');
        }
        if (entry.has_software_encoder != 0u) {
            EXPECT_NE(entry.software_encoder_id[0], '\0');
            EXPECT_NE(entry.software_encoder_name[0], '\0');
        }
        EXPECT_EQ(entry.supports_audio, 1u);
        EXPECT_NE(entry.audio_encoder_id[0], '\0');
        EXPECT_NE(entry.audio_encoder_name[0], '\0');
    }

    EXPECT_TRUE(has_capability(
        entries,
        ENGINE_MEDIA_EXPORT_CONTAINER_MP4,
        ENGINE_MEDIA_EXPORT_CODEC_H264,
        "libopenh264"));
    EXPECT_TRUE(has_capability(
        entries,
        ENGINE_MEDIA_EXPORT_CONTAINER_WEBM,
        ENGINE_MEDIA_EXPORT_CODEC_VP8,
        "libvpx"));
    EXPECT_TRUE(has_capability(
        entries,
        ENGINE_MEDIA_EXPORT_CONTAINER_WEBM,
        ENGINE_MEDIA_EXPORT_CODEC_VP9,
        "libvpx-vp9"));
    EXPECT_TRUE(has_capability(
        entries,
        ENGINE_MEDIA_EXPORT_CONTAINER_WEBM,
        ENGINE_MEDIA_EXPORT_CODEC_AV1,
        "libaom-av1"));
}

TEST_F(MediaExportSessionFixture, StartRejectsSecondExportAndPollAdvancesProgress) {
    auto engine = create_engine();
    ASSERT_NE(engine, nullptr);

    AnimationAPP::CompositionCreateParams project_params;
    project_params.width = 32u;
    project_params.height = 24u;
    project_params.duration_frames = 3u;
    project_params.bg_rgba = {0.0f, 0.0f, 0.0f, 0.0f};
    ASSERT_TRUE(engine->createProject(project_params));

    AnimationAPP::MediaExportSession session;
    if (!supports_mp4_h264(session)) {
        GTEST_SKIP() << "usable MP4/H.264 encoder unavailable";
    }

    const fs::path output = unique_output_path("animationapp_export_session", ".mp4");
    EngineMediaExportRequest request = engine_media_export_request_defaults_v1();
    request.composition_id = engine->activeCompositionId();
    const std::string output_string = output.string();
    request.output_path = output_string.c_str();

    std::string error_text;
    ASSERT_TRUE(session.start(engine->projectSession(), request, &error_text))
        << error_text;

    std::string second_error;
    EXPECT_FALSE(session.start(engine->projectSession(), request, &second_error));
    EXPECT_NE(second_error.find("already active"), std::string::npos);

    EngineMediaExportProgress progress = engine_media_export_progress_defaults_v1();
    for (int guard = 0; guard < 8 && session.isActive(); ++guard) {
        ASSERT_TRUE(session.poll(engine->projectSession(), &progress));
    }

    EXPECT_FALSE(session.isActive());
    EXPECT_EQ(
        progress.state,
        static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_STATE_COMPLETED));
    EXPECT_EQ(progress.total_frames, 3);
    EXPECT_EQ(progress.completed_frames, 3);
    EXPECT_TRUE(fs::exists(output));

    std::error_code error_code;
    fs::remove(output, error_code);
}

#endif
