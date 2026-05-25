import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';

class TimelineFrameRange {
  const TimelineFrameRange({
    required this.startFrame,
    required this.endFrameExclusive,
  });

  final int startFrame;
  final int endFrameExclusive;

  int get length => endFrameExclusive - startFrame;

  @override
  bool operator ==(Object other) {
    return other is TimelineFrameRange &&
        other.startFrame == startFrame &&
        other.endFrameExclusive == endFrameExclusive;
  }

  @override
  int get hashCode => Object.hash(startFrame, endFrameExclusive);
}

TimelineFrameRange? timelineExposureContentBounds(
  Iterable<EngineExposureSpanSnapshot> exposures,
) {
  int? startFrame;
  int? endFrameExclusive;
  for (final exposure in exposures) {
    startFrame = startFrame == null
        ? exposure.start
        : (exposure.start < startFrame ? exposure.start : startFrame);
    endFrameExclusive = endFrameExclusive == null
        ? exposure.endExclusive
        : (exposure.endExclusive > endFrameExclusive
              ? exposure.endExclusive
              : endFrameExclusive);
  }
  if (startFrame == null || endFrameExclusive == null) {
    return null;
  }
  return TimelineFrameRange(
    startFrame: startFrame,
    endFrameExclusive: endFrameExclusive,
  );
}

TimelineFrameRange clampTimelineLayerFrameRange({
  required int startFrame,
  required int endFrameExclusive,
  required int durationFrames,
  Iterable<EngineExposureSpanSnapshot> exposures = const [],
}) {
  final duration = durationFrames <= 0 ? 1 : durationFrames;
  var boundedStart = startFrame.clamp(0, duration - 1).toInt();
  var boundedEnd = endFrameExclusive.clamp(boundedStart + 1, duration).toInt();

  final contentBounds = timelineExposureContentBounds(exposures);
  if (contentBounds != null) {
    boundedStart = boundedStart.clamp(0, contentBounds.startFrame).toInt();
    boundedEnd = boundedEnd
        .clamp(contentBounds.endFrameExclusive, duration)
        .toInt();
  }

  return TimelineFrameRange(
    startFrame: boundedStart,
    endFrameExclusive: boundedEnd,
  );
}

TimelineFrameRange clampTimelineExposureFrameRange({
  required EngineExposureSpanSnapshot exposure,
  required Iterable<EngineExposureSpanSnapshot> exposures,
  required int layerStart,
  required int layerEnd,
  required int startFrame,
  required int endFrameExclusive,
}) {
  final resizeBounds = timelineExposureResizeBounds(
    exposure: exposure,
    exposures: exposures,
    layerStart: layerStart,
    layerEnd: layerEnd,
  );
  final minStart = resizeBounds.startFrame;
  final maxEnd = resizeBounds.endFrameExclusive;

  if (maxEnd <= minStart) {
    return TimelineFrameRange(
      startFrame: exposure.start,
      endFrameExclusive: exposure.endExclusive,
    );
  }

  final boundedEnd = endFrameExclusive.clamp(minStart + 1, maxEnd).toInt();
  final boundedStart = startFrame.clamp(minStart, boundedEnd - 1).toInt();
  return TimelineFrameRange(
    startFrame: boundedStart,
    endFrameExclusive: boundedEnd,
  );
}

TimelineFrameRange timelineExposureResizeBounds({
  required EngineExposureSpanSnapshot exposure,
  required Iterable<EngineExposureSpanSnapshot> exposures,
  required int layerStart,
  required int layerEnd,
}) {
  var minStart = layerStart;
  var maxEnd = layerEnd;

  for (final entry in exposures) {
    if (_sameExposure(entry, exposure)) {
      continue;
    }
    if (entry.endExclusive <= exposure.start) {
      if (entry.endExclusive > minStart) {
        minStart = entry.endExclusive;
      }
      continue;
    }
    if (entry.start >= exposure.endExclusive) {
      if (entry.start < maxEnd) {
        maxEnd = entry.start;
      }
      continue;
    }

    // Corrupt overlapping input should still constrain edits away from the
    // conflicting span instead of letting this command overwrite it.
    if (entry.start < exposure.start && entry.endExclusive > minStart) {
      minStart = entry.endExclusive;
    }
    if (entry.start > exposure.start && entry.start < maxEnd) {
      maxEnd = entry.start;
    }
  }

  return TimelineFrameRange(startFrame: minStart, endFrameExclusive: maxEnd);
}

bool _sameExposure(
  EngineExposureSpanSnapshot left,
  EngineExposureSpanSnapshot right,
) {
  return left.compositionId == right.compositionId &&
      left.layerId == right.layerId &&
      left.start == right.start &&
      left.length == right.length &&
      left.drawingId == right.drawingId &&
      left.isBlank == right.isBlank;
}
