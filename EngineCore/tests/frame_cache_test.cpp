#ifdef _WIN32

#include "gl_test_fixture.h"

#include "rendering/composition/frame_cache.h"

#include <gtest/gtest.h>

#include <memory>

namespace {

AnimationAPP::FrameCacheConfig make_cache_config(
    std::uint32_t max_entries,
    std::uint32_t max_megapixels_per_entry,
    std::uint64_t max_bytes = 0u) {
    AnimationAPP::FrameCacheConfig config;
    config.max_entries = max_entries;
    config.max_megapixels_per_entry = max_megapixels_per_entry;
    config.max_bytes = max_bytes;
    config.allow_layer_source_entries = true;
    config.allow_post_effect_layer_entries = true;
    config.allow_composition_preview_entries = true;
    config.allow_composition_export_entries = true;
    return config;
}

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

AnimationAPP::FrameCacheKey make_layer_tier_key(
    AnimationAPP::FrameCacheTier tier,
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    std::uint32_t drawing_id) {
    AnimationAPP::FrameCacheKey key;
    key.tier = tier;
    key.composition_id = composition_id;
    key.layer_id = layer_id;
    key.drawing_id = drawing_id;
    key.frame_index = 0;
    key.output_width = 8u;
    key.output_height = 8u;
    key.source_desc_revision = 101u;
    key.target_desc_revision = 201u;
    key.content_revision = 301u;
    key.effect_revision = 401u;
    return key;
}

class FrameCacheGlFixture : public animationapp_test::GlTestFixture {};

TEST_F(FrameCacheGlFixture, ExactKeyHitReturnsCachedTarget) {
    AnimationAPP::FrameCache cache;
    ASSERT_TRUE(cache.initialize(make_cache_config(2u, 8u)));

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
    ASSERT_TRUE(cache.initialize(make_cache_config(2u, 8u)));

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
    ASSERT_TRUE(cache.initialize(make_cache_config(2u, 8u)));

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
    ASSERT_TRUE(cache.initialize(make_cache_config(2u, 8u)));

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
    ASSERT_TRUE(cache.initialize(make_cache_config(2u, 8u)));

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
    ASSERT_TRUE(cache.initialize(make_cache_config(2u, 8u)));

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
    ASSERT_TRUE(cache.initialize(make_cache_config(2u, 8u)));

    const AnimationAPP::FrameCacheKey key = make_key(1u, 0, 10u, 20u, 30u);
    cache.beginFrameTick();
    ASSERT_NE(cache.acquireWriteTarget(key, 8, 8), nullptr);
    cache.markFilled(key);

    AnimationAPP::FrameCacheKey mismatch = key;
    mismatch.settings_revision = 41u;
    cache.beginFrameTick();
    EXPECT_EQ(cache.find(mismatch), nullptr);
}

TEST_F(FrameCacheGlFixture, LayerIdMismatchCausesMissForLayerTier) {
    AnimationAPP::FrameCache cache;
    ASSERT_TRUE(cache.initialize(make_cache_config(2u, 8u)));

    const AnimationAPP::FrameCacheKey key =
        make_layer_tier_key(AnimationAPP::FrameCacheTier::LayerSource, 1u, 17u, 7u);
    cache.beginFrameTick();
    ASSERT_NE(cache.acquireWriteTarget(key, 8, 8), nullptr);
    cache.markFilled(key);

    AnimationAPP::FrameCacheKey mismatch = key;
    mismatch.layer_id = 18u;
    cache.beginFrameTick();
    EXPECT_EQ(cache.find(mismatch), nullptr);
}

TEST_F(FrameCacheGlFixture, ContentRevisionMismatchCausesMissForLayerTier) {
    AnimationAPP::FrameCache cache;
    ASSERT_TRUE(cache.initialize(make_cache_config(2u, 8u)));

    const AnimationAPP::FrameCacheKey key =
        make_layer_tier_key(AnimationAPP::FrameCacheTier::PostEffectLayer, 1u, 17u, 7u);
    cache.beginFrameTick();
    ASSERT_NE(cache.acquireWriteTarget(key, 8, 8), nullptr);
    cache.markFilled(key);

    AnimationAPP::FrameCacheKey mismatch = key;
    mismatch.content_revision = 302u;
    cache.beginFrameTick();
    EXPECT_EQ(cache.find(mismatch), nullptr);
}

TEST_F(FrameCacheGlFixture, BoundedCapacityEvictsLeastRecentlyUsed) {
    AnimationAPP::FrameCache cache;
    ASSERT_TRUE(cache.initialize(make_cache_config(2u, 8u, 512u)));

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
    EXPECT_EQ(cache.stats().evicted_bytes, 256u);
}

TEST_F(FrameCacheGlFixture, InvalidateCompositionClearsOnlyMatchingEntries) {
    AnimationAPP::FrameCache cache;
    ASSERT_TRUE(cache.initialize(make_cache_config(3u, 8u)));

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

TEST_F(FrameCacheGlFixture, InvalidateLayerClearsOnlyLayerTiersForMatchingLayer) {
    AnimationAPP::FrameCache cache;
    ASSERT_TRUE(cache.initialize(make_cache_config(4u, 8u)));

    const AnimationAPP::FrameCacheKey source_key = make_layer_tier_key(
        AnimationAPP::FrameCacheTier::LayerSource,
        1u,
        55u,
        2u);
    const AnimationAPP::FrameCacheKey effect_key = make_layer_tier_key(
        AnimationAPP::FrameCacheTier::PostEffectLayer,
        1u,
        55u,
        2u);
    const AnimationAPP::FrameCacheKey other_layer_key = make_layer_tier_key(
        AnimationAPP::FrameCacheTier::LayerSource,
        1u,
        56u,
        2u);
    const AnimationAPP::FrameCacheKey preview_key = make_key(1u, 0, 10u, 20u, 30u);

    cache.beginFrameTick();
    ASSERT_NE(cache.acquireWriteTarget(source_key, 8, 8), nullptr);
    cache.markFilled(source_key);
    cache.beginFrameTick();
    ASSERT_NE(cache.acquireWriteTarget(effect_key, 8, 8), nullptr);
    cache.markFilled(effect_key);
    cache.beginFrameTick();
    ASSERT_NE(cache.acquireWriteTarget(other_layer_key, 8, 8), nullptr);
    cache.markFilled(other_layer_key);
    cache.beginFrameTick();
    ASSERT_NE(cache.acquireWriteTarget(preview_key, 8, 8), nullptr);
    cache.markFilled(preview_key);

    cache.invalidateLayer(1u, 55u);

    EXPECT_EQ(cache.find(source_key), nullptr);
    EXPECT_EQ(cache.find(effect_key), nullptr);
    EXPECT_NE(cache.find(other_layer_key), nullptr);
    EXPECT_EQ(cache.find(preview_key), nullptr);
    EXPECT_EQ(cache.stats().invalidations, 3u);
}

TEST_F(FrameCacheGlFixture, InFlightReservationDoesNotAliasSameKeyBeforeFill) {
    AnimationAPP::FrameCache cache;
    ASSERT_TRUE(cache.initialize(make_cache_config(1u, 8u)));

    const AnimationAPP::FrameCacheKey key = make_key(1u, 0, 10u, 20u, 30u);
    cache.beginFrameTick();
    ASSERT_NE(cache.acquireWriteTarget(key, 8, 8), nullptr);

    EXPECT_EQ(cache.acquireWriteTarget(key, 8, 8), nullptr);
    EXPECT_EQ(cache.find(key), nullptr);
    EXPECT_EQ(cache.stats().stores, 0u);
}

TEST_F(FrameCacheGlFixture, InvalidateAllReleasesGpuStorageAndByteBudget) {
    AnimationAPP::FrameCache cache;
    ASSERT_TRUE(cache.initialize(make_cache_config(2u, 8u, 256u)));

    const AnimationAPP::FrameCacheKey key = make_key(1u, 0, 10u, 20u, 30u);
    cache.beginFrameTick();
    AnimationAPP::Framebuffer* target = cache.acquireWriteTarget(key, 8, 8);
    ASSERT_NE(target, nullptr);
    cache.markFilled(key);
    ASSERT_EQ(cache.stats().current_bytes, 256u);

    cache.invalidateAll();

    EXPECT_EQ(cache.stats().current_bytes, 0u);
    EXPECT_EQ(cache.find(key), nullptr);

    cache.beginFrameTick();
    AnimationAPP::Framebuffer* recreated = cache.acquireWriteTarget(key, 8, 8);
    ASSERT_NE(recreated, nullptr);
    EXPECT_EQ(cache.stats().current_bytes, 256u);
}

TEST_F(FrameCacheGlFixture, StatsCanBeReset) {
    AnimationAPP::FrameCache cache;
    ASSERT_TRUE(cache.initialize(make_cache_config(2u, 8u)));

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
    EXPECT_EQ(cache.stats().current_bytes, 0u);
    EXPECT_EQ(cache.stats().peak_bytes, 0u);
    EXPECT_EQ(cache.stats().evicted_bytes, 0u);
    EXPECT_EQ(cache.stats().admission_attempts, 0u);
    EXPECT_EQ(cache.stats().admission_accepts, 0u);
    EXPECT_EQ(cache.stats().admission_rejections, 0u);
}

TEST_F(FrameCacheGlFixture, ByteBudgetTracksStoredRgbaTargets) {
    AnimationAPP::FrameCache cache;
    ASSERT_TRUE(cache.initialize(make_cache_config(4u, 16u, 1024ull * 1024ull * 1024ull)));

    AnimationAPP::FrameCacheKey key_a = make_key(1u, 0, 10u, 20u, 30u);
    key_a.output_width = 256u;
    key_a.output_height = 128u;

    AnimationAPP::FrameCacheKey key_b = key_a;
    key_b.frame_index = 1;
    key_b.output_width = 64u;
    key_b.output_height = 64u;

    cache.beginFrameTick();
    ASSERT_NE(cache.acquireWriteTarget(key_a, 256, 128), nullptr);
    cache.markFilled(key_a);
    EXPECT_EQ(cache.stats().current_bytes, 256u * 128u * 4u);
    EXPECT_EQ(cache.stats().peak_bytes, 256u * 128u * 4u);

    cache.beginFrameTick();
    ASSERT_NE(cache.acquireWriteTarget(key_b, 64, 64), nullptr);
    cache.markFilled(key_b);
    EXPECT_EQ(
        cache.stats().current_bytes,
        (256u * 128u * 4u) + (64u * 64u * 4u));
    EXPECT_EQ(cache.stats().peak_bytes, cache.stats().current_bytes);
}

TEST_F(FrameCacheGlFixture, CompositionPreviewTargetsUseRgba8Storage) {
    AnimationAPP::FrameCache cache;
    ASSERT_TRUE(cache.initialize(make_cache_config(2u, 8u)));

    const AnimationAPP::FrameCacheKey key = make_key(1u, 0, 10u, 20u, 30u);
    cache.beginFrameTick();
    AnimationAPP::Framebuffer* target = cache.acquireWriteTarget(key, 8, 8);
    ASSERT_NE(target, nullptr);
    ASSERT_NE(target->getColorTexture(), nullptr);
    EXPECT_EQ(target->getColorTexture()->getDesc().internal_format, GL_RGBA8);
    EXPECT_EQ(target->getColorTexture()->getDesc().type, GL_UNSIGNED_BYTE);
}

TEST_F(FrameCacheGlFixture, SingleFrameOverByteBudgetIsRejectedWithoutEviction) {
    AnimationAPP::FrameCache cache;
    ASSERT_TRUE(cache.initialize(make_cache_config(2u, 8u, 384u)));

    const AnimationAPP::FrameCacheKey existing_key = make_key(1u, 0, 10u, 20u, 30u);
    cache.beginFrameTick();
    ASSERT_NE(cache.acquireWriteTarget(existing_key, 8, 8), nullptr);
    cache.markFilled(existing_key);

    AnimationAPP::FrameCacheKey oversized_key = existing_key;
    oversized_key.frame_index = 1;
    oversized_key.output_width = 16u;
    oversized_key.output_height = 8u;

    cache.beginFrameTick();
    EXPECT_EQ(cache.acquireWriteTarget(oversized_key, 16, 8), nullptr);
    EXPECT_NE(cache.find(existing_key), nullptr);
    EXPECT_EQ(cache.stats().evictions, 0u);
    EXPECT_EQ(cache.stats().current_bytes, 256u);
}

TEST_F(FrameCacheGlFixture, PostEffectLayerRevisitHitsWhenTierEnabled) {
    AnimationAPP::FrameCache cache;
    ASSERT_TRUE(cache.initialize(make_cache_config(2u, 8u)));

    const AnimationAPP::FrameCacheKey key = make_layer_tier_key(
        AnimationAPP::FrameCacheTier::PostEffectLayer,
        2u,
        55u,
        9u);

    cache.beginFrameTick();
    ASSERT_NE(cache.acquireWriteTarget(key, 8, 8), nullptr);
    cache.markFilled(key);

    cache.beginFrameTick();
    EXPECT_NE(cache.find(key), nullptr);
    EXPECT_EQ(cache.stats().hits, 1u);
    EXPECT_EQ(cache.stats().stores, 1u);
}

TEST_F(FrameCacheGlFixture, CompositionPreviewTierDoesNotStoreWhenGateOff) {
    AnimationAPP::FrameCache cache;
    AnimationAPP::FrameCacheConfig config;
    config.max_entries = 2u;
    config.max_megapixels_per_entry = 8u;
    config.allow_composition_preview_entries = false;
    ASSERT_TRUE(cache.initialize(config));

    const AnimationAPP::FrameCacheKey key = make_key(1u, 0, 10u, 20u, 30u);
    cache.beginFrameTick();
    EXPECT_EQ(cache.acquireWriteTarget(key, 8, 8), nullptr);
    EXPECT_EQ(cache.find(key), nullptr);
    EXPECT_EQ(cache.stats().stores, 0u);
    EXPECT_EQ(cache.stats().current_bytes, 0u);
}

TEST_F(FrameCacheGlFixture, CompositionPreviewAdmissionRejectsCheapFirstRender) {
    AnimationAPP::FrameCache cache;
    ASSERT_TRUE(cache.initialize(make_cache_config(2u, 8u, 1024u)));

    const AnimationAPP::FrameCacheKey key = make_key(1u, 0, 10u, 20u, 30u);
    cache.beginFrameTick();
    EXPECT_EQ(cache.find(key), nullptr);
    AnimationAPP::Framebuffer* target = cache.acquireWriteTarget(key, 8, 8);
    ASSERT_NE(target, nullptr);
    cache.markFilled(key, 500u, 16000u);

    EXPECT_EQ(cache.stats().stores, 0u);
    EXPECT_EQ(cache.stats().admission_attempts, 1u);
    EXPECT_EQ(cache.stats().admission_accepts, 0u);
    EXPECT_EQ(cache.stats().admission_rejections, 1u);
    EXPECT_EQ(cache.stats().current_bytes, 0u);
    EXPECT_FALSE(target->isValid());

    cache.beginFrameTick();
    EXPECT_EQ(cache.find(key), nullptr);
}

TEST_F(FrameCacheGlFixture, CompositionPreviewAdmissionAcceptsRepeatedStableRender) {
    AnimationAPP::FrameCache cache;
    ASSERT_TRUE(cache.initialize(make_cache_config(2u, 8u, 1024u)));

    const AnimationAPP::FrameCacheKey key = make_key(1u, 0, 10u, 20u, 30u);

    cache.beginFrameTick();
    EXPECT_EQ(cache.find(key), nullptr);
    ASSERT_NE(cache.acquireWriteTarget(key, 8, 8), nullptr);
    cache.markFilled(key, 500u, 16000u);

    cache.beginFrameTick();
    EXPECT_EQ(cache.find(key), nullptr);
    ASSERT_NE(cache.acquireWriteTarget(key, 8, 8), nullptr);
    cache.markFilled(key, 500u, 16000u);

    EXPECT_EQ(cache.stats().stores, 1u);
    EXPECT_EQ(cache.stats().admission_attempts, 2u);
    EXPECT_EQ(cache.stats().admission_accepts, 1u);
    EXPECT_EQ(cache.stats().admission_rejections, 1u);

    cache.beginFrameTick();
    EXPECT_NE(cache.find(key), nullptr);
    EXPECT_EQ(cache.stats().hits, 1u);
}

TEST_F(FrameCacheGlFixture, CompositionPreviewAdmissionCanExplicitlyRejectStore) {
    AnimationAPP::FrameCache cache;
    ASSERT_TRUE(cache.initialize(make_cache_config(2u, 8u, 1024u)));

    const AnimationAPP::FrameCacheKey key = make_key(1u, 0, 10u, 20u, 30u);
    cache.beginFrameTick();
    EXPECT_EQ(cache.find(key), nullptr);
    AnimationAPP::Framebuffer* target = cache.acquireWriteTarget(key, 8, 8);
    ASSERT_NE(target, nullptr);
    cache.markFilled(
        key,
        AnimationAPP::FrameCacheAdmission{false},
        4000u,
        16000u);

    EXPECT_EQ(cache.stats().stores, 0u);
    EXPECT_EQ(cache.stats().admission_attempts, 1u);
    EXPECT_EQ(cache.stats().admission_accepts, 0u);
    EXPECT_EQ(cache.stats().admission_rejections, 1u);
    EXPECT_EQ(cache.stats().current_bytes, 0u);
    EXPECT_FALSE(target->isValid());

    cache.beginFrameTick();
    EXPECT_EQ(cache.find(key), nullptr);
}

} // namespace

#endif
