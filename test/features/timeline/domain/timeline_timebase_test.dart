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

      expect(clock.nextFrameForTick(tick), isNull);
      expect(clock.nextFrameForTick(tick), isNull);
      expect(clock.nextFrameForTick(tick), 1);
      clock.markFrameCommitted(1);
      expect(clock.nextFrameForTick(tick), isNull);
      expect(clock.nextFrameForTick(tick), 2);
    });

    test('high frame rates advance at most one frame per preview tick', () {
      final clock = PreviewPlaybackClock(
        timebase: const CompositionTimebase(
          fpsNumerator: 120,
          fpsDenominator: 1,
          durationFrames: 240,
        ),
        startFrame: 0,
      );
      final tick = PreviewRefreshPolicy.default60Hz.tickInterval;

      expect(clock.nextFrameForTick(tick), 1);
      clock.markFrameCommitted(1);
      expect(clock.nextFrameForTick(tick), 2);
      clock.markFrameCommitted(2);
      expect(clock.nextFrameForTick(tick), 3);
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

      expect(clock.nextFrameForTick(tick), 1);
      expect(clock.nextFrameForTick(tick), isNull);
      clock.markFrameCommitted(1);
      expect(clock.nextFrameForTick(tick), 2);
    });
  });
}
