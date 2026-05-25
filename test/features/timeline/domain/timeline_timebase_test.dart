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

    test('high frame rates skip to elapsed-time target frame', () {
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

    test('late preview ticks catch up to wall-clock frame', () {
      final clock = PreviewPlaybackClock(
        timebase: const CompositionTimebase(
          fpsNumerator: 60,
          fpsDenominator: 1,
          durationFrames: 600,
        ),
        startFrame: 0,
      );

      expect(clock.nextFrameForElapsed(const Duration(milliseconds: 50)), 3);
    });

    test('18ms callback cadence does not stretch a 10 second 60fps loop', () {
      final clock = PreviewPlaybackClock(
        timebase: const CompositionTimebase(
          fpsNumerator: 60,
          fpsDenominator: 1,
          durationFrames: 600,
        ),
        startFrame: 0,
      );
      var elapsed = Duration.zero;
      var lastCommittedFrame = 0;

      while (elapsed < const Duration(seconds: 10)) {
        elapsed += const Duration(milliseconds: 18);
        final nextFrame = clock.nextFrameForElapsed(elapsed);
        if (nextFrame == null) {
          continue;
        }
        clock.markFrameCommitted(nextFrame);
        lastCommittedFrame = nextFrame;
      }

      expect(lastCommittedFrame, 0);
    });

    test('does not issue another frame while one is pending', () {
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
      expect(clock.nextFrameForElapsed(tick * 2), 4);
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

      expect(
        clock.nextFrameForElapsed(const Duration(seconds: 2, milliseconds: 50)),
        33,
      );
    });
  });
}
