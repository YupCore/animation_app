#include "rendering/media/media_decode_worker.h"

#include <gtest/gtest.h>

#include <memory>

namespace {

AnimationAPP::MediaDecodeWorkerKey make_key(int frame_index) {
    AnimationAPP::MediaDecodeWorkerKey key;
    key.source_id = "clip";
    key.resolved_path = "D:/missing/clip.mp4";
    key.source_revision = 7u;
    key.stream_index = 0u;
    key.sampling_mode = AnimationAPP::MediaFrameSamplingMode::SourceFrameIndex;
    key.source_frame_index = frame_index;
    key.cache_time_units = frame_index;
    return key;
}

AnimationAPP::MediaDecodeWorkerKey make_seconds_key(
    int frame_index,
    double source_seconds) {
    AnimationAPP::MediaDecodeWorkerKey key = make_key(frame_index);
    key.sampling_mode = AnimationAPP::MediaFrameSamplingMode::SourceSeconds;
    key.cache_time_units = frame_index;
    key.source_seconds = source_seconds;
    return key;
}

TEST(MediaDecodeWorkerTest, SourceSecondsKeysReuseResolvedSourceFrame) {
    EXPECT_EQ(make_seconds_key(4, 0.133), make_seconds_key(4, 0.149));
    EXPECT_FALSE(make_seconds_key(4, 0.133) == make_seconds_key(5, 0.167));
}

TEST(MediaDecodeWorkerTest, SourceSecondsDuplicateSampleQueuesOneDecode) {
    AnimationAPP::MediaDecodeWorker worker(
        1u,
        AnimationAPP::MediaDecodeWorkerCacheConfig{},
        false);

    EXPECT_EQ(
        worker.requestFrame(
            AnimationAPP::MediaDecodeWorkerRequest{
                make_seconds_key(4, 0.133),
                false},
            nullptr),
        AnimationAPP::MediaDecodeWorkerStatus::Pending);
    EXPECT_EQ(
        worker.requestFrame(
            AnimationAPP::MediaDecodeWorkerRequest{
                make_seconds_key(4, 0.149),
                false},
            nullptr),
        AnimationAPP::MediaDecodeWorkerStatus::Pending);

    const AnimationAPP::MediaDecodeWorkerStats stats = worker.stats();
    EXPECT_EQ(stats.queued, 1u);
}

TEST(MediaDecodeWorkerTest, RequestReturnsPendingWithoutDecodeCompleting) {
    AnimationAPP::MediaDecodeWorker worker(
        1u,
        AnimationAPP::MediaDecodeWorkerCacheConfig{},
        false);

    std::shared_ptr<const AnimationAPP::DecodedVideoFrame> frame;
    EXPECT_EQ(
        worker.requestFrame(
            AnimationAPP::MediaDecodeWorkerRequest{make_key(4), true},
            &frame),
        AnimationAPP::MediaDecodeWorkerStatus::Pending);

    const AnimationAPP::MediaDecodeWorkerStats stats = worker.stats();
    EXPECT_EQ(stats.queued, 1u);
    EXPECT_EQ(stats.in_flight, 0u);
    EXPECT_TRUE(worker.hasPendingOrReadyWork());
}

TEST(MediaDecodeWorkerTest, DiscardSourceDropsQueuedWork) {
    AnimationAPP::MediaDecodeWorker worker(
        1u,
        AnimationAPP::MediaDecodeWorkerCacheConfig{},
        false);

    EXPECT_EQ(
        worker.requestFrame(
            AnimationAPP::MediaDecodeWorkerRequest{make_key(4), true},
            nullptr),
        AnimationAPP::MediaDecodeWorkerStatus::Pending);

    worker.discardSource("clip");

    const AnimationAPP::MediaDecodeWorkerStats stats = worker.stats();
    EXPECT_EQ(stats.queued, 0u);
    EXPECT_FALSE(worker.hasPendingOrReadyWork());
    EXPECT_GE(stats.stale_jobs_dropped, 1u);
}

TEST(MediaDecodeWorkerTest, DiscardSourceAllowsFreshWorkForSameUri) {
    AnimationAPP::MediaDecodeWorker worker(
        1u,
        AnimationAPP::MediaDecodeWorkerCacheConfig{},
        false);

    EXPECT_EQ(
        worker.requestFrame(
            AnimationAPP::MediaDecodeWorkerRequest{make_key(4), true},
            nullptr),
        AnimationAPP::MediaDecodeWorkerStatus::Pending);
    worker.discardSource("clip");

    EXPECT_EQ(
        worker.requestFrame(
            AnimationAPP::MediaDecodeWorkerRequest{make_key(4), true},
            nullptr),
        AnimationAPP::MediaDecodeWorkerStatus::Pending);
    EXPECT_EQ(worker.stats().queued, 1u);
}

TEST(MediaDecodeWorkerTest, FrameDroppingKeepsLatestQueuedDecode) {
    AnimationAPP::MediaDecodeWorker worker(
        1u,
        AnimationAPP::MediaDecodeWorkerCacheConfig{},
        false);

    for (int frame = 0; frame < 100; ++frame) {
        EXPECT_EQ(
            worker.requestFrame(
                AnimationAPP::MediaDecodeWorkerRequest{make_key(frame), true},
                nullptr),
            AnimationAPP::MediaDecodeWorkerStatus::Pending);
    }

    const AnimationAPP::MediaDecodeWorkerStats stats = worker.stats();
    EXPECT_EQ(stats.queued, 1u);
    EXPECT_GE(stats.stale_jobs_dropped, 99u);
}

TEST(MediaDecodeWorkerTest, FrameDroppingKeepsBoundedForwardPrefetchQueue) {
    AnimationAPP::MediaDecodeWorker worker(
        1u,
        AnimationAPP::MediaDecodeWorkerCacheConfig{},
        false);

    EXPECT_EQ(
        worker.requestFrame(
            AnimationAPP::MediaDecodeWorkerRequest{make_key(10), true, false},
            nullptr),
        AnimationAPP::MediaDecodeWorkerStatus::Pending);
    for (int frame = 11; frame < 20; ++frame) {
        EXPECT_EQ(
            worker.requestFrame(
                AnimationAPP::MediaDecodeWorkerRequest{make_key(frame), true, true},
                nullptr),
            AnimationAPP::MediaDecodeWorkerStatus::Pending);
    }

    const AnimationAPP::MediaDecodeWorkerStats stats = worker.stats();
    EXPECT_EQ(stats.queued, 5u);
    EXPECT_GE(stats.stale_jobs_dropped, 5u);
}

TEST(MediaDecodeWorkerTest, CurrentDropRequestPromotesPastQueuedPrefetch) {
    AnimationAPP::MediaDecodeWorker worker(
        1u,
        AnimationAPP::MediaDecodeWorkerCacheConfig{},
        false);

    for (int frame = 11; frame < 15; ++frame) {
        EXPECT_EQ(
            worker.requestFrame(
                AnimationAPP::MediaDecodeWorkerRequest{make_key(frame), true, true},
                nullptr),
            AnimationAPP::MediaDecodeWorkerStatus::Pending);
    }
    EXPECT_EQ(
        worker.requestFrame(
            AnimationAPP::MediaDecodeWorkerRequest{make_key(13), true, false},
            nullptr),
        AnimationAPP::MediaDecodeWorkerStatus::Pending);

    const AnimationAPP::MediaDecodeWorkerStats stats = worker.stats();
    EXPECT_EQ(stats.queued, 2u);
    EXPECT_GE(stats.stale_jobs_dropped, 3u);
}

TEST(MediaDecodeWorkerTest, NoDropPolicyQueuesAcceptedDecodes) {
    AnimationAPP::MediaDecodeWorker worker(
        1u,
        AnimationAPP::MediaDecodeWorkerCacheConfig{},
        false);

    for (int frame = 0; frame < 5; ++frame) {
        EXPECT_EQ(
            worker.requestFrame(
                AnimationAPP::MediaDecodeWorkerRequest{make_key(frame), false},
                nullptr),
            AnimationAPP::MediaDecodeWorkerStatus::Pending);
    }

    const AnimationAPP::MediaDecodeWorkerStats stats = worker.stats();
    EXPECT_EQ(stats.queued, 5u);
    EXPECT_EQ(stats.stale_jobs_dropped, 0u);
}

TEST(MediaDecodeWorkerTest, NoDropCurrentRequestDropsStaleSpeculativePrefetch) {
    AnimationAPP::MediaDecodeWorker worker(
        1u,
        AnimationAPP::MediaDecodeWorkerCacheConfig{},
        false);

    for (int frame = 10; frame < 14; ++frame) {
        EXPECT_EQ(
            worker.requestFrame(
                AnimationAPP::MediaDecodeWorkerRequest{
                    make_key(frame),
                    false,
                    true},
                nullptr),
            AnimationAPP::MediaDecodeWorkerStatus::Pending);
    }

    EXPECT_EQ(
        worker.requestFrame(
            AnimationAPP::MediaDecodeWorkerRequest{make_key(12), false, false},
            nullptr),
        AnimationAPP::MediaDecodeWorkerStatus::Pending);

    const AnimationAPP::MediaDecodeWorkerStats stats = worker.stats();
    EXPECT_EQ(stats.queued, 2u);
    EXPECT_GE(stats.stale_jobs_dropped, 3u);
}

} // namespace
