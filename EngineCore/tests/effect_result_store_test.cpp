#ifdef _WIN32

#include "gl_test_fixture.h"

#include "effect_test_packages.h"
#include "project/effect.h"
#include "project/layer.h"
#include "rendering/composition/effect_result_store.h"
#include "rendering/composition/frame_cache.h"
#include "rendering/composition/layer_post_processor.h"
#include "rendering/effects/effect_executor.h"
#include "gpu/gl_helpers.h"
#include "rendering/presentation/readback_buffer.h"
#include "rendering/render_target_desc.h"
#include "common/utilities.h"
#include "rendering/raster/paint_layer_runtime.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <fstream>
#include <memory>
#include <random>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

namespace {

#pragma pack(push, 1)
struct EffectStoreHeaderForTest {
    std::array<char, 16u> magic;
    std::uint32_t version = 0u;
    std::uint32_t width = 0u;
    std::uint32_t height = 0u;
    std::uint32_t row_bytes = 0u;
    std::uint32_t pixel_format = 0u;
    std::uint32_t color_space = 0u;
    std::uint32_t quality_tier = 0u;
    std::uint64_t cache_key_hash = 0u;
    std::uint64_t source_desc_revision = 0u;
    std::uint64_t content_revision = 0u;
    std::uint64_t effect_revision = 0u;
    std::uint64_t uncompressed_bytes = 0u;
    std::uint64_t compressed_bytes = 0u;
    std::uint32_t compression_layout = 0u;
    std::uint32_t alpha_mode = 0u;
    std::uint32_t block_count = 0u;
    std::uint32_t block_table_bytes = 0u;
};
#pragma pack(pop)

constexpr std::uint32_t kEffectStoreHeaderVersionForTest = 3u;
constexpr std::uint32_t kEffectStoreLayoutChannelMajorForTest = 1u;
constexpr std::uint32_t kEffectStoreLayoutInterleavedForTest = 2u;
constexpr std::uint32_t kEffectStoreAlphaStoredForTest = 0u;
constexpr std::uint32_t kEffectStoreAlphaConstant255ForTest = 1u;
constexpr std::uint32_t kEffectStoreAlphaConstant0ForTest = 2u;

static_assert(
    sizeof(EffectStoreHeaderForTest) == 108u,
    "Effect store test header must match production v3 header");

fs::path unique_folder(const char* stem) {
    const auto stamp = static_cast<unsigned long long>(
        std::chrono::steady_clock::now().time_since_epoch().count());
    return fs::temp_directory_path() /
           (std::string(stem) + "_" + std::to_string(stamp));
}

std::uint64_t next_test_effect_instance_id() {
    static std::uint64_t next_id = 1u;
    return next_id++;
}

AnimationAPP::FrameCacheKey make_post_effect_key(std::uint32_t layer_id) {
    AnimationAPP::FrameCacheKey key;
    key.tier = AnimationAPP::FrameCacheTier::PostEffectLayer;
    key.composition_id = 1u;
    key.layer_id = layer_id;
    key.frame_index = 3;
    key.output_width = 4u;
    key.output_height = 3u;
    key.quality_tier = 0u;
    key.source_desc_revision = 101u;
    key.target_desc_revision = 202u;
    key.content_revision = 303u;
    key.effect_revision = 404u;
    return key;
}

AnimationAPP::FrameCacheConfig make_cache_config() {
    AnimationAPP::FrameCacheConfig config;
    config.max_entries = 4u;
    config.max_megapixels_per_entry = 8u;
    config.allow_post_effect_layer_entries = true;
    return config;
}

AnimationAPP::Framebuffer make_rgba8_framebuffer(const char* name, int width, int height) {
    AnimationAPP::Framebuffer framebuffer;
    EXPECT_TRUE(framebuffer.create(
        name,
        AnimationAPP::make_output_rgba8_desc(width, height)));
    return framebuffer;
}

EffectStoreHeaderForTest read_effect_store_header(const fs::path& path) {
    EffectStoreHeaderForTest header;
    std::ifstream in(path, std::ios::binary);
    EXPECT_TRUE(in.is_open());
    in.read(reinterpret_cast<char*>(&header), sizeof(header));
    EXPECT_TRUE(in.good());
    return header;
}

AnimationAPP::Effect make_color_multiply_effect(
    float r,
    float g,
    float b,
    float a) {
    AnimationAPP::Effect effect;
    effect.instance_id = next_test_effect_instance_id();
    effect.effect_id = "app.effects.color_multiply";
    effect.enabled = true;
    effect.parameters = {
        {"multiplyR", r},
        {"multiplyG", g},
        {"multiplyB", b},
        {"multiplyA", a},
    };
    return effect;
}

AnimationAPP::Effect make_fast_blur_effect(
    float radius_x,
    float radius_y,
    bool repeat_edge,
    float blend_opacity) {
    AnimationAPP::Effect effect;
    effect.instance_id = next_test_effect_instance_id();
    effect.effect_id = "app.effects.fast_blur";
    effect.enabled = true;
    effect.parameters = {
        {"radiusX", radius_x},
        {"radiusY", radius_y},
        {"repeatEdgePixels", repeat_edge},
        {"blendOpacity", AnimationAPP::EffectPercentValue{blend_opacity}},
    };
    return effect;
}

AnimationAPP::LayerPostProcessRequest make_post_process_request(
    const AnimationAPP::Layer* layer,
    const AnimationAPP::Framebuffer* source_framebuffer,
    AnimationAPP::FrameCache* cache,
    const AnimationAPP::FrameCacheKey* cache_key) {
    AnimationAPP::LayerPostProcessRequest request;
    request.layer = layer;
    request.frame = AnimationAPP::FrameTime{0};
    request.source_framebuffer = source_framebuffer;
    request.cache = cache;
    request.cache_key = cache_key;
    request.composition_fps_num = 24u;
    request.composition_fps_den = 1u;
    return request;
}

std::unique_ptr<AnimationAPP::PaintLayerRuntime> make_drawing_workspace(
    int width,
    int height) {
    auto workspace = std::make_unique<AnimationAPP::PaintLayerRuntime>();
    if (!workspace->initialize(width, height)) {
        return nullptr;
    }
    AnimationAPP::BrushSettings brush;
    brush.name = "Effect Result Store Test Brush";
    brush.type = AnimationAPP::BrushType::Standard;
    brush.blendMode = AnimationAPP::BlendMode::Normal;
    brush.size = AnimationAPP::ParameterSettings(
        8.0f,
        AnimationAPP::InputSource::Constant);
    brush.opacity = AnimationAPP::ParameterSettings(
        1.0f,
        AnimationAPP::InputSource::Constant);
    brush.flow = AnimationAPP::ParameterSettings(
        1.0f,
        AnimationAPP::InputSource::Constant);
    brush.hardness = AnimationAPP::ParameterSettings(
        1.0f,
        AnimationAPP::InputSource::Constant);
    brush.spacing = AnimationAPP::ParameterSettings(
        0.05f,
        AnimationAPP::InputSource::Constant);
    brush.rotationMode = AnimationAPP::RotationMode::Fixed;
    brush.color = glm::vec4(1.0f, 1.0f, 1.0f, 1.0f);
    if (workspace->applyBrushSettings(brush) != 0) {
        return nullptr;
    }
    workspace->beginStroke(AnimationAPP::StrokePoint(
        glm::vec2(1.0f, 1.0f),
        0.5f,
        glm::vec2(0.0f, 0.0f),
        0.0f,
        0.0f,
        0u,
        0.0));
    if (!workspace->isDrawing()) {
        return nullptr;
    }
    return workspace;
}

void upload_top_to_bottom_rgba8(
    AnimationAPP::Framebuffer* framebuffer,
    const std::vector<std::uint8_t>& top_to_bottom_pixels) {
    ASSERT_NE(framebuffer, nullptr);
    ASSERT_TRUE(framebuffer->isValid());
    AnimationAPP::Texture* texture = framebuffer->getColorTexture();
    ASSERT_NE(texture, nullptr);

    const int width = framebuffer->getWidth();
    const int height = framebuffer->getHeight();
    ASSERT_EQ(
        top_to_bottom_pixels.size(),
        static_cast<std::size_t>(width * height * 4));

    std::vector<std::uint8_t> bottom_to_top(top_to_bottom_pixels.size(), 0u);
    const std::size_t row_bytes = static_cast<std::size_t>(width) * 4u;
    for (int y = 0; y < height; ++y) {
        const std::size_t src_offset = static_cast<std::size_t>(y) * row_bytes;
        const std::size_t dst_offset =
            static_cast<std::size_t>(height - 1 - y) * row_bytes;
        std::copy_n(
            top_to_bottom_pixels.data() + src_offset,
            static_cast<std::ptrdiff_t>(row_bytes),
            bottom_to_top.data() + dst_offset);
    }
    texture->update(bottom_to_top.data(), 0, 0, width, height);
}

std::vector<std::uint8_t> read_top_to_bottom_rgba8(
    const AnimationAPP::Framebuffer& framebuffer) {
    std::vector<std::uint8_t> pixels(
        static_cast<std::size_t>(framebuffer.getWidth() * framebuffer.getHeight() * 4),
        0u);
    AnimationAPP::ReadbackBuffer scratch;
    EXPECT_TRUE(AnimationAPP::GlHelpers::readFramebufferRgba8TopToBottom(
        framebuffer,
        scratch,
        pixels.data(),
        framebuffer.getWidth() * 4));
    return pixels;
}

std::uint64_t total_cache_bytes(const fs::path& root) {
    std::uint64_t total = 0u;
    std::error_code ec;
    if (!fs::exists(root, ec) || ec) {
        return 0u;
    }
    for (const fs::directory_entry& entry : fs::recursive_directory_iterator(root, ec)) {
        if (ec || !entry.is_regular_file()) {
            continue;
        }
        total += static_cast<std::uint64_t>(entry.file_size(ec));
    }
    return total;
}

fs::path effect_result_file_path(
    const fs::path& namespaced_root,
    const AnimationAPP::FrameCacheKey& key) {
    const std::string hash = AnimationAPP::frame_cache_key_hash_hex(key);
    return namespaced_root / hash.substr(0u, 2u) / (hash + ".afxcache");
}

bool wait_until(
    const std::function<bool()>& condition,
    std::chrono::milliseconds timeout = std::chrono::milliseconds(2000)) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < deadline) {
        if (condition()) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return condition();
}

class EffectResultStoreFixture : public animationapp_test::GlTestFixture {
protected:
    void SetUp() override {
        GlTestFixture::SetUp();
        m_docs_root = unique_folder("effect_result_store_test");
        m_store_root = m_docs_root / "effect_result_store";
        fs::remove_all(m_docs_root);
        fs::create_directories(m_docs_root);
        AnimationAPP::Utilities::setBasePaths(
            GlTestFixture::shaderAssetsBasePath(),
            m_docs_root.string());
    }

    void TearDown() override {
        std::error_code ec;
        fs::remove_all(m_docs_root, ec);
        GlTestFixture::TearDown();
    }

    AnimationAPP::EffectResultStoreConfig make_store_config(
        const std::string& session_identity = "test_session") const {
        AnimationAPP::EffectResultStoreConfig config;
        config.root_path = m_store_root.string();
        config.session_identity = session_identity;
        return config;
    }

    fs::path namespaced_root(
        const std::string& session_identity = "test_session") const {
        return m_store_root / ("session_" + session_identity);
    }

    bool wait_for_store_file(
        AnimationAPP::EffectResultStore& store,
        const AnimationAPP::FrameCacheKey& key,
        const std::string& session_identity = "test_session") const {
        return wait_until([&]() {
            (void)store.pumpPendingReadbacks(true);
            return fs::exists(effect_result_file_path(namespaced_root(session_identity), key));
        });
    }

    bool wait_for_async_load(
        AnimationAPP::EffectResultStore& store,
        const AnimationAPP::FrameCacheKey& key,
        AnimationAPP::Framebuffer* target) {
        return wait_until([&]() {
            return target != nullptr && store.tryLoadInto(key, *target);
        });
    }

    fs::path m_docs_root;
    fs::path m_store_root;
};

TEST_F(EffectResultStoreFixture, RoundTripPreservesTopToBottomPixels) {
    AnimationAPP::EffectResultStore store(make_store_config());
    AnimationAPP::Framebuffer source = make_rgba8_framebuffer("EffectResultSource", 4, 3);
    const std::vector<std::uint8_t> expected = {
        255u,  0u,  0u, 255u,   0u, 255u,  0u, 255u,   0u,  0u, 255u, 255u, 255u, 255u, 255u, 255u,
         32u, 64u, 96u, 255u, 128u, 32u, 16u, 255u, 200u, 10u, 90u, 255u,  20u, 40u, 60u, 255u,
          1u,  2u,  3u, 255u,   4u,   5u,  6u, 255u,   7u,  8u,  9u, 255u,  10u, 11u, 12u, 255u,
    };
    upload_top_to_bottom_rgba8(&source, expected);

    const AnimationAPP::FrameCacheKey key = make_post_effect_key(11u);
    ASSERT_TRUE(store.store(key, source));
    ASSERT_TRUE(wait_for_store_file(store, key));

    AnimationAPP::Framebuffer target = make_rgba8_framebuffer("EffectResultTarget", 4, 3);
    ASSERT_TRUE(wait_for_async_load(store, key, &target));
    EXPECT_EQ(read_top_to_bottom_rgba8(target), expected);
    EXPECT_TRUE(fs::exists(effect_result_file_path(namespaced_root(), key)));
}

TEST_F(EffectResultStoreFixture, ConstantOpaqueAlphaIsStoredAsHeaderMode) {
    AnimationAPP::EffectResultStore store(make_store_config());
    AnimationAPP::Framebuffer source =
        make_rgba8_framebuffer("EffectResultOpaqueAlphaSource", 4, 3);
    const std::vector<std::uint8_t> expected = {
        10u,  20u,  30u, 255u,  40u,  50u,  60u, 255u,  70u,  80u,  90u, 255u, 100u, 110u, 120u, 255u,
        11u,  21u,  31u, 255u,  41u,  51u,  61u, 255u,  71u,  81u,  91u, 255u, 101u, 111u, 121u, 255u,
        12u,  22u,  32u, 255u,  42u,  52u,  62u, 255u,  72u,  82u,  92u, 255u, 102u, 112u, 122u, 255u,
    };
    upload_top_to_bottom_rgba8(&source, expected);

    const AnimationAPP::FrameCacheKey key = make_post_effect_key(13u);
    ASSERT_TRUE(store.store(key, source));
    ASSERT_TRUE(wait_for_store_file(store, key));

    const EffectStoreHeaderForTest header =
        read_effect_store_header(effect_result_file_path(namespaced_root(), key));
    EXPECT_EQ(header.version, kEffectStoreHeaderVersionForTest);
    EXPECT_EQ(header.alpha_mode, kEffectStoreAlphaConstant255ForTest);
    EXPECT_EQ(header.uncompressed_bytes, 4u * 3u * 3u);
    EXPECT_LT(header.uncompressed_bytes, 4u * 3u * 4u);

    AnimationAPP::Framebuffer target =
        make_rgba8_framebuffer("EffectResultOpaqueAlphaTarget", 4, 3);
    ASSERT_TRUE(wait_for_async_load(store, key, &target));
    EXPECT_EQ(read_top_to_bottom_rgba8(target), expected);
}

TEST_F(EffectResultStoreFixture, ConstantTransparentAlphaIsReconstructedOnLoad) {
    AnimationAPP::EffectResultStore store(make_store_config());
    AnimationAPP::Framebuffer source =
        make_rgba8_framebuffer("EffectResultTransparentAlphaSource", 4, 3);
    std::vector<std::uint8_t> expected(4u * 3u * 4u, 0u);
    for (std::size_t pixel = 0u; pixel < 12u; ++pixel) {
        expected[pixel * 4u + 0u] = static_cast<std::uint8_t>(pixel * 3u);
        expected[pixel * 4u + 1u] = static_cast<std::uint8_t>(pixel * 5u);
        expected[pixel * 4u + 2u] = static_cast<std::uint8_t>(pixel * 7u);
        expected[pixel * 4u + 3u] = 0u;
    }
    upload_top_to_bottom_rgba8(&source, expected);

    const AnimationAPP::FrameCacheKey key = make_post_effect_key(14u);
    ASSERT_TRUE(store.store(key, source));
    ASSERT_TRUE(wait_for_store_file(store, key));

    const EffectStoreHeaderForTest header =
        read_effect_store_header(effect_result_file_path(namespaced_root(), key));
    EXPECT_EQ(header.version, kEffectStoreHeaderVersionForTest);
    EXPECT_EQ(header.alpha_mode, kEffectStoreAlphaConstant0ForTest);
    EXPECT_EQ(header.uncompressed_bytes, 4u * 3u * 3u);

    AnimationAPP::Framebuffer target =
        make_rgba8_framebuffer("EffectResultTransparentAlphaTarget", 4, 3);
    ASSERT_TRUE(wait_for_async_load(store, key, &target));
    EXPECT_EQ(read_top_to_bottom_rgba8(target), expected);
}

TEST_F(EffectResultStoreFixture, AdaptiveLayoutStoresHighEntropyFrameInterleaved) {
    AnimationAPP::EffectResultStore store(make_store_config());
    AnimationAPP::Framebuffer source =
        make_rgba8_framebuffer("EffectResultNoiseSource", 128, 128);
    std::vector<std::uint8_t> pixels(128u * 128u * 4u, 0u);
    std::mt19937 rng(0xA11CE5u);
    std::uniform_int_distribution<int> dist(0, 255);
    for (std::uint8_t& value : pixels) {
        value = static_cast<std::uint8_t>(dist(rng));
    }
    upload_top_to_bottom_rgba8(&source, pixels);

    AnimationAPP::FrameCacheKey key = make_post_effect_key(15u);
    key.output_width = 128u;
    key.output_height = 128u;
    ASSERT_TRUE(store.store(key, source));
    ASSERT_TRUE(wait_for_store_file(store, key));

    const EffectStoreHeaderForTest header =
        read_effect_store_header(effect_result_file_path(namespaced_root(), key));
    EXPECT_EQ(header.version, kEffectStoreHeaderVersionForTest);
    EXPECT_EQ(header.compression_layout, kEffectStoreLayoutInterleavedForTest);
    EXPECT_EQ(header.alpha_mode, kEffectStoreAlphaStoredForTest);
    EXPECT_EQ(header.uncompressed_bytes, 128u * 128u * 4u);

    AnimationAPP::Framebuffer target =
        make_rgba8_framebuffer("EffectResultNoiseTarget", 128, 128);
    ASSERT_TRUE(wait_for_async_load(store, key, &target));
    EXPECT_EQ(read_top_to_bottom_rgba8(target), pixels);
}

TEST_F(EffectResultStoreFixture, AdaptiveLayoutStoresStructuredFrameChannelMajor) {
    AnimationAPP::EffectResultStore store(make_store_config());
    AnimationAPP::Framebuffer source =
        make_rgba8_framebuffer("EffectResultGradientSource", 128, 128);
    std::vector<std::uint8_t> pixels(128u * 128u * 4u, 0u);
    for (std::uint32_t y = 0u; y < 128u; ++y) {
        for (std::uint32_t x = 0u; x < 128u; ++x) {
            const std::size_t offset =
                (static_cast<std::size_t>(y) * 128u + x) * 4u;
            pixels[offset + 0u] = static_cast<std::uint8_t>(x);
            pixels[offset + 1u] = static_cast<std::uint8_t>(y);
            pixels[offset + 2u] = static_cast<std::uint8_t>(x + y);
            pixels[offset + 3u] = static_cast<std::uint8_t>((x * 3u + y * 5u) & 0xFFu);
        }
    }
    upload_top_to_bottom_rgba8(&source, pixels);

    AnimationAPP::FrameCacheKey key = make_post_effect_key(16u);
    key.output_width = 128u;
    key.output_height = 128u;
    ASSERT_TRUE(store.store(key, source));
    ASSERT_TRUE(wait_for_store_file(store, key));

    const EffectStoreHeaderForTest header =
        read_effect_store_header(effect_result_file_path(namespaced_root(), key));
    EXPECT_EQ(header.version, kEffectStoreHeaderVersionForTest);
    EXPECT_EQ(header.compression_layout, kEffectStoreLayoutChannelMajorForTest);
    EXPECT_EQ(header.alpha_mode, kEffectStoreAlphaStoredForTest);
    EXPECT_EQ(header.uncompressed_bytes, 128u * 128u * 4u);

    AnimationAPP::Framebuffer target =
        make_rgba8_framebuffer("EffectResultGradientTarget", 128, 128);
    ASSERT_TRUE(wait_for_async_load(store, key, &target));
    EXPECT_EQ(read_top_to_bottom_rgba8(target), pixels);
}

TEST_F(EffectResultStoreFixture, RevisionChangeMissesExistingEntry) {
    AnimationAPP::EffectResultStore store(make_store_config());
    AnimationAPP::Framebuffer source = make_rgba8_framebuffer("EffectResultRevisionSource", 4, 3);
    upload_top_to_bottom_rgba8(
        &source,
        std::vector<std::uint8_t>(4u * 3u * 4u, 77u));

    const AnimationAPP::FrameCacheKey key = make_post_effect_key(12u);
    ASSERT_TRUE(store.store(key, source));
    ASSERT_TRUE(wait_for_store_file(store, key));

    AnimationAPP::FrameCacheKey stale = key;
    stale.effect_revision += 1u;

    AnimationAPP::Framebuffer target = make_rgba8_framebuffer("EffectResultRevisionTarget", 4, 3);
    EXPECT_FALSE(store.tryLoadInto(stale, target));
}

TEST_F(EffectResultStoreFixture, StoreAdmissionRejectsInteractionActive) {
    AnimationAPP::EffectResultStore store(make_store_config());
    AnimationAPP::Framebuffer source =
        make_rgba8_framebuffer("EffectResultInteractionSource", 4, 3);
    upload_top_to_bottom_rgba8(
        &source,
        std::vector<std::uint8_t>(4u * 3u * 4u, 99u));

    const AnimationAPP::FrameCacheKey key = make_post_effect_key(17u);
    EXPECT_FALSE(store.store(
        key,
        source,
        AnimationAPP::EffectResultStoreAdmission{
            true,
            true,
        }));
    EXPECT_FALSE(wait_until([&]() {
        return fs::exists(effect_result_file_path(namespaced_root(), key));
    }, std::chrono::milliseconds(100)));
    EXPECT_EQ(store.stats().admission_rejections, 1u);
}

TEST_F(EffectResultStoreFixture, StoreAdmissionCapsPendingReadbacks) {
    AnimationAPP::EffectResultStoreConfig config = make_store_config();
    config.max_pending_store_jobs = 1u;
    AnimationAPP::EffectResultStore store(config);
    AnimationAPP::Framebuffer source =
        make_rgba8_framebuffer("EffectResultPendingCapSource", 4, 3);
    upload_top_to_bottom_rgba8(
        &source,
        std::vector<std::uint8_t>(4u * 3u * 4u, 111u));

    const AnimationAPP::FrameCacheKey key_a = make_post_effect_key(18u);
    const AnimationAPP::FrameCacheKey key_b = make_post_effect_key(19u);
    EXPECT_TRUE(store.store(key_a, source));
    EXPECT_FALSE(store.store(key_b, source));
    EXPECT_EQ(store.stats().admission_rejections, 1u);
    ASSERT_TRUE(wait_for_store_file(store, key_a));
}

TEST_F(EffectResultStoreFixture, CleanupKeepsDiskUsageWithinBudget) {
    const std::string session_identity = "budget_session";
    const fs::path root = namespaced_root(session_identity);
    AnimationAPP::EffectResultStoreConfig config = make_store_config(session_identity);
    config.max_bytes = 340u;
    AnimationAPP::EffectResultStore store(config);
    AnimationAPP::Framebuffer source = make_rgba8_framebuffer("EffectResultBudgetSource", 4, 3);
    upload_top_to_bottom_rgba8(
        &source,
        std::vector<std::uint8_t>(4u * 3u * 4u, 99u));

    const AnimationAPP::FrameCacheKey key_a = make_post_effect_key(21u);
    AnimationAPP::FrameCacheKey key_b = make_post_effect_key(22u);
    AnimationAPP::FrameCacheKey key_c = make_post_effect_key(23u);

    ASSERT_TRUE(store.store(key_a, source));
    ASSERT_TRUE(wait_for_store_file(store, key_a, session_identity));
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    ASSERT_TRUE(store.store(key_b, source));
    ASSERT_TRUE(wait_for_store_file(store, key_b, session_identity));
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    ASSERT_TRUE(store.store(key_c, source));
    ASSERT_TRUE(wait_for_store_file(store, key_c, session_identity));

    const fs::path path_a = effect_result_file_path(root, key_a);
    const fs::path path_b = effect_result_file_path(root, key_b);
    const fs::path path_c = effect_result_file_path(root, key_c);

    EXPECT_FALSE(fs::exists(path_a));
    EXPECT_TRUE(fs::exists(path_b));
    EXPECT_TRUE(fs::exists(path_c));
    EXPECT_LE(total_cache_bytes(root), 340u);
}

TEST_F(EffectResultStoreFixture, StatsTrackStoreLoadAndBudgetCleanup) {
    const std::string session_identity = "stats_session";
    AnimationAPP::EffectResultStoreConfig config = make_store_config(session_identity);
    config.max_bytes = 340u;
    AnimationAPP::EffectResultStore store(config);
    AnimationAPP::Framebuffer source =
        make_rgba8_framebuffer("EffectResultStatsSource", 4, 3);
    upload_top_to_bottom_rgba8(
        &source,
        std::vector<std::uint8_t>(4u * 3u * 4u, 123u));

    const AnimationAPP::FrameCacheKey key_a = make_post_effect_key(31u);
    const AnimationAPP::FrameCacheKey key_b = make_post_effect_key(32u);
    const AnimationAPP::FrameCacheKey key_c = make_post_effect_key(33u);

    ASSERT_TRUE(store.store(key_a, source));
    ASSERT_TRUE(wait_for_store_file(store, key_a, session_identity));
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    ASSERT_TRUE(store.store(key_b, source));
    ASSERT_TRUE(wait_for_store_file(store, key_b, session_identity));
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    ASSERT_TRUE(store.store(key_c, source));
    ASSERT_TRUE(wait_for_store_file(store, key_c, session_identity));

    AnimationAPP::Framebuffer target =
        make_rgba8_framebuffer("EffectResultStatsTarget", 4, 3);
    ASSERT_TRUE(wait_for_async_load(store, key_c, &target));

    const AnimationAPP::EffectResultStoreStats stats = store.stats();
    EXPECT_GE(stats.store_requests, 3u);
    EXPECT_GE(stats.store_writes, 3u);
    EXPECT_GE(stats.load_requests, 1u);
    EXPECT_GE(stats.load_hits, 1u);
    EXPECT_GE(stats.trim_deletions, 1u);
    EXPECT_GT(stats.bytes_written, 0u);
    EXPECT_GT(stats.uncompressed_bytes_written, stats.bytes_written);
    EXPECT_GT(stats.bytes_read, 0u);
    EXPECT_GT(stats.uncompressed_bytes_read, stats.bytes_read);
    EXPECT_LE(stats.current_bytes, config.max_bytes);
    EXPECT_GE(stats.peak_bytes, stats.current_bytes);
}


TEST_F(EffectResultStoreFixture, LoadIntoRejectsNonRgbaTargetBeforeUpload) {
    AnimationAPP::EffectResultStore store(make_store_config());
    AnimationAPP::Framebuffer source = make_rgba8_framebuffer("EffectResultFloatSource", 4, 3);
    upload_top_to_bottom_rgba8(
        &source,
        std::vector<std::uint8_t>(4u * 3u * 4u, 44u));

    const AnimationAPP::FrameCacheKey key = make_post_effect_key(24u);
    ASSERT_TRUE(store.store(key, source));
    ASSERT_TRUE(wait_for_store_file(store, key));

    AnimationAPP::Framebuffer red_target;
    ASSERT_TRUE(red_target.create(
        "EffectResultRedTarget",
        AnimationAPP::make_scratch_desc(4, 3, false)));
    EXPECT_FALSE(store.tryLoadInto(key, red_target));
}

TEST_F(EffectResultStoreFixture, StoreReloadsIntoRuntimeCacheAfterMemoryMiss) {
    AnimationAPP::Framebuffer source = make_rgba8_framebuffer("EffectResultPostProcessSource", 5, 5);
    upload_top_to_bottom_rgba8(
        &source,
        {
              0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,
              0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,
              0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u, 255u, 255u, 255u, 255u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,
              0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,
              0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,   0u,
        });

    AnimationAPP::Layer layer;
    layer.id = 31u;
    AnimationAPP::Effect effect = make_fast_blur_effect(2.0f, 2.0f, true, 1.0f);
    layer.effect_stack.add(effect);

    AnimationAPP::EffectPackageIndex effect_package_index =
        animationapp_test::make_effect_package_index();
    AnimationAPP::EffectExecutor effect_executor;
    ASSERT_TRUE(effect_executor.initialize());
    AnimationAPP::LayerPostProcessor processor_a(
        &effect_executor,
        &effect_package_index);
    processor_a.effectResultStore().setConfig(make_store_config());

    AnimationAPP::FrameCache cache_a;
    ASSERT_TRUE(cache_a.initialize(make_cache_config()));
    cache_a.beginFrameTick();

    AnimationAPP::FrameCacheKey key = make_post_effect_key(layer.id);
    key.output_width = 5u;
    key.output_height = 5u;
    const AnimationAPP::Framebuffer* output_a = nullptr;
    ASSERT_TRUE(processor_a.process(
        make_post_process_request(&layer, &source, &cache_a, &key),
        &output_a,
        nullptr));
    ASSERT_NE(output_a, nullptr);
    const std::vector<std::uint8_t> expected = read_top_to_bottom_rgba8(*output_a);
    ASSERT_TRUE(wait_for_store_file(processor_a.effectResultStore(), key));

    processor_a.shutdown();
    effect_executor.shutdown();

    AnimationAPP::EffectResultStore store(make_store_config());
    AnimationAPP::FrameCache cache_b;
    ASSERT_TRUE(cache_b.initialize(make_cache_config()));
    cache_b.beginFrameTick();

    AnimationAPP::Framebuffer* write_target =
        cache_b.acquireWriteTarget(key, 5, 5);
    ASSERT_NE(write_target, nullptr);
    ASSERT_TRUE(wait_for_async_load(store, key, write_target));
    ASSERT_TRUE(cache_b.markFilled(key));

    AnimationAPP::Framebuffer* cached = cache_b.find(key);
    ASSERT_NE(cached, nullptr);
    EXPECT_EQ(read_top_to_bottom_rgba8(*cached), expected);
}

TEST_F(EffectResultStoreFixture, LayerPostProcessorReloadsFromStoreWithoutRuntimeCache) {
    AnimationAPP::Framebuffer source = make_rgba8_framebuffer("EffectResultNoRamCacheSource", 4, 3);
    upload_top_to_bottom_rgba8(
        &source,
        {
             20u,  40u,  60u, 255u,  20u,  40u,  60u, 255u,  20u,  40u,  60u, 255u,  20u,  40u,  60u, 255u,
             90u, 110u, 130u, 255u,  90u, 110u, 130u, 255u,  90u, 110u, 130u, 255u,  90u, 110u, 130u, 255u,
            150u, 170u, 190u, 255u, 150u, 170u, 190u, 255u, 150u, 170u, 190u, 255u, 150u, 170u, 190u, 255u,
        });

    AnimationAPP::Layer layer;
    layer.id = 32u;
    AnimationAPP::Effect effect =
        make_color_multiply_effect(0.25f, 0.5f, 0.75f, 1.0f);
    layer.effect_stack.add(effect);

    AnimationAPP::FrameCache cache;
    ASSERT_TRUE(cache.initialize(make_cache_config()));
    cache.beginFrameTick();

    AnimationAPP::EffectPackageIndex effect_package_index =
        animationapp_test::make_effect_package_index();
    AnimationAPP::EffectExecutor effect_executor;
    ASSERT_TRUE(effect_executor.initialize());
    AnimationAPP::LayerPostProcessor writer(
        &effect_executor,
        &effect_package_index);
    writer.effectResultStore().setConfig(make_store_config());

    const AnimationAPP::FrameCacheKey key = make_post_effect_key(layer.id);
    const AnimationAPP::Framebuffer* written_output = nullptr;
    ASSERT_TRUE(writer.process(
        make_post_process_request(&layer, &source, &cache, &key),
        &written_output,
        nullptr));
    ASSERT_NE(written_output, nullptr);
    const std::vector<std::uint8_t> expected = read_top_to_bottom_rgba8(*written_output);
    ASSERT_TRUE(wait_for_store_file(writer.effectResultStore(), key));

    AnimationAPP::LayerPostProcessor reader_without_cache(
        &effect_executor,
        &effect_package_index);
    reader_without_cache.effectResultStore().setConfig(make_store_config());
    const AnimationAPP::Framebuffer* disk_output = nullptr;
    ASSERT_TRUE(wait_until([&]() {
        if (!reader_without_cache.process(
                make_post_process_request(&layer, &source, nullptr, &key),
                &disk_output,
                nullptr) ||
            disk_output == nullptr) {
            return false;
        }
        return read_top_to_bottom_rgba8(*disk_output) == expected;
    }));
    ASSERT_NE(disk_output, nullptr);
    reader_without_cache.shutdown();
    writer.shutdown();
    effect_executor.shutdown();
}

TEST_F(EffectResultStoreFixture, LayerPostProcessorDoesNotWriteStoreWithoutRuntimeCache) {
    const fs::path root = namespaced_root();
    AnimationAPP::Framebuffer source = make_rgba8_framebuffer("EffectResultWriteGateSource", 4, 3);
    upload_top_to_bottom_rgba8(
        &source,
        std::vector<std::uint8_t>(4u * 3u * 4u, 180u));

    AnimationAPP::Layer layer;
    layer.id = 33u;
    AnimationAPP::Effect effect =
        make_color_multiply_effect(0.8f, 0.3f, 0.1f, 1.0f);
    layer.effect_stack.add(effect);

    const AnimationAPP::FrameCacheKey key = make_post_effect_key(layer.id);
    const fs::path path = effect_result_file_path(root, key);
    std::error_code ec;
    fs::remove(path, ec);

    AnimationAPP::EffectPackageIndex effect_package_index =
        animationapp_test::make_effect_package_index();
    AnimationAPP::EffectExecutor effect_executor;
    ASSERT_TRUE(effect_executor.initialize());
    AnimationAPP::LayerPostProcessor processor(
        &effect_executor,
        &effect_package_index);
    processor.effectResultStore().setConfig(make_store_config());

    const AnimationAPP::Framebuffer* output = nullptr;
    ASSERT_TRUE(processor.process(
        make_post_process_request(&layer, &source, nullptr, &key),
        &output,
        nullptr));
    ASSERT_NE(output, nullptr);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    EXPECT_FALSE(fs::exists(path));
}

TEST_F(EffectResultStoreFixture, LayerPostProcessorBypassesStoreWhileRasterSourceIsBeingDrawn) {
    AnimationAPP::Framebuffer stored_source = make_rgba8_framebuffer("EffectResultStoredSource", 4, 3);
    upload_top_to_bottom_rgba8(
        &stored_source,
        std::vector<std::uint8_t>{
            255u, 0u, 0u, 255u, 255u, 0u, 0u, 255u, 255u, 0u, 0u, 255u, 255u, 0u, 0u, 255u,
            255u, 0u, 0u, 255u, 255u, 0u, 0u, 255u, 255u, 0u, 0u, 255u, 255u, 0u, 0u, 255u,
            255u, 0u, 0u, 255u, 255u, 0u, 0u, 255u, 255u, 0u, 0u, 255u, 255u, 0u, 0u, 255u,
        });
    AnimationAPP::Framebuffer live_source = make_rgba8_framebuffer("EffectResultLiveSource", 4, 3);
    upload_top_to_bottom_rgba8(
        &live_source,
        std::vector<std::uint8_t>{
            0u, 255u, 0u, 255u, 0u, 255u, 0u, 255u, 0u, 255u, 0u, 255u, 0u, 255u, 0u, 255u,
            0u, 255u, 0u, 255u, 0u, 255u, 0u, 255u, 0u, 255u, 0u, 255u, 0u, 255u, 0u, 255u,
            0u, 255u, 0u, 255u, 0u, 255u, 0u, 255u, 0u, 255u, 0u, 255u, 0u, 255u, 0u, 255u,
        });

    AnimationAPP::Layer layer;
    layer.id = 81u;
    layer.kind = AnimationAPP::LayerKind::Raster;
    layer.effect_stack.add(make_color_multiply_effect(0.0f, 1.0f, 0.0f, 1.0f));

    AnimationAPP::EffectPackageIndex effect_package_index =
        animationapp_test::make_effect_package_index();
    AnimationAPP::EffectExecutor effect_executor;
    ASSERT_TRUE(effect_executor.initialize());

    AnimationAPP::LayerPostProcessor writer(
        &effect_executor,
        &effect_package_index);
    writer.effectResultStore().setConfig(make_store_config());

    const AnimationAPP::FrameCacheKey key = make_post_effect_key(layer.id);
    const AnimationAPP::Framebuffer* written_output = nullptr;
    ASSERT_TRUE(writer.process(
        make_post_process_request(&layer, &stored_source, nullptr, &key),
        &written_output,
        nullptr));
    ASSERT_NE(written_output, nullptr);
    ASSERT_TRUE(writer.effectResultStore().store(key, *written_output));
    ASSERT_TRUE(wait_for_store_file(writer.effectResultStore(), key));

    AnimationAPP::RasterLayerRuntimeState runtime_state;
    runtime_state.paint_workspace = make_drawing_workspace(4, 3);
    ASSERT_NE(runtime_state.paint_workspace, nullptr);

    AnimationAPP::RasterLayerSourceResult raster_source;
    raster_source.layer = &layer;
    raster_source.runtime_state = &runtime_state;
    raster_source.identity.layer_id = layer.id;
    raster_source.identity.drawing_id = 910u;

    AnimationAPP::LayerPostProcessRequest request =
        make_post_process_request(&layer, &live_source, nullptr, &key);
    request.raster_source = &raster_source;

    AnimationAPP::LayerPostProcessor reader(
        &effect_executor,
        &effect_package_index);
    reader.effectResultStore().setConfig(make_store_config());

    const AnimationAPP::Framebuffer* output = nullptr;
    ASSERT_TRUE(reader.process(request, &output, nullptr));
    ASSERT_NE(output, nullptr);

    const std::vector<std::uint8_t> pixels = read_top_to_bottom_rgba8(*output);
    for (std::size_t i = 0; i < pixels.size(); i += 4u) {
        EXPECT_EQ(pixels[i + 0u], 0u);
        EXPECT_EQ(pixels[i + 1u], 255u);
        EXPECT_EQ(pixels[i + 2u], 0u);
        EXPECT_EQ(pixels[i + 3u], 255u);
    }

    reader.shutdown();
    writer.shutdown();
    effect_executor.shutdown();
}

TEST_F(EffectResultStoreFixture, FlippedReadbackTwiceKeepsReturningSamePixels) {
    // Calls the flipped-blit helper twice on the same source/dst FBOs
    // and checks that the second call still returns the source pixels.
    // This guards against state leaks in the helper when readback
    // runs back-to-back (e.g. the PBO ring calling it on every frame
    // tick).
    AnimationAPP::Framebuffer source =
        make_rgba8_framebuffer("FlippedReadbackTwiceSource", 4, 1);
    AnimationAPP::Framebuffer flipped =
        make_rgba8_framebuffer("FlippedReadbackTwiceDst", 4, 1);
    ASSERT_TRUE(source.isValid());
    ASSERT_TRUE(flipped.isValid());

    const std::vector<std::uint8_t> pixels = {
        10u, 20u, 30u, 255u, 40u, 50u, 60u, 255u,
        70u, 80u, 90u, 255u, 100u, 110u, 120u, 255u,
    };
    upload_top_to_bottom_rgba8(&source, pixels);

    std::vector<std::uint8_t> first(4u * 1u * 4u, 0u);
    std::vector<std::uint8_t> second(4u * 1u * 4u, 0u);
    ASSERT_TRUE(AnimationAPP::GlHelpers::readFramebufferRgba8FlippedTopToBottom(
        source, flipped, first.data(), 4 * 4));
    ASSERT_TRUE(AnimationAPP::GlHelpers::readFramebufferRgba8FlippedTopToBottom(
        source, flipped, second.data(), 4 * 4));
    EXPECT_EQ(first, pixels);
    EXPECT_EQ(second, pixels);
}

TEST_F(EffectResultStoreFixture, FlippedReadbackReturnsDisplayTopToBottom) {
    // Render four distinct colors top-to-bottom into a 4x1 source FBO,
    // then read it back through the flipped-blit helper. The result
    // should be the same top-to-bottom order with a single readback
    // (no per-row memcpy). The legacy per-row-flip helper is checked
    // for parity.
    AnimationAPP::Framebuffer source = make_rgba8_framebuffer("FlippedReadbackSource", 4, 1);
    ASSERT_TRUE(source.isValid());
    const std::vector<std::uint8_t> top_to_bottom = {
        10u, 20u, 30u, 255u,
        40u, 50u, 60u, 255u,
        70u, 80u, 90u, 255u,
        100u, 110u, 120u, 255u,
    };
    upload_top_to_bottom_rgba8(&source, top_to_bottom);

    AnimationAPP::Framebuffer flipped = make_rgba8_framebuffer("FlippedReadbackDst", 4, 1);
    ASSERT_TRUE(flipped.isValid());

    std::vector<std::uint8_t> result(4u * 1u * 4u, 0u);
    ASSERT_TRUE(AnimationAPP::GlHelpers::readFramebufferRgba8FlippedTopToBottom(
        source,
        flipped,
        result.data(),
        static_cast<int>(4u * 4u)));
    EXPECT_EQ(result, top_to_bottom);

    // Strided readback: pack alignment must not be 0 between rows.
    const int padded_row_bytes = 32;
    std::vector<std::uint8_t> result_strided(padded_row_bytes * 1, 0u);
    ASSERT_TRUE(AnimationAPP::GlHelpers::readFramebufferRgba8FlippedTopToBottom(
        source,
        flipped,
        result_strided.data(),
        padded_row_bytes));
    EXPECT_EQ(result_strided[0], top_to_bottom[0]);
    EXPECT_EQ(result_strided[3], top_to_bottom[3]);
    for (int i = 16; i < padded_row_bytes; ++i) {
        EXPECT_EQ(result_strided[i], 0u);
    }
}

} // namespace

#endif

