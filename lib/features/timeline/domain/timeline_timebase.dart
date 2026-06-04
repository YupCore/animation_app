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

class PreviewPlaybackClock {
  PreviewPlaybackClock({required this.timebase, required int startFrame})
    : _currentFrame = timebase.clampFrame(startFrame),
      _lastCommittedFrame = timebase.clampFrame(startFrame);

  final CompositionTimebase timebase;

  int _currentFrame;
  int _lastCommittedFrame;
  int? _pendingFrame;

  int get currentFrame => _currentFrame;

  Duration get frameInterval {
    final micros =
        (CompositionTimebase.microsecondsPerSecond * timebase.fpsDenominator +
            timebase.fpsNumerator ~/ 2) ~/
        timebase.fpsNumerator;
    return Duration(microseconds: micros);
  }

  int? nextSequentialFrame() {
    if (_pendingFrame != null) {
      return null;
    }
    final candidate = timebase.nextFrameAfter(_lastCommittedFrame);
    if (candidate == _currentFrame) {
      return null;
    }
    _pendingFrame = candidate;
    return candidate;
  }

  void markFrameCommitted(int frame) {
    _currentFrame = timebase.clampFrame(frame);
    _lastCommittedFrame = _currentFrame;
    _pendingFrame = null;
  }

  void resetToFrame(int frame) {
    _currentFrame = timebase.clampFrame(frame);
    _lastCommittedFrame = _currentFrame;
    _pendingFrame = null;
  }
}
