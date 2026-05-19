class TimelineMetrics {
  const TimelineMetrics({
    required this.durationFrames,
    required this.pixelsPerFrame,
  });

  final int durationFrames;
  final double pixelsPerFrame;

  double xForFrame(int frame) => frame * pixelsPerFrame;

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
    if (pixelsPerFrame >= 14) {
      return 1;
    }
    if (pixelsPerFrame >= 8) {
      return 2;
    }
    return 5;
  }

  int get majorTickEvery {
    if (pixelsPerFrame >= 28) {
      return 1;
    }
    if (pixelsPerFrame >= 14) {
      return 5;
    }
    if (pixelsPerFrame >= 8) {
      return 10;
    }
    return 25;
  }
}
