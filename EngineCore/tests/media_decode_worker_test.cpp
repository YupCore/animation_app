#include "rendering/media/media_decode_worker.h"

#include <gtest/gtest.h>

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

TEST(MediaDecodeWorkerTest, RequestReturnsPendingWithoutDecodeCompleting) {
    AnimationAPP::MediaDecodeWorker worker(
        1u,
        AnimationAPP::MediaDecodeWorkerCacheConfig{},
        false);

    AnimationAPP::DecodedVideoFrame frame;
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
    EXPECT_EQ(stats.queued, 1u);
    EXPECT_GE(stats.stale_jobs_dropped, 4u);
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

} // namespace
