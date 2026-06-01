#ifdef _WIN32

#include "wgl_test_context.h"

#include "rendering/composition/frame_cache.h"

#include <gtest/gtest.h>

#include <memory>

namespace {

AnimationAPP::FrameCacheKey make_key(
    std::uint32_t composition_id,
    std::int64_t frame_index,
    std::uint64_t composition_revision,
    std::uint64_t layer_stack_revision,
    std::uint64_t onion_skin_revision) {
    AnimationAPP::FrameCacheKey key;
    key.tier = AnimationAPP::FrameCacheTier::CompositionPreview;
    key.composition_id = composition_id;
    key.frame_index = frame_index;
    key.output_width = 8u;
    key.output_height = 8u;
    key.quality_tier = 0u;
    key.composition_revision = composition_revision;
    key.layer_stack_revision = layer_stack_revision;
    key.onion_skin_revision = onion_skin_revision;
    return key;
}

class FrameCacheGlFixture : public ::testing::Test {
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

    static std::unique_ptr<AnimationAPP::WglTestContext> s_context;
    static bool s_context_ready;
};

std::unique_ptr<AnimationAPP::WglTestContext> FrameCacheGlFixture::s_context;
bool FrameCacheGlFixture::s_context_ready = false;

TEST_F(FrameCacheGlFixture, ExactKeyHitReturnsCachedTarget) {
    AnimationAPP::FrameCache cache;
    ASSERT_TRUE(cache.initialize({2u, 8u}));

    const AnimationAPP::FrameCacheKey key = make_key(1u, 0, 10u, 20u, 30u);
    cache.beginFrameTick();
    AnimationAPP::Framebuffer* write = cache.acquireWriteTarget(key, 8, 8);
    ASSERT_NE(write, nullptr);
    const GLuint write_id = write->getID();
    cache.markFilled(key);

    cache.beginFrameTick();
    AnimationAPP::Framebuffer* hit = cache.find(key);
    ASSERT_NE(hit, nullptr);
    EXPECT_EQ(hit->getID(), write_id);
    EXPECT_EQ(cache.stats().hits, 1u);
    EXPECT_EQ(cache.stats().misses, 0u);
    EXPECT_EQ(cache.stats().stores, 1u);
}

TEST_F(FrameCacheGlFixture, FrameIndexMismatchCausesMiss) {
    AnimationAPP::FrameCache cache;
    ASSERT_TRUE(cache.initialize({2u, 8u}));

    const AnimationAPP::FrameCacheKey key = make_key(1u, 0, 10u, 20u, 30u);
    cache.beginFrameTick();
    ASSERT_NE(cache.acquireWriteTarget(key, 8, 8), nullptr);
    cache.markFilled(key);

    AnimationAPP::FrameCacheKey mismatch = key;
    mismatch.frame_index = 1;
    cache.beginFrameTick();
    EXPECT_EQ(cache.find(mismatch), nullptr);
}

TEST_F(FrameCacheGlFixture, CacheTierMismatchCausesMiss) {
    AnimationAPP::FrameCache cache;
    ASSERT_TRUE(cache.initialize({2u, 8u}));

    const AnimationAPP::FrameCacheKey key = make_key(1u, 0, 10u, 20u, 30u);
    cache.beginFrameTick();
    ASSERT_NE(cache.acquireWriteTarget(key, 8, 8), nullptr);
    cache.markFilled(key);

    AnimationAPP::FrameCacheKey mismatch = key;
    mismatch.tier = AnimationAPP::FrameCacheTier::CompositionExport;
    cache.beginFrameTick();
    EXPECT_EQ(cache.find(mismatch), nullptr);
}

TEST_F(FrameCacheGlFixture, CompositionRevisionMismatchCausesMiss) {
    AnimationAPP::FrameCache cache;
    ASSERT_TRUE(cache.initialize({2u, 8u}));

    const AnimationAPP::FrameCacheKey key = make_key(1u, 0, 10u, 20u, 30u);
    cache.beginFrameTick();
    ASSERT_NE(cache.acquireWriteTarget(key, 8, 8), nullptr);
    cache.markFilled(key);

    AnimationAPP::FrameCacheKey mismatch = key;
    mismatch.composition_revision = 11u;
    cache.beginFrameTick();
    EXPECT_EQ(cache.find(mismatch), nullptr);
}

TEST_F(FrameCacheGlFixture, LayerRevisionMismatchCausesMiss) {
    AnimationAPP::FrameCache cache;
    ASSERT_TRUE(cache.initialize({2u, 8u}));

    const AnimationAPP::FrameCacheKey key = make_key(1u, 0, 10u, 20u, 30u);
    cache.beginFrameTick();
    ASSERT_NE(cache.acquireWriteTarget(key, 8, 8), nullptr);
    cache.markFilled(key);

    AnimationAPP::FrameCacheKey mismatch = key;
    mismatch.layer_stack_revision = 21u;
    cache.beginFrameTick();
    EXPECT_EQ(cache.find(mismatch), nullptr);
}

TEST_F(FrameCacheGlFixture, OnionSkinRevisionMismatchCausesMiss) {
    AnimationAPP::FrameCache cache;
    ASSERT_TRUE(cache.initialize({2u, 8u}));

    const AnimationAPP::FrameCacheKey key = make_key(1u, 0, 10u, 20u, 30u);
    cache.beginFrameTick();
    ASSERT_NE(cache.acquireWriteTarget(key, 8, 8), nullptr);
    cache.markFilled(key);

    AnimationAPP::FrameCacheKey mismatch = key;
    mismatch.onion_skin_revision = 31u;
    cache.beginFrameTick();
    EXPECT_EQ(cache.find(mismatch), nullptr);
}

TEST_F(FrameCacheGlFixture, SettingsRevisionMismatchCausesMiss) {
    AnimationAPP::FrameCache cache;
    ASSERT_TRUE(cache.initialize({2u, 8u}));

    const AnimationAPP::FrameCacheKey key = make_key(1u, 0, 10u, 20u, 30u);
    cache.beginFrameTick();
    ASSERT_NE(cache.acquireWriteTarget(key, 8, 8), nullptr);
    cache.markFilled(key);

    AnimationAPP::FrameCacheKey mismatch = key;
    mismatch.settings_revision = 41u;
    cache.beginFrameTick();
    EXPECT_EQ(cache.find(mismatch), nullptr);
}

TEST_F(FrameCacheGlFixture, BoundedCapacityEvictsLeastRecentlyUsed) {
    AnimationAPP::FrameCache cache;
    ASSERT_TRUE(cache.initialize({2u, 8u}));

    const AnimationAPP::FrameCacheKey key1 = make_key(1u, 0, 10u, 20u, 30u);
    const AnimationAPP::FrameCacheKey key2 = make_key(1u, 1, 10u, 20u, 30u);
    const AnimationAPP::FrameCacheKey key3 = make_key(1u, 2, 10u, 20u, 30u);

    cache.beginFrameTick();
    ASSERT_NE(cache.acquireWriteTarget(key1, 8, 8), nullptr);
    cache.markFilled(key1);

    cache.beginFrameTick();
    ASSERT_NE(cache.acquireWriteTarget(key2, 8, 8), nullptr);
    cache.markFilled(key2);

    cache.beginFrameTick();
    ASSERT_NE(cache.find(key1), nullptr);

    cache.beginFrameTick();
    ASSERT_NE(cache.acquireWriteTarget(key3, 8, 8), nullptr);
    cache.markFilled(key3);

    cache.beginFrameTick();
    EXPECT_NE(cache.find(key1), nullptr);
    EXPECT_EQ(cache.find(key2), nullptr);
    EXPECT_NE(cache.find(key3), nullptr);
    EXPECT_EQ(cache.stats().evictions, 1u);
}

TEST_F(FrameCacheGlFixture, InvalidateCompositionClearsOnlyMatchingEntries) {
    AnimationAPP::FrameCache cache;
    ASSERT_TRUE(cache.initialize({3u, 8u}));

    const AnimationAPP::FrameCacheKey key_a = make_key(1u, 0, 10u, 20u, 30u);
    const AnimationAPP::FrameCacheKey key_b = make_key(2u, 0, 10u, 20u, 30u);

    cache.beginFrameTick();
    ASSERT_NE(cache.acquireWriteTarget(key_a, 8, 8), nullptr);
    cache.markFilled(key_a);
    cache.beginFrameTick();
    ASSERT_NE(cache.acquireWriteTarget(key_b, 8, 8), nullptr);
    cache.markFilled(key_b);

    cache.invalidateComposition(1u);
    EXPECT_EQ(cache.find(key_a), nullptr);
    EXPECT_NE(cache.find(key_b), nullptr);
    EXPECT_EQ(cache.stats().invalidations, 1u);
}

TEST_F(FrameCacheGlFixture, StatsCanBeReset) {
    AnimationAPP::FrameCache cache;
    ASSERT_TRUE(cache.initialize({2u, 8u}));

    const AnimationAPP::FrameCacheKey key = make_key(1u, 0, 10u, 20u, 30u);
    cache.beginFrameTick();
    EXPECT_EQ(cache.find(key), nullptr);
    ASSERT_NE(cache.acquireWriteTarget(key, 8, 8), nullptr);
    cache.markFilled(key);
    cache.beginFrameTick();
    EXPECT_NE(cache.find(key), nullptr);
    cache.invalidateAll();

    EXPECT_GT(cache.stats().hits, 0u);
    EXPECT_GT(cache.stats().misses, 0u);
    EXPECT_GT(cache.stats().stores, 0u);
    EXPECT_GT(cache.stats().invalidations, 0u);

    cache.resetStats();

    EXPECT_EQ(cache.stats().hits, 0u);
    EXPECT_EQ(cache.stats().misses, 0u);
    EXPECT_EQ(cache.stats().stores, 0u);
    EXPECT_EQ(cache.stats().invalidations, 0u);
    EXPECT_EQ(cache.stats().evictions, 0u);
}

} // namespace

#endif
