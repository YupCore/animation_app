class TimelineMetrics {
  const TimelineMetrics({
    required this.durationFrames,
    required this.pixelsPerFrame,
    required this.fpsNumerator,
    required this.fpsDenominator,
  });

  final int durationFrames;
  final double pixelsPerFrame;
  final int fpsNumerator;
  final int fpsDenominator;

  static const double _minimumTimeLabelGap = 150;

  double xForFrame(int frame) => frame * pixelsPerFrame;

  int get framesPerSecond {
    final denominator = fpsDenominator <= 0 ? 1 : fpsDenominator;
    return (fpsNumerator / denominator).round().clamp(1, 999).toInt();
  }

  int frameForX(double x) {
    if (durationFrames <= 0) {
      return 0;
    }
    return (x / pixelsPerFrame).floor().clamp(0, durationFrames - 1).toInt();
  }

  int boundaryForX(double x) {
    if (durationFrames <= 0) {
      return 0;
    }
    return (x / pixelsPerFrame).round().clamp(0, durationFrames).toInt();
  }

  int get minorTickEvery {
    if (pixelsPerFrame >= 4) {
      return 1;
    }
    return 2;
  }

  int get majorTickEvery {
    if (pixelsPerFrame >= 10) {
      return 1;
    }
    if (pixelsPerFrame >= 7) {
      return 2;
    }
    if (pixelsPerFrame >= 4) {
      return 5;
    }
    return 10;
  }

  int get timeMajorTickEvery {
    final fps = framesPerSecond;
    final candidates = <int>{
      1,
      2,
      5,
      10,
      15,
      30,
      fps,
      fps * 2,
      fps * 5,
      fps * 10,
      fps * 15,
      fps * 30,
      fps * 60,
      fps * 120,
      fps * 300,
      fps * 600,
    }.where((value) => value > 0).toList()..sort();

    for (final candidate in candidates) {
      if (candidate * pixelsPerFrame >= _minimumTimeLabelGap) {
        return candidate;
      }
    }
    return candidates.last;
  }

  String timeLabelForFrame(int frame) {
    final fps = framesPerSecond;
    final boundedFrame = frame < 0 ? 0 : frame;
    final totalSeconds = boundedFrame ~/ fps;
    final frameRemainder = boundedFrame % fps;
    final minutes = totalSeconds ~/ 60;
    final seconds = totalSeconds % 60;

    if (frameRemainder == 0) {
      if (totalSeconds == 0) {
        return '0:00s';
      }
      if (seconds == 0 && minutes > 0) {
        return '${minutes}m';
      }
      if (minutes > 0) {
        return '${minutes.toString().padLeft(2, '0')}:'
            '${seconds.toString().padLeft(2, '0')}s';
      }
      return '00:${seconds.toString().padLeft(2, '0')}s';
    }

    if (minutes > 0) {
      return '${minutes.toString().padLeft(2, '0')}:'
          '${seconds.toString().padLeft(2, '0')}:'
          '${frameRemainder.toString().padLeft(2, '0')}';
    }
    return '${seconds.toString().padLeft(2, '0')}:'
        '${frameRemainder.toString().padLeft(2, '0')}s';
  }

  double get rulerLabelWidth => majorTickEvery * pixelsPerFrame;
}
