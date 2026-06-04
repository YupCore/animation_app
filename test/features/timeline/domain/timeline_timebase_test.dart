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
    test('uses active composition frame interval', () {
      final clock = PreviewPlaybackClock(
        timebase: const CompositionTimebase(
          fpsNumerator: 12,
          fpsDenominator: 1,
          durationFrames: 120,
        ),
        startFrame: 0,
      );

      expect(clock.frameInterval.inMicroseconds, 83333);
    });

    test('advances exactly one frame per committed playback step', () {
      final clock = PreviewPlaybackClock(
        timebase: const CompositionTimebase(
          fpsNumerator: 120,
          fpsDenominator: 1,
          durationFrames: 240,
        ),
        startFrame: 0,
      );

      expect(clock.nextSequentialFrame(), 1);
      expect(clock.nextSequentialFrame(), isNull);
      clock.markFrameCommitted(1);
      expect(clock.nextSequentialFrame(), 2);
    });

    test('wraps sequential playback at durationFrames', () {
      final clock = PreviewPlaybackClock(
        timebase: const CompositionTimebase(
          fpsNumerator: 24,
          fpsDenominator: 1,
          durationFrames: 4,
        ),
        startFrame: 2,
      );

      expect(clock.nextSequentialFrame(), 3);
      clock.markFrameCommitted(3);
      expect(clock.nextSequentialFrame(), 0);
    });
  });
}
