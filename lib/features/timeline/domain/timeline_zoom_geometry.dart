import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';

const double timelineMinFrameContentWidth = 360;
const double timelineScrollbarMinThumbWidth = 32;

class TimelineVisibleFrameRange {
  const TimelineVisibleFrameRange({
    required this.startFrame,
    required this.endFrame,
  });

  final double startFrame;
  final double endFrame;

  double get frameSpan => endFrame - startFrame;
  double get centerFrame => (startFrame + endFrame) / 2;
}

class TimelineScrollbarGeometry {
  const TimelineScrollbarGeometry({
    required this.thumbLeft,
    required this.thumbWidth,
  });

  final double thumbLeft;
  final double thumbWidth;
}

double timelineContentWidth({
  required int durationFrames,
  required double pixelsPerFrame,
}) {
  final frameContentWidth = durationFrames * pixelsPerFrame;
  return AppDims.timelineFrameStartGutter +
      frameContentWidth.clamp(timelineMinFrameContentWidth, double.infinity);
}

double timelineMinPixelsPerFrameForViewport({
  required int durationFrames,
  required double viewportWidth,
}) {
  if (durationFrames <= 0 || viewportWidth <= 0) {
    return TimelinePanelState.minPixelsPerFrame;
  }
  final fitPixelsPerFrame =
      (viewportWidth - AppDims.timelineFrameStartGutter) / durationFrames;
  return fitPixelsPerFrame
      .clamp(
        TimelinePanelState.absoluteMinPixelsPerFrame,
        TimelinePanelState.minPixelsPerFrame,
      )
      .toDouble();
}

TimelineVisibleFrameRange timelineVisibleFrameRange({
  required int durationFrames,
  required double pixelsPerFrame,
  required double viewportWidth,
  required double horizontalScrollOffset,
}) {
  if (durationFrames <= 0 || pixelsPerFrame <= 0 || viewportWidth <= 0) {
    return const TimelineVisibleFrameRange(startFrame: 0, endFrame: 0);
  }
  final start =
      ((horizontalScrollOffset - AppDims.timelineFrameStartGutter) /
              pixelsPerFrame)
          .clamp(0.0, durationFrames.toDouble());
  final end =
      ((horizontalScrollOffset +
                  viewportWidth -
                  AppDims.timelineFrameStartGutter) /
              pixelsPerFrame)
          .clamp(start, durationFrames.toDouble());
  return TimelineVisibleFrameRange(startFrame: start, endFrame: end);
}

TimelineVisibleFrameRange timelineScaleVisibleRange({
  required int durationFrames,
  required TimelineVisibleFrameRange currentRange,
  required double targetFrameSpan,
  bool anchorLeft = false,
}) {
  if (durationFrames <= 0) {
    return const TimelineVisibleFrameRange(startFrame: 0, endFrame: 0);
  }
  final duration = durationFrames.toDouble();
  final span = targetFrameSpan.clamp(1.0, duration);
  if (anchorLeft || currentRange.startFrame <= 0.0001) {
    return TimelineVisibleFrameRange(startFrame: 0, endFrame: span);
  }

  var start = currentRange.centerFrame - span / 2;
  var end = currentRange.centerFrame + span / 2;
  if (start < 0) {
    start = 0;
    end = span;
  } else if (end > duration) {
    end = duration;
    start = duration - span;
  }
  return TimelineVisibleFrameRange(startFrame: start, endFrame: end);
}

TimelineVisibleFrameRange timelineZoomVisibleRangeAtAnchor({
  required int durationFrames,
  required TimelineVisibleFrameRange currentRange,
  required double targetFrameSpan,
  required double anchorFraction,
}) {
  if (durationFrames <= 0) {
    return const TimelineVisibleFrameRange(startFrame: 0, endFrame: 0);
  }
  final duration = durationFrames.toDouble();
  final span = targetFrameSpan.clamp(1.0, duration);
  final anchorT = anchorFraction.clamp(0.0, 1.0).toDouble();
  final anchorFrame =
      currentRange.startFrame + currentRange.frameSpan * anchorT;

  var start = anchorFrame - span * anchorT;
  var end = start + span;
  if (start < 0) {
    start = 0;
    end = span;
  } else if (end > duration) {
    end = duration;
    start = duration - span;
  }
  return TimelineVisibleFrameRange(startFrame: start, endFrame: end);
}

double timelinePixelsPerFrameForRange({
  required int durationFrames,
  required double visibleStartFrame,
  required double visibleEndFrame,
  required double viewportWidth,
  double minPixelsPerFrame = TimelinePanelState.minPixelsPerFrame,
}) {
  final minPixels = minPixelsPerFrame
      .clamp(
        TimelinePanelState.absoluteMinPixelsPerFrame,
        TimelinePanelState.maxPixelsPerFrame,
      )
      .toDouble();
  if (durationFrames <= 0 || viewportWidth <= 0) {
    return minPixels;
  }
  final boundedStart = visibleStartFrame.clamp(0.0, durationFrames.toDouble());
  final boundedEnd = visibleEndFrame.clamp(
    boundedStart + 1,
    durationFrames.toDouble(),
  );
  final span = (boundedEnd - boundedStart).clamp(
    1.0,
    durationFrames.toDouble(),
  );
  final availableWidth = boundedStart <= 0
      ? viewportWidth - AppDims.timelineFrameStartGutter
      : viewportWidth;
  return (availableWidth / span)
      .clamp(minPixels, TimelinePanelState.maxPixelsPerFrame)
      .toDouble();
}

double timelineScrollOffsetForStartFrame({
  required int durationFrames,
  required double pixelsPerFrame,
  required double viewportWidth,
  required double startFrame,
}) {
  final contentWidth = timelineContentWidth(
    durationFrames: durationFrames,
    pixelsPerFrame: pixelsPerFrame,
  );
  final maxScroll = (contentWidth - viewportWidth).clamp(0.0, double.infinity);
  final rawOffset = startFrame <= 0
      ? 0.0
      : AppDims.timelineFrameStartGutter + startFrame * pixelsPerFrame;
  return rawOffset.clamp(0.0, maxScroll).toDouble();
}

double timelineScrollOffsetForCenteredFrame({
  required int durationFrames,
  required double pixelsPerFrame,
  required double viewportWidth,
  required double centerFrame,
}) {
  final contentWidth = timelineContentWidth(
    durationFrames: durationFrames,
    pixelsPerFrame: pixelsPerFrame,
  );
  final maxScroll = (contentWidth - viewportWidth).clamp(0.0, double.infinity);
  final rawOffset =
      AppDims.timelineFrameStartGutter +
      centerFrame * pixelsPerFrame -
      viewportWidth / 2;
  return rawOffset.clamp(0.0, maxScroll).toDouble();
}

TimelineScrollbarGeometry timelineScrollbarGeometry({
  required double contentWidth,
  required double viewportWidth,
  required double scrollOffset,
  required double trackWidth,
}) {
  if (trackWidth <= 0) {
    return const TimelineScrollbarGeometry(thumbLeft: 0, thumbWidth: 0);
  }
  if (contentWidth <= 0 ||
      viewportWidth <= 0 ||
      contentWidth <= viewportWidth) {
    return TimelineScrollbarGeometry(thumbLeft: 0, thumbWidth: trackWidth);
  }
  final thumbWidth = (viewportWidth / contentWidth * trackWidth).clamp(
    timelineScrollbarMinThumbWidth,
    trackWidth,
  );
  final maxScroll = contentWidth - viewportWidth;
  final travel = trackWidth - thumbWidth;
  final thumbLeft = travel <= 0
      ? 0.0
      : (scrollOffset / maxScroll * travel).clamp(0.0, travel);
  return TimelineScrollbarGeometry(
    thumbLeft: thumbLeft,
    thumbWidth: thumbWidth.toDouble(),
  );
}
