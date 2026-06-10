import 'dart:math' as math;

/// Clamps [frameIndex] to the valid frame range `0..durationFrames - 1`.
/// Returns 0 when [durationFrames] is non-positive. Centralized so the
/// timeline panel refresh path and the playback driver agree.
int clampTimelineFrame(int frameIndex, int durationFrames) {
  final maxFrame = durationFrames <= 0 ? 0 : durationFrames - 1;
  return frameIndex.clamp(0, maxFrame).toInt();
}

class CompositionTimebase {
  const CompositionTimebase({
    required this.fpsNumerator,
    required this.fpsDenominator,
    required this.durationFrames,
  }) : assert(fpsNumerator > 0),
       assert(fpsDenominator > 0),
       assert(durationFrames > 0);

  static const int microsecondsPerSecond = Duration.microsecondsPerSecond;

  final int fpsNumerator;
  final int fpsDenominator;
  final int durationFrames;

  int get frameUnitThreshold => fpsDenominator * microsecondsPerSecond;

  int clampFrame(int frame) => frame.clamp(0, durationFrames - 1).toInt();

  int nextFrameAfter(int frame) {
    final bounded = clampFrame(frame);
    return bounded + 1 >= durationFrames ? 0 : bounded + 1;
  }

  int frameAtElapsed(Duration elapsed) {
    if (elapsed <= Duration.zero) {
      return 0;
    }
    final frame = (elapsed.inMicroseconds * fpsNumerator) ~/ frameUnitThreshold;
    return clampFrame(frame);
  }

  Duration elapsedAtFrame(int frame) {
    final bounded = math.max(0, frame);
    return Duration(
      microseconds: (bounded * frameUnitThreshold) ~/ fpsNumerator,
    );
  }

  TimebaseFrameLabelParts labelPartsForFrame(int frame) {
    final bounded = math.max(0, frame);
    final totalSeconds = (bounded * fpsDenominator) ~/ fpsNumerator;
    final frameAtSecond = (totalSeconds * fpsNumerator) ~/ fpsDenominator;
    return TimebaseFrameLabelParts(
      totalSeconds: totalSeconds,
      frameWithinSecond: bounded - frameAtSecond,
    );
  }
}

class TimebaseFrameLabelParts {
  const TimebaseFrameLabelParts({
    required this.totalSeconds,
    required this.frameWithinSecond,
  });

  final int totalSeconds;
  final int frameWithinSecond;
}
