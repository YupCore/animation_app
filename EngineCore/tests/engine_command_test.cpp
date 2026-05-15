#ifdef _WIN32

#include "wgl_test_context.h"

#include "brush_engine/brush.h"
#include "engine_api.h"

#include <gtest/gtest.h>
#include <serializer.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include <glm.hpp>

namespace {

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
        ("animationapp_engine_command_" + std::to_string(stamp));
    std::filesystem::create_directories(path);
    std::string result = path.string();
    std::replace(result.begin(), result.end(), '\\', '/');
    return result;
}

template <typename TValue>
bool encode_payload(
    const TValue& value,
    std::vector<std::uint8_t>* out_payload,
    std::string* error) {
    try {
        std::vector<unsigned char> buffer;
        zpp::serializer::memory_output_archive archive(buffer);
        archive(value);
        out_payload->assign(buffer.begin(), buffer.end());
        if (error) {
            error->clear();
        }
        return true;
    } catch (const std::exception& ex) {
        if (error) {
            *error = ex.what();
        }
        return false;
    }
}

template <typename TValue>
bool decode_payload(
    const std::uint8_t* payload,
    std::size_t payload_size,
    TValue* out_value,
    std::string* error) {
    try {
        const auto* bytes = reinterpret_cast<const unsigned char*>(payload);
        zpp::serializer::memory_view_input_archive archive(bytes, payload_size);
        archive(*out_value);
        if (archive.offset() != payload_size) {
            if (error) {
                *error = "payload has trailing bytes";
            }
            return false;
        }
        if (error) {
            error->clear();
        }
        return true;
    } catch (const std::exception& ex) {
        if (error) {
            *error = ex.what();
        }
        return false;
    }
}

class EngineCommandFixture : public ::testing::Test {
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

    static std::unique_ptr<AnimationAPP::WglTestContext> s_context;
    static bool s_context_ready;

    void* m_handle = nullptr;
    std::string m_assets_path;
    std::string m_docs_path;
};

std::unique_ptr<AnimationAPP::WglTestContext> EngineCommandFixture::s_context;
bool EngineCommandFixture::s_context_ready = false;

} // namespace

TEST_F(EngineCommandFixture, BrushSettingsCommandsUseActivePaintRuntime) {
    create_engine();

    EngineResponse initial = engine_post_command(
        m_handle,
        ENGINE_COMMAND_BRUSH_SETTINGS_GET,
        nullptr,
        0u);
    ASSERT_EQ(initial.statusCode, 0) << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(initial.payload, nullptr);
    ASSERT_GT(initial.payload_size, 0u);

    AnimationAPP::BrushSettings settings;
    std::string error;
    ASSERT_TRUE(decode_payload(
        initial.payload,
        initial.payload_size,
        &settings,
        &error)) << error;

    settings.name = "Command Brush";
    settings.size = AnimationAPP::ParameterSettings(
        23.0f,
        AnimationAPP::InputSource::Constant);
    settings.color = glm::vec4(0.25f, 0.5f, 0.75f, 1.0f);

    std::vector<std::uint8_t> payload;
    ASSERT_TRUE(encode_payload(settings, &payload, &error)) << error;
    EngineResponse set_response = engine_post_command(
        m_handle,
        ENGINE_COMMAND_BRUSH_SETTINGS_SET,
        payload.data(),
        payload.size());
    ASSERT_EQ(set_response.statusCode, 0)
        << (engine_last_error() ? engine_last_error() : "");

    EngineResponse after_set = engine_post_command(
        m_handle,
        ENGINE_COMMAND_BRUSH_SETTINGS_GET,
        nullptr,
        0u);
    ASSERT_EQ(after_set.statusCode, 0)
        << (engine_last_error() ? engine_last_error() : "");
    AnimationAPP::BrushSettings decoded;
    ASSERT_TRUE(decode_payload(
        after_set.payload,
        after_set.payload_size,
        &decoded,
        &error)) << error;

    EXPECT_EQ(decoded.name, "Command Brush");
    EXPECT_FLOAT_EQ(decoded.size.baseValue, 23.0f);
    EXPECT_FLOAT_EQ(decoded.color.x, 0.25f);
    EXPECT_FLOAT_EQ(decoded.color.y, 0.5f);
    EXPECT_FLOAT_EQ(decoded.color.z, 0.75f);
    EXPECT_FLOAT_EQ(decoded.color.w, 1.0f);
}

TEST_F(EngineCommandFixture, BrushPresetListDoesNotNeedCommandPayload) {
    create_engine();

    EngineResponse response = engine_post_command(
        m_handle,
        ENGINE_COMMAND_BRUSH_PRESET_LIST,
        nullptr,
        0u);

    ASSERT_EQ(response.statusCode, 0) << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(response.payload, nullptr);
    ASSERT_GT(response.payload_size, 0u);
}

#endif // _WIN32
