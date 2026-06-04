import 'package:animation_app/features/timeline/domain/timeline_timebase.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  group('CompositionTimebase', () {
    test('converts elapsed time to frames at integer frame rates', () {
      expect(
        const CompositionTimebase(
          fpsNumerator: 24,
          fpsDenominator: 1,
          durationFrames: 240,
        ).frameAtElapsed(const Duration(seconds: 1)),
        24,
      );
      expect(
        const CompositionTimebase(
          fpsNumerator: 30,
          fpsDenominator: 1,
          durationFrames: 300,
        ).frameAtElapsed(const Duration(milliseconds: 500)),
        15,
      );
      expect(
        const CompositionTimebase(
          fpsNumerator: 60,
          fpsDenominator: 1,
          durationFrames: 600,
        ).frameAtElapsed(const Duration(milliseconds: 250)),
        15,
      );
    });

    test('keeps rational frame rates exact enough for frame boundaries', () {
      const timebase = CompositionTimebase(
        fpsNumerator: 30000,
        fpsDenominator: 1001,
        durationFrames: 1800,
      );

      expect(timebase.frameAtElapsed(const Duration(seconds: 1)), 29);
      expect(timebase.frameAtElapsed(const Duration(seconds: 10)), 299);
      expect(timebase.elapsedAtFrame(300).inMicroseconds, 10010000);
    });
  });

  group('PreviewPlaybackClock', () {
    test('accumulates preview ticks for lower frame rates', () {
      final clock = PreviewPlaybackClock(
        timebase: const CompositionTimebase(
          fpsNumerator: 24,
          fpsDenominator: 1,
          durationFrames: 240,
        ),
        startFrame: 0,
      );
      final tick = PreviewRefreshPolicy.default60Hz.tickInterval;

      expect(clock.nextFrameForElapsed(tick), isNull);
      expect(clock.nextFrameForElapsed(tick * 2), isNull);
      expect(clock.nextFrameForElapsed(tick * 3), 1);
      // Wall clock at commit = tick * 3. Anchoring the catch-up
      // to the wall clock (not the ideal frame time) is the fix
      // for the loop-around 2x bug.
      clock.markFrameCommitted(1, wallClock: tick * 3);
      // At tick*4, the wall clock has advanced 1 tick since the
      // commit. For a 24 fps source, 1 tick (16.67 ms) is less
      // than 1 frame interval (41.67 ms), so no advance.
      expect(clock.nextFrameForElapsed(tick * 4), isNull);
      // At tick*5, the wall clock has advanced 2 ticks (~33.33 ms)
      // since the commit. Still less than 1 frame interval
      // (41.67 ms), so no advance -- the test previously expected
      // 2 here, but that was the old "ideal frame time" math.
      expect(clock.nextFrameForElapsed(tick * 5), isNull);
      // At tick*6, the wall clock has advanced 3 ticks (~50 ms)
      // since the commit. That is at least 1 frame interval
      // (41.67 ms), so the next frame is 2.
      expect(clock.nextFrameForElapsed(tick * 6), 2);
    });

    test('high frame rates cap advance at 2 frames per catch-up tick', () {
      // 120 fps source, 60 Hz preview timer. Each tick is 16.67 ms,
      // which is exactly 2 source frames. The catch-up cap of 2
      // matches the legitimate elapsed count, so the clock advances
      // 2 frames per tick. The point of this test is that the
      // advance is bounded: even with a high frame-rate source, the
      // clock never jumps arbitrarily far ahead.
      final clock = PreviewPlaybackClock(
        timebase: const CompositionTimebase(
          fpsNumerator: 120,
          fpsDenominator: 1,
          durationFrames: 240,
        ),
        startFrame: 0,
      );
      final tick = PreviewRefreshPolicy.default60Hz.tickInterval;

      expect(clock.nextFrameForElapsed(tick), 2);
      clock.markFrameCommitted(2, wallClock: tick);
      expect(clock.nextFrameForElapsed(tick * 2), 4);
      clock.markFrameCommitted(4, wallClock: tick * 2);
      expect(clock.nextFrameForElapsed(tick * 3), 6);
    });

    test('late preview ticks cap catch-up at 2 frames per tick', () {
      final clock = PreviewPlaybackClock(
        timebase: const CompositionTimebase(
          fpsNumerator: 60,
          fpsDenominator: 1,
          durationFrames: 600,
        ),
        startFrame: 0,
      );

      // 50 ms with no commits would map to 3 elapsed frames under
      // the old "current frame for elapsed" math, but the new
      // sequential clock caps catch-up at 2 frames per tick.
      expect(clock.nextFrameForElapsed(const Duration(milliseconds: 50)), 2);
    });

    test('18ms callback cadence plays a 10 second 60fps loop near realtime',
        () {
      // 60 fps source, 60 Hz preview timer. After 10 seconds the
      // clock should have advanced ~600 frames (wraparound off, since
      // durationFrames is 600 and the test loop ends right at the
      // end of the last full tick).
      final clock = PreviewPlaybackClock(
        timebase: const CompositionTimebase(
          fpsNumerator: 60,
          fpsDenominator: 1,
          durationFrames: 600,
        ),
        startFrame: 0,
      );
      var elapsed = Duration.zero;
      var committedFrames = 0;

      while (elapsed < const Duration(seconds: 10)) {
        elapsed += const Duration(milliseconds: 18);
        final nextFrame = clock.nextFrameForElapsed(elapsed);
        if (nextFrame == null) {
          continue;
        }
        // Anchor the catch-up to the wall clock at commit. The
        // test's `elapsed` is the wall clock by construction.
        clock.markFrameCommitted(nextFrame, wallClock: elapsed);
        committedFrames += 1;
      }

      // 10s at 60 fps is 600 frames. Allow a small slack for the
      // 18 ms step cadence (which is slightly slower than 60 Hz).
      expect(committedFrames, greaterThanOrEqualTo(540));
      expect(committedFrames, lessThanOrEqualTo(600));
    });

    test('never advances past last committed frame plus catch-up cap', () {
      // After the engine commits frame 0, the clock should not jump
      // arbitrarily far ahead. With a 60 fps source and 2-frame
      // catch-up cap, the next request is at most 2 frames past
      // the last commit.
      final clock = PreviewPlaybackClock(
        timebase: const CompositionTimebase(
          fpsNumerator: 60,
          fpsDenominator: 1,
          durationFrames: 600,
        ),
        startFrame: 0,
      );

      // Simulate a stalled engine: 100 ms of accumulated wait before
      // any commit. 100 ms at 60 fps is 6 frames, but the cap is 2,
      // so the next request is frame 2.
      expect(clock.nextFrameForElapsed(const Duration(milliseconds: 100)), 2);
      // The wall clock is 100 ms at the time of the commit.
      clock.markFrameCommitted(2, wallClock: const Duration(milliseconds: 100));
      // 200 ms wall-clock total: 200 - 100 = 100 ms since last
      // commit, which is 6 frames at 60 fps. Capped at 2, the next
      // request is frame 4.
      expect(
        clock.nextFrameForElapsed(const Duration(milliseconds: 200)),
        4,
      );
    });

    test('does not issue another frame while one is pending', () {
      // 120 fps at 16.67 ms tick: 2 source frames per tick. The first
      // request returns frame 2 (cap of 2). The second call returns
      // null because the prior request is still pending. After the
      // commit, the next request advances from the just-committed
      // frame.
      final clock = PreviewPlaybackClock(
        timebase: const CompositionTimebase(
          fpsNumerator: 120,
          fpsDenominator: 1,
          durationFrames: 240,
        ),
        startFrame: 0,
      );
      final tick = PreviewRefreshPolicy.default60Hz.tickInterval;

      expect(clock.nextFrameForElapsed(tick), 2);
      expect(clock.nextFrameForElapsed(tick * 2), isNull);
      clock.markFrameCommitted(2, wallClock: tick);
      // Wall clock is now tick*2 = 33.33 ms; the catch-up window
      // (33.33 - 16.67 ~= 16.67 ms) is exactly 2 source frames,
      // capped at 2.
      expect(clock.nextFrameForElapsed(tick * 2), 4);
    });

    test('wraps around at durationFrames', () {
      // 24 fps, 4-frame loop. After committing frame 3, the next
      // request comes at frame 3's wall-clock-anchored elapsed plus
      // one frame interval, which wraps to frame 0.
      final clock = PreviewPlaybackClock(
        timebase: const CompositionTimebase(
          fpsNumerator: 24,
          fpsDenominator: 1,
          durationFrames: 4,
        ),
        startFrame: 2,
      );
      final tick = PreviewRefreshPolicy.default60Hz.tickInterval;

      expect(clock.nextFrameForElapsed(tick * 3), 3);
      // Anchor to the wall clock (== tick*3 here).
      clock.markFrameCommitted(3, wallClock: tick * 3);
      // The next request is the frame after 3, which is 0, one
      // frame interval past the commit's wall clock.
      expect(
        clock.nextFrameForElapsed(
          tick * 3 + const Duration(milliseconds: 42),
        ),
        0,
      );
      clock.markFrameCommitted(
        0,
        wallClock: tick * 3 + const Duration(milliseconds: 42),
      );
      // After committing 0, the next frame is 1 once one frame
      // interval (1/24 s ~= 42 ms) has elapsed past the wall clock.
      expect(
        clock.nextFrameForElapsed(
          tick * 3 + const Duration(milliseconds: 84),
        ),
        1,
      );
    });

    test('reset uses a new elapsed origin', () {
      final clock = PreviewPlaybackClock(
        timebase: const CompositionTimebase(
          fpsNumerator: 60,
          fpsDenominator: 1,
          durationFrames: 600,
        ),
        startFrame: 10,
      );

      clock.resetToFrame(30, elapsed: const Duration(seconds: 2));

      // 50 ms past the reset's wall clock is 3 source frames at
      // 60 fps, capped at 2, so the next request is frame 32.
      expect(
        clock.nextFrameForElapsed(const Duration(seconds: 2, milliseconds: 50)),
        32,
      );
    });

    test(
        'loop-around does not trigger persistent 2x catch-up after wall-clock anchor',
        () {
      // Regression test for the loop-around 2x speedup.
      //
      // Before the fix: markFrameCommitted set _baseElapsed to
      // elapsedAtFrame(_lastCommittedFrame), which jumps
      // backwards at composition loop-around (frame N -> frame
      // 0). The wall clock is monotonic, so the next
      // nextFrameForElapsed call saw a giant playbackElapsed,
      // hit the catch-up cap of 2, and advanced 2 source frames
      // per Dart tick. Persisted until the next scrub.
      //
      // After the fix: markFrameCommitted anchors _baseElapsed
      // to the wall clock at commit time, so the catch-up
      // window is the gap between commits (one tick interval),
      // not the gap from playback start. The catch-up math
      // measures real drift, which is bounded.
      //
      // This test simulates a 60Hz Dart timer against a
      // composition that loops at frame 59 -> frame 0. We
      // commit each source frame at the wall clock equal to
      // the tick index * tickInterval. The test asserts the
      // source frame advances by exactly 1 per Dart tick
      // throughout, including immediately after the
      // loop-around. The bug would have given 2 per tick after
      // the loop, compounding across multiple loops.
      const int compFps = 60;
      const int durationFrames = 60;
      final clock = PreviewPlaybackClock(
        timebase: const CompositionTimebase(
          fpsNumerator: compFps,
          fpsDenominator: 1,
          durationFrames: durationFrames,
        ),
        startFrame: 0,
      );
      final tick = PreviewRefreshPolicy.default60Hz.tickInterval;
      int sourceFrame = 0;
      Duration wallClock = Duration.zero;
      const int ticksToSimulate = 200;

      for (int i = 0; i < ticksToSimulate; ++i) {
        wallClock += tick;
        clock.markFrameCommitted(sourceFrame, wallClock: wallClock);
        final next = clock.nextFrameForElapsed(wallClock + tick);
        if (next == null) continue;
        // Compute the expected next frame. It is either
        // sourceFrame + 1 (normal advance) or 0 (wraparound at
        // the end of the composition).
        final expected = (sourceFrame + 1) % durationFrames;
        expect(next, expected,
            reason: 'tick $i expected $expected got $next '
                '(wallClock=$wallClock sourceFrame=$sourceFrame). '
                'A value of ${sourceFrame + 2} would indicate the '
                '2x catch-up bug.');
        sourceFrame = next;
      }

      // 200 ticks * 16.67 ms = 3.33 s of wall clock. At 60 fps
      // source with +1 per tick, that's 200 source advances.
      // Composition has 60 frames, so the source loops 3 times
      // (180) and is at frame 20. The bug would have advanced
      // 2 per tick after each loop, leaving the source at
      // frame ~140 (way past the loop point).
      expect(sourceFrame, inInclusiveRange(15, 25),
          reason:
              'source frame after 200 ticks should be near 20 '
              '(3 loops of 60 plus 20 advances), not near 140 '
              '(2x bug compounding across loops)');
    });
  });
}
