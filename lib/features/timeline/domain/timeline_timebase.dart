import 'dart:math' as math;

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

class PreviewRefreshPolicy {
  const PreviewRefreshPolicy({
    required this.refreshNumerator,
    required this.refreshDenominator,
  }) : assert(refreshNumerator > 0),
       assert(refreshDenominator > 0);

  static const PreviewRefreshPolicy default60Hz = PreviewRefreshPolicy(
    refreshNumerator: 60,
    refreshDenominator: 1,
  );

  factory PreviewRefreshPolicy.fromHz(int hz) {
    final safeHz = hz.clamp(30, 240).toInt();
    return PreviewRefreshPolicy(
      refreshNumerator: safeHz,
      refreshDenominator: 1,
    );
  }

  final int refreshNumerator;
  final int refreshDenominator;

  int get roundedHz => (refreshNumerator / refreshDenominator).round();

  Duration get tickInterval {
    final micros =
        (CompositionTimebase.microsecondsPerSecond * refreshDenominator +
            refreshNumerator ~/ 2) ~/
        refreshNumerator;
    return Duration(microseconds: micros);
  }
}

class PreviewPlaybackClock {
  PreviewPlaybackClock({required this.timebase, required int startFrame})
    : _currentFrame = timebase.clampFrame(startFrame);

  final CompositionTimebase timebase;

  int _currentFrame;
  int _accumulatedFrameUnits = 0;
  int? _pendingFrame;

  int get currentFrame => _currentFrame;
  int get accumulatedFrameUnits => _accumulatedFrameUnits;

  int? nextFrameForTick(Duration elapsed) {
    if (_pendingFrame != null || elapsed <= Duration.zero) {
      return null;
    }
    _accumulatedFrameUnits += elapsed.inMicroseconds * timebase.fpsNumerator;
    if (_accumulatedFrameUnits < timebase.frameUnitThreshold) {
      return null;
    }

    final nextFrame = timebase.nextFrameAfter(_currentFrame);
    _pendingFrame = nextFrame;
    _accumulatedFrameUnits -= timebase.frameUnitThreshold;
    if (_accumulatedFrameUnits >= timebase.frameUnitThreshold) {
      _accumulatedFrameUnits = timebase.frameUnitThreshold - 1;
    }
    return nextFrame;
  }

  void markFrameCommitted(int frame) {
    _currentFrame = timebase.clampFrame(frame);
    _pendingFrame = null;
  }

  void resetToFrame(int frame) {
    _currentFrame = timebase.clampFrame(frame);
    _pendingFrame = null;
    _accumulatedFrameUnits = 0;
  }

  void markBackPressured() {
    if (_accumulatedFrameUnits >= timebase.frameUnitThreshold) {
      _accumulatedFrameUnits = timebase.frameUnitThreshold - 1;
    }
  }
}
