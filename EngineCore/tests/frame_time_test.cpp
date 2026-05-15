#include "project/composition.h"
#include "project/frame_range.h"
#include "project/frame_time.h"

#include <gtest/gtest.h>

namespace {

TEST(FrameTimeTest, SecondsRoundTripAtIntegerFps) {
    const AnimationAPP::FrameTime frame =
        AnimationAPP::FrameTime::from_seconds(1.5, 24u, 1u);
    EXPECT_EQ(frame.frame_index, 36);
    EXPECT_DOUBLE_EQ(frame.to_seconds(24u, 1u), 1.5);
}

TEST(FrameTimeTest, FrameRangeContainsHalfOpenBounds) {
    AnimationAPP::FrameRange range;
    range.start_frame = 10;
    range.end_frame_exclusive = 14;

    EXPECT_FALSE(range.contains(AnimationAPP::FrameTime{9}));
    EXPECT_TRUE(range.contains(AnimationAPP::FrameTime{10}));
    EXPECT_TRUE(range.contains(AnimationAPP::FrameTime{13}));
    EXPECT_FALSE(range.contains(AnimationAPP::FrameTime{14}));
}

TEST(FrameTimeTest, CompositionRejectsOutOfBoundsActiveFrame) {
    AnimationAPP::Composition composition;
    composition.duration_frames = 12u;
    composition.active_frame = AnimationAPP::FrameTime{0};

    EXPECT_TRUE(composition.set_active_frame(AnimationAPP::FrameTime{11}));
    EXPECT_EQ(composition.active_frame.frame_index, 11);
    EXPECT_FALSE(composition.set_active_frame(AnimationAPP::FrameTime{-1}));
    EXPECT_FALSE(composition.set_active_frame(AnimationAPP::FrameTime{12}));
    EXPECT_EQ(composition.active_frame.frame_index, 11);
}

} // namespace

