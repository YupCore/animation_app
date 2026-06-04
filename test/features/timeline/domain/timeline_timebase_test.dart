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
      clock.markFrameCommitted(1);
      expect(clock.nextFrameForElapsed(tick * 4), isNull);
      expect(clock.nextFrameForElapsed(tick * 5), 2);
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
      clock.markFrameCommitted(2);
      expect(clock.nextFrameForElapsed(tick * 2), 4);
      clock.markFrameCommitted(4);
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
        clock.markFrameCommitted(nextFrame);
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
      clock.markFrameCommitted(2);
      // Another 100 ms wall-clock with no commit beyond frame 2.
      // The base elapsed has been advanced to 2 frames * (1/60)
      // ~= 33.33 ms, so the catch-up math starts there. 100 ms
      // minus 33.33 ms is ~66.67 ms, which is 4 frames at 60 fps.
      // Capped at 2, the next request is frame 4.
      expect(
        clock.nextFrameForElapsed(const Duration(milliseconds: 100)),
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
      clock.markFrameCommitted(2);
      // Two more ticks later, base elapsed has advanced to 2/120 s
      // ~= 16.67 ms. tick*2 = 33.33 ms, so the catch-up math sees
      // 33.33 - 16.67 = 16.67 ms ~= 2 frames, capped at 2.
      expect(clock.nextFrameForElapsed(tick * 2), 4);
    });

    test('wraps around at durationFrames', () {
      // 24 fps, 4-frame loop. After committing frame 3, the next
      // request comes at frame 3's ideal elapsed time plus one frame
      // interval, which wraps to frame 0.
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
      clock.markFrameCommitted(3);
      // Frame 3's ideal time is 3 * (1/24) ~= 125 ms. The next
      // request is the frame after 3, which is 0, requested at
      // 125 ms + 1 frame interval ~= 166.67 ms.
      expect(
        clock.nextFrameForElapsed(
          const Duration(milliseconds: 167),
        ),
        0,
      );
      clock.markFrameCommitted(0);
      // After committing 0, the next frame is 1 once ~42 ms (1 frame
      // interval at 24 fps) has elapsed past frame 0's base of 0.
      expect(
        clock.nextFrameForElapsed(const Duration(milliseconds: 50)),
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

      // 2.05s elapsed with last commit at frame 30 maps to 3
      // elapsed frames, but the catch-up cap is 2, so the next
      // requested frame is 32.
      expect(
        clock.nextFrameForElapsed(const Duration(seconds: 2, milliseconds: 50)),
        32,
      );
    });
  });
}
