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
    : _currentFrame = timebase.clampFrame(startFrame),
      _lastCommittedFrame = timebase.clampFrame(startFrame),
      _baseElapsed = Duration.zero;

  final CompositionTimebase timebase;

  // Cap on how many frames a single tick is allowed to advance past
  // the last committed frame. Prevents one long stall (e.g. a 200 ms
  // GC pause) from causing the playback to skip a large chunk of
  // frames when the engine recovers. 2 covers one full slow tick at
  // 60 Hz against a 30 fps source, which is the legitimate worst case.
  static const int _maxCatchUpFramesPerTick = 2;

  int _currentFrame;
  // The most recent frame the engine has actually finished publishing.
  // nextFrameForElapsed walks forward from this value rather than
  // jumping to a wall-clock target, so playback never silently drops
  // frames even when the render thread falls behind.
  int _lastCommittedFrame;
  // Elapsed wall-clock time at which _lastCommittedFrame was scheduled
  // to be presented. Used as the origin for playbackElapsed so that
  // catch-up math is relative to the last commit, not the start of
  // playback.
  Duration _baseElapsed;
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
    final catchUpFrames = elapsedFrames > _maxCatchUpFramesPerTick
        ? _maxCatchUpFramesPerTick
        : elapsedFrames;
    int candidate = _lastCommittedFrame;
    for (int i = 0; i < catchUpFrames; ++i) {
      candidate = timebase.nextFrameAfter(candidate);
    }
    if (candidate == _currentFrame) {
      return null;
    }
    _pendingFrame = candidate;
    return candidate;
  }

  void markFrameCommitted(int frame, {required Duration wallClock}) {
    _currentFrame = timebase.clampFrame(frame);
    _lastCommittedFrame = _currentFrame;
    // Anchor the catch-up math to the wall clock at commit time, not
    // the ideal presentation time of the just-committed frame. The
    // old design used elapsedAtFrame(_lastCommittedFrame) and
    // jumped backwards at composition loop-around (frame N -> frame
    // 0). Once _baseElapsed was in the past relative to the
    // monotonic wall clock, every subsequent nextFrameForElapsed
    // call saw a giant playbackElapsed and hit the
    // _maxCatchUpFramesPerTick=2 cap, advancing 2 source frames
    // per tick. For a 30 fps source in a 60 Hz comp that was 2x
    // playback speed, persisting until the next scrub or stop.
    // Anchoring to the wall clock bounds the catch-up window to
    // the actual gap between engine commits, which is the engine's
    // render time, not the elapsed time of frame 0 since the
    // composition started.
    _baseElapsed = wallClock;
    _pendingFrame = null;
  }

  void resetToFrame(int frame, {Duration elapsed = Duration.zero}) {
    _currentFrame = timebase.clampFrame(frame);
    _lastCommittedFrame = _currentFrame;
    _pendingFrame = null;
    _baseElapsed = elapsed;
  }
}
