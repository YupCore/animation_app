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
    : _startFrame = timebase.clampFrame(startFrame),
      _currentFrame = timebase.clampFrame(startFrame);

  final CompositionTimebase timebase;

  int _startFrame;
  int _currentFrame;
  Duration _baseElapsed = Duration.zero;
  int? _pendingFrame;

  int get currentFrame => _currentFrame;

  int? nextFrameForElapsed(Duration elapsed) {
    if (_pendingFrame != null || elapsed <= _baseElapsed) {
      return null;
    }
    final playbackElapsed = elapsed - _baseElapsed;
    final elapsedFrames =
        (playbackElapsed.inMicroseconds * timebase.fpsNumerator) ~/
        timebase.frameUnitThreshold;
    if (elapsedFrames <= 0) {
      return null;
    }

    final nextFrame = (_startFrame + elapsedFrames) % timebase.durationFrames;
    if (nextFrame == _currentFrame) {
      return null;
    }
    _pendingFrame = nextFrame;
    return nextFrame;
  }

  void markFrameCommitted(int frame) {
    _currentFrame = timebase.clampFrame(frame);
    _pendingFrame = null;
  }

  void resetToFrame(int frame, {Duration elapsed = Duration.zero}) {
    _startFrame = timebase.clampFrame(frame);
    _currentFrame = timebase.clampFrame(frame);
    _pendingFrame = null;
    _baseElapsed = elapsed;
  }

  void markBackPressured() {}
}
