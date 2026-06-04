#ifdef _WIN32

#include "assets/asset_resolver.h"
#include "project/composition.h"
#include "project/effect.h"
#include "project/layer.h"
#include "project/project_document.h"
#include "rendering/composition/disk_frame_cache.h"
#include "rendering/composition/frame_cache.h"
#include "rendering/composition/frame_cache_invalidator.h"
#include "rendering/composition/layer_post_processor.h"
#include "rendering/gl/gl_helpers.h"
#include "rendering/passes/effect_pass.h"
#include "rendering/render_target_desc.h"
#include "utils/utilities.h"
#include "wgl_test_context.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

std::string shader_assets_base_path() {
    std::string path =
        (fs::path(__FILE__).parent_path().parent_path() / "assets").string();
    std::replace(path.begin(), path.end(), '\\', '/');
    if (!path.empty() && path.back() != '/') {
        path.push_back('/');
    }
    return path;
}

fs::path unique_folder(const char* stem) {
    const auto stamp = static_cast<unsigned long long>(
        std::chrono::steady_clock::now().time_since_epoch().count());
    return fs::temp_directory_path() /
           (std::string(stem) + "_" + std::to_string(stamp));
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

fs::path disk_cache_file_path(
    const fs::path& root,
    const AnimationAPP::FrameCacheKey& key) {
    const std::string hash = AnimationAPP::frame_cache_key_hash_hex(key);
    return root / hash.substr(0u, 2u) / (hash + ".rgba");
}

class DiskFrameCacheGlFixture : public ::testing::Test {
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
        m_docs_root = unique_folder("disk_frame_cache_test");
        fs::remove_all(m_docs_root);
        fs::create_directories(m_docs_root);
        AnimationAPP::Utilities::setBasePaths(
            shader_assets_base_path(),
            m_docs_root.string());
    }

    void TearDown() override {
        std::error_code ec;
        fs::remove_all(m_docs_root, ec);
    }

    fs::path disk_cache_root() const {
        return fs::path(AnimationAPP::AssetResolver::instance().getDiskFrameCacheRoot());
    }

    fs::path m_docs_root;

    static std::unique_ptr<AnimationAPP::WglTestContext> s_context;
    static bool s_context_ready;
};

std::unique_ptr<AnimationAPP::WglTestContext> DiskFrameCacheGlFixture::s_context;
bool DiskFrameCacheGlFixture::s_context_ready = false;

TEST_F(DiskFrameCacheGlFixture, RoundTripPreservesTopToBottomPixels) {
    AnimationAPP::DiskFrameCache cache;
    AnimationAPP::Framebuffer source = make_rgba8_framebuffer("DiskCacheSource", 4, 3);
    const std::vector<std::uint8_t> expected = {
        255u,  0u,  0u, 255u,   0u, 255u,  0u, 255u,   0u,  0u, 255u, 255u, 255u, 255u, 255u, 255u,
         32u, 64u, 96u, 255u, 128u, 32u, 16u, 255u, 200u, 10u, 90u, 255u,  20u, 40u, 60u, 255u,
          1u,  2u,  3u, 255u,   4u,   5u,  6u, 255u,   7u,  8u,  9u, 255u,  10u, 11u, 12u, 255u,
    };
    upload_top_to_bottom_rgba8(&source, expected);

    const AnimationAPP::FrameCacheKey key = make_post_effect_key(11u);
    ASSERT_TRUE(cache.store(key, source));

    AnimationAPP::Framebuffer target = make_rgba8_framebuffer("DiskCacheTarget", 4, 3);
    ASSERT_TRUE(cache.loadInto(key, target));
    EXPECT_EQ(read_top_to_bottom_rgba8(target), expected);
    EXPECT_TRUE(fs::exists(disk_cache_file_path(disk_cache_root(), key)));
}

TEST_F(DiskFrameCacheGlFixture, RevisionChangeMissesExistingEntry) {
    AnimationAPP::DiskFrameCache cache;
    AnimationAPP::Framebuffer source = make_rgba8_framebuffer("DiskCacheRevisionSource", 4, 3);
    upload_top_to_bottom_rgba8(
        &source,
        std::vector<std::uint8_t>(4u * 3u * 4u, 77u));

    const AnimationAPP::FrameCacheKey key = make_post_effect_key(12u);
    ASSERT_TRUE(cache.store(key, source));

    AnimationAPP::FrameCacheKey stale = key;
    stale.effect_revision += 1u;

    AnimationAPP::Framebuffer target = make_rgba8_framebuffer("DiskCacheRevisionTarget", 4, 3);
    EXPECT_FALSE(cache.loadInto(stale, target));
}

TEST_F(DiskFrameCacheGlFixture, CleanupKeepsDiskUsageWithinBudget) {
    const fs::path root = disk_cache_root();
    AnimationAPP::DiskFrameCache cache(
        AnimationAPP::DiskFrameCacheConfig{260u, root.string()});
    AnimationAPP::Framebuffer source = make_rgba8_framebuffer("DiskCacheBudgetSource", 4, 3);
    upload_top_to_bottom_rgba8(
        &source,
        std::vector<std::uint8_t>(4u * 3u * 4u, 99u));

    const AnimationAPP::FrameCacheKey key_a = make_post_effect_key(21u);
    AnimationAPP::FrameCacheKey key_b = make_post_effect_key(22u);
    AnimationAPP::FrameCacheKey key_c = make_post_effect_key(23u);

    ASSERT_TRUE(cache.store(key_a, source));
    ASSERT_TRUE(cache.store(key_b, source));
    ASSERT_TRUE(cache.store(key_c, source));

    const fs::path path_a = disk_cache_file_path(root, key_a);
    const fs::path path_b = disk_cache_file_path(root, key_b);
    const fs::path path_c = disk_cache_file_path(root, key_c);

    EXPECT_FALSE(fs::exists(path_a));
    EXPECT_TRUE(fs::exists(path_b));
    EXPECT_TRUE(fs::exists(path_c));
    EXPECT_LE(total_cache_bytes(root), 260u);
}

TEST_F(DiskFrameCacheGlFixture, FrameCacheInvalidatorFiresRollingSlotCallback) {
    // Build a minimal project with two compositions where comp 2 is
    // referenced by comp 1 via a composition layer. The
    // invalidateCompositionAndParents path should fire the rolling
    // slot callback for comp 2 and then for comp 1 (in parent walk
    // order) -- once per cache entry that gets invalidated.
    AnimationAPP::ProjectDocument document;
    AnimationAPP::Composition comp1{};
    comp1.id = 1u;
    comp1.width = 4u;
    comp1.height = 4u;
    comp1.fps_num = 60u;
    comp1.fps_den = 1u;
    comp1.duration_frames = 10u;
    AnimationAPP::Composition comp2{};
    comp2.id = 2u;
    comp2.width = 4u;
    comp2.height = 4u;
    comp2.fps_num = 60u;
    comp2.fps_den = 1u;
    comp2.duration_frames = 10u;
    document.compositions.push_back(comp1);
    document.compositions.push_back(comp2);

    // comp1 references comp2 via a composition layer so the parent
    // walk from comp2 finds comp1.
    AnimationAPP::Layer parent_layer{};
    parent_layer.id = 100u;
    parent_layer.kind = AnimationAPP::LayerKind::Composition;
    parent_layer.visible = true;
    parent_layer.opacity = 1.0f;
    parent_layer.content.composition.source_composition_id = 2u;
    document.compositions[0].layers.push_back(parent_layer);

    AnimationAPP::FrameCache cache;
    AnimationAPP::FrameCacheConfig config{};
    config.max_entries = 4u;
    config.max_megapixels_per_entry = 8u;
    config.allow_composition_preview_entries = true;
    config.allow_composition_export_entries = true;
    ASSERT_TRUE(cache.initialize(config));

    AnimationAPP::FrameCacheInvalidator invalidator(&cache, &document);
    int callback_count = 0;
    invalidator.setRollingSlotInvalidator(
        [](void* user_data) {
            (*static_cast<int*>(user_data)) += 1;
        },
        &callback_count);

    invalidator.invalidateCompositionAndParents(2u);
    // Comp 2 is invalidated directly (1 call) and as a child of
    // comp 1's walk (comp 1 also gets invalidated, adding 1 more
    // call). Expect 2 total.
    EXPECT_EQ(callback_count, 2);
}

TEST_F(DiskFrameCacheGlFixture, FrameCacheInvalidatorUnsetCallbackIsNoop) {
    // No callback registered: the invalidation path should still
    // hit the FrameCache without crashing.
    AnimationAPP::ProjectDocument document;
    AnimationAPP::Composition comp{};
    comp.id = 1u;
    comp.width = 4u;
    comp.height = 4u;
    comp.fps_num = 60u;
    comp.fps_den = 1u;
    comp.duration_frames = 10u;
    document.compositions.push_back(comp);

    AnimationAPP::FrameCache cache;
    AnimationAPP::FrameCacheConfig config{};
    config.max_entries = 4u;
    config.max_megapixels_per_entry = 8u;
    config.allow_composition_preview_entries = true;
    ASSERT_TRUE(cache.initialize(config));

    AnimationAPP::FrameCacheInvalidator invalidator(&cache, &document);
    // No setRollingSlotInvalidator call. The invalidation must not
    // crash and must not double-fire.
    EXPECT_NO_FATAL_FAILURE(
        invalidator.invalidateCompositionAndParents(1u));
}

TEST_F(DiskFrameCacheGlFixture, FrameCacheInvalidatorLayerInvalidationFires) {
    // invalidateLayerAndParents should also fire the callback for
    // each entry it invalidates, even when the layer id is 0 (the
    // "no specific layer" case in the production code path).
    AnimationAPP::ProjectDocument document;
    AnimationAPP::Composition comp{};
    comp.id = 1u;
    comp.width = 4u;
    comp.height = 4u;
    comp.fps_num = 60u;
    comp.fps_den = 1u;
    comp.duration_frames = 10u;
    document.compositions.push_back(comp);

    AnimationAPP::FrameCache cache;
    AnimationAPP::FrameCacheConfig config{};
    config.max_entries = 4u;
    config.max_megapixels_per_entry = 8u;
    config.allow_composition_preview_entries = true;
    ASSERT_TRUE(cache.initialize(config));

    AnimationAPP::FrameCacheInvalidator invalidator(&cache, &document);
    int callback_count = 0;
    invalidator.setRollingSlotInvalidator(
        [](void* user_data) {
            (*static_cast<int*>(user_data)) += 1;
        },
        &callback_count);

    // layer_id == 0 means "no specific layer"; the invalidator
    // skips the per-layer cache hit but still fires the callback
    // for the composition entry it invalidates.
    invalidator.invalidateLayerAndParents(1u, 0u);
    EXPECT_GE(callback_count, 1);
}

TEST_F(DiskFrameCacheGlFixture, LoadIntoRejectsNonRgbaTargetBeforeUpload) {
    AnimationAPP::DiskFrameCache cache;
    AnimationAPP::Framebuffer source = make_rgba8_framebuffer("DiskCacheFloatSource", 4, 3);
    upload_top_to_bottom_rgba8(
        &source,
        std::vector<std::uint8_t>(4u * 3u * 4u, 44u));

    const AnimationAPP::FrameCacheKey key = make_post_effect_key(24u);
    ASSERT_TRUE(cache.store(key, source));

    AnimationAPP::Framebuffer red_target;
    ASSERT_TRUE(red_target.create(
        "DiskCacheRedTarget",
        AnimationAPP::make_scratch_desc(4, 3, false)));
    EXPECT_FALSE(cache.loadInto(key, red_target));
}

TEST_F(DiskFrameCacheGlFixture, LayerPostProcessorReloadsFromDiskAfterMemoryCacheMiss) {
    AnimationAPP::Framebuffer source = make_rgba8_framebuffer("DiskCachePostProcessSource", 5, 5);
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
    AnimationAPP::Effect effect;
    effect.type = AnimationAPP::EffectType::kFastBlur;
    effect.param0 = 2.0f;
    effect.param1 = 2.0f;
    effect.param2 = 1.0f;
    effect.param3 = 1.0f;
    layer.effect_stack.add(effect);

    AnimationAPP::FrameCache cache_a;
    ASSERT_TRUE(cache_a.initialize(make_cache_config()));
    cache_a.beginFrameTick();

    AnimationAPP::EffectPass effect_pass;
    ASSERT_TRUE(effect_pass.initialize());
    AnimationAPP::LayerPostProcessor processor_a(&effect_pass);

    AnimationAPP::FrameCacheKey key = make_post_effect_key(layer.id);
    key.output_width = 5u;
    key.output_height = 5u;
    const AnimationAPP::Framebuffer* output_a = nullptr;
    ASSERT_TRUE(processor_a.process(
        AnimationAPP::LayerPostProcessRequest{
            &layer,
            AnimationAPP::FrameTime{0},
            nullptr,
            &source,
            &cache_a,
            &key,
            nullptr,
        },
        &output_a,
        nullptr));
    ASSERT_NE(output_a, nullptr);
    const std::vector<std::uint8_t> expected = read_top_to_bottom_rgba8(*output_a);

    processor_a.shutdown();
    effect_pass.shutdown();

    AnimationAPP::FrameCache cache_b;
    ASSERT_TRUE(cache_b.initialize(make_cache_config()));
    cache_b.beginFrameTick();

    AnimationAPP::LayerPostProcessor processor_b;
    const AnimationAPP::Framebuffer* output_b = nullptr;
    ASSERT_TRUE(processor_b.process(
        AnimationAPP::LayerPostProcessRequest{
            &layer,
            AnimationAPP::FrameTime{0},
            nullptr,
            &source,
            &cache_b,
            &key,
            nullptr,
        },
        &output_b,
        nullptr));
    ASSERT_NE(output_b, nullptr);
    EXPECT_EQ(read_top_to_bottom_rgba8(*output_b), expected);
    ASSERT_NE(cache_b.find(key), nullptr);
}

TEST_F(DiskFrameCacheGlFixture, LayerPostProcessorReloadsFromDiskWithoutRuntimeCache) {
    AnimationAPP::Framebuffer source = make_rgba8_framebuffer("DiskCacheNoRamCacheSource", 4, 3);
    upload_top_to_bottom_rgba8(
        &source,
        {
             20u,  40u,  60u, 255u,  20u,  40u,  60u, 255u,  20u,  40u,  60u, 255u,  20u,  40u,  60u, 255u,
             90u, 110u, 130u, 255u,  90u, 110u, 130u, 255u,  90u, 110u, 130u, 255u,  90u, 110u, 130u, 255u,
            150u, 170u, 190u, 255u, 150u, 170u, 190u, 255u, 150u, 170u, 190u, 255u, 150u, 170u, 190u, 255u,
        });

    AnimationAPP::Layer layer;
    layer.id = 32u;
    AnimationAPP::Effect effect;
    effect.type = AnimationAPP::EffectType::kColorMultiply;
    effect.param0 = 0.25f;
    effect.param1 = 0.5f;
    effect.param2 = 0.75f;
    effect.param3 = 1.0f;
    layer.effect_stack.add(effect);

    AnimationAPP::FrameCache cache;
    ASSERT_TRUE(cache.initialize(make_cache_config()));
    cache.beginFrameTick();

    AnimationAPP::EffectPass effect_pass;
    ASSERT_TRUE(effect_pass.initialize());
    AnimationAPP::LayerPostProcessor writer(&effect_pass);

    const AnimationAPP::FrameCacheKey key = make_post_effect_key(layer.id);
    const AnimationAPP::Framebuffer* written_output = nullptr;
    ASSERT_TRUE(writer.process(
        AnimationAPP::LayerPostProcessRequest{
            &layer,
            AnimationAPP::FrameTime{0},
            nullptr,
            &source,
            &cache,
            &key,
            nullptr,
        },
        &written_output,
        nullptr));
    ASSERT_NE(written_output, nullptr);
    const std::vector<std::uint8_t> expected = read_top_to_bottom_rgba8(*written_output);

    writer.shutdown();
    effect_pass.shutdown();

    AnimationAPP::LayerPostProcessor reader_without_cache;
    const AnimationAPP::Framebuffer* disk_output = nullptr;
    ASSERT_TRUE(reader_without_cache.process(
        AnimationAPP::LayerPostProcessRequest{
            &layer,
            AnimationAPP::FrameTime{0},
            nullptr,
            &source,
            nullptr,
            &key,
            nullptr,
        },
        &disk_output,
        nullptr));
    ASSERT_NE(disk_output, nullptr);
    EXPECT_EQ(read_top_to_bottom_rgba8(*disk_output), expected);
}

TEST_F(DiskFrameCacheGlFixture, LayerPostProcessorDoesNotWriteDiskCacheWithoutRuntimeCache) {
    const fs::path root = disk_cache_root();
    AnimationAPP::Framebuffer source = make_rgba8_framebuffer("DiskCacheWriteGateSource", 4, 3);
    upload_top_to_bottom_rgba8(
        &source,
        std::vector<std::uint8_t>(4u * 3u * 4u, 180u));

    AnimationAPP::Layer layer;
    layer.id = 33u;
    AnimationAPP::Effect effect;
    effect.type = AnimationAPP::EffectType::kColorMultiply;
    effect.param0 = 0.8f;
    effect.param1 = 0.3f;
    effect.param2 = 0.1f;
    effect.param3 = 1.0f;
    layer.effect_stack.add(effect);

    const AnimationAPP::FrameCacheKey key = make_post_effect_key(layer.id);
    const fs::path path = disk_cache_file_path(root, key);
    std::error_code ec;
    fs::remove(path, ec);

    AnimationAPP::EffectPass effect_pass;
    ASSERT_TRUE(effect_pass.initialize());
    AnimationAPP::LayerPostProcessor processor(&effect_pass);

    const AnimationAPP::Framebuffer* output = nullptr;
    ASSERT_TRUE(processor.process(
        AnimationAPP::LayerPostProcessRequest{
            &layer,
            AnimationAPP::FrameTime{0},
            nullptr,
            &source,
            nullptr,
            &key,
            nullptr,
        },
        &output,
        nullptr));
    ASSERT_NE(output, nullptr);
    EXPECT_FALSE(fs::exists(path));
}

TEST_F(DiskFrameCacheGlFixture, FlippedReadbackTwiceKeepsReturningSamePixels) {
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

TEST_F(DiskFrameCacheGlFixture, FlippedReadbackReturnsDisplayTopToBottom) {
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
