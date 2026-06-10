import 'dart:math' as math;
import 'dart:ui' show Rect, Size;

import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';

const double timelineMinFrameContentWidth = 360;
const double timelineScrollbarMinThumbWidth = 32;

/// Uniform inset applied to the value-vs-time plot rect used by the graph
/// editor and its Y axis ruler. Sharing this keeps the ruler ticks aligned
/// with the curve plot.
const double graphPlotInset = 14;

double timelineLeadingInsetForViewMode(TimelineViewMode viewMode) {
  return viewMode == TimelineViewMode.graphEditor
      ? AppDims.timelineGraphYAxisWidth
      : 0;
}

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
  double leadingInset = 0,
}) {
  final frameContentWidth = durationFrames * pixelsPerFrame;
  return leadingInset +
      AppDims.timelineFrameStartGutter +
      frameContentWidth.clamp(timelineMinFrameContentWidth, double.infinity);
}

double timelineMinPixelsPerFrameForViewport({
  required int durationFrames,
  required double viewportWidth,
  double leadingInset = 0,
}) {
  if (durationFrames <= 0 || viewportWidth <= 0) {
    return TimelinePanelState.minPixelsPerFrame;
  }
  final fitPixelsPerFrame =
      (viewportWidth - leadingInset - AppDims.timelineFrameStartGutter) /
      durationFrames;
  return fitPixelsPerFrame
      .clamp(
        TimelinePanelState.absoluteMinPixelsPerFrame,
        TimelinePanelState.maxPixelsPerFrame,
      )
      .toDouble();
}

TimelineVisibleFrameRange timelineVisibleFrameRange({
  required int durationFrames,
  required double pixelsPerFrame,
  required double viewportWidth,
  required double horizontalScrollOffset,
  double leadingInset = 0,
}) {
  if (durationFrames <= 0 || pixelsPerFrame <= 0 || viewportWidth <= 0) {
    return const TimelineVisibleFrameRange(startFrame: 0, endFrame: 0);
  }
  final start =
      ((horizontalScrollOffset -
                  leadingInset -
                  AppDims.timelineFrameStartGutter) /
              pixelsPerFrame)
          .clamp(0.0, durationFrames.toDouble());
  final end =
      ((horizontalScrollOffset +
                  viewportWidth -
                  leadingInset -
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
  double leadingInset = 0,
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
      ? viewportWidth - leadingInset - AppDims.timelineFrameStartGutter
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
  double leadingInset = 0,
}) {
  final contentWidth = timelineContentWidth(
    durationFrames: durationFrames,
    pixelsPerFrame: pixelsPerFrame,
    leadingInset: leadingInset,
  );
  final maxScroll = (contentWidth - viewportWidth).clamp(0.0, double.infinity);
  final rawOffset = startFrame <= 0
      ? 0.0
      : leadingInset +
            AppDims.timelineFrameStartGutter +
            startFrame * pixelsPerFrame;
  return rawOffset.clamp(0.0, maxScroll).toDouble();
}

double timelineScrollOffsetForCenteredFrame({
  required int durationFrames,
  required double pixelsPerFrame,
  required double viewportWidth,
  required double centerFrame,
  double leadingInset = 0,
}) {
  final contentWidth = timelineContentWidth(
    durationFrames: durationFrames,
    pixelsPerFrame: pixelsPerFrame,
    leadingInset: leadingInset,
  );
  final maxScroll = (contentWidth - viewportWidth).clamp(0.0, double.infinity);
  final rawOffset =
      leadingInset +
      AppDims.timelineFrameStartGutter +
      centerFrame * pixelsPerFrame -
      viewportWidth / 2;
  return rawOffset.clamp(0.0, maxScroll).toDouble();
}

class TimelineGraphValueRange {
  const TimelineGraphValueRange({required this.min, required this.max});

  final double min;
  final double max;

  /// Vertical span of the value range. Floors at 0.0001 so a degenerate
  /// range (or one that becomes degenerate through zooming) never divides
  /// by zero when the painter maps values to screen pixels.
  double get span => math.max(0.0001, max - min);

  @override
  bool operator ==(Object other) =>
      other is TimelineGraphValueRange && other.min == min && other.max == max;

  @override
  int get hashCode => Object.hash(min, max);
}

/// Plot rect used by the graph editor.
///
/// The rect is inset from the widget edges so the curve and the ruler
/// never paint on top of the surrounding scroll track or the next lane.
/// The left edge uses the timeline's `timelineFrameStartGutter` so that
/// the X axis here is byte-identical to the X axis of the dope sheet
/// (ruler, playhead, keyframe diamonds). Top, right and bottom keep
/// the standard `graphPlotInset` margin.
Rect graphPlotRect(Size size) {
  final left = AppDims.timelineFrameStartGutter;
  final inset = graphPlotInset;
  final right = size.width - inset;
  final bottom = size.height - inset;
  return Rect.fromLTRB(
    left,
    inset,
    math.max(left, right),
    math.max(inset, bottom),
  );
}

/// Pure math for the graph editor's Y pan response.
///
/// A positive return value means the Y range should shift to higher
/// values (so the user sees what was previously above the plot). A
/// negative return value means the range shifts to lower values.
///
/// Sign convention:
///   * `scrollDelta.dy < 0` (wheel up)  -> positive delta (see higher
///     values).
///   * `scrollDelta.dy > 0` (wheel down) -> negative delta (see lower
///     values).
///
/// The magnitude is:
///   `|scrollDelta.dy| / plotHeight * range.span * scrollFactor`
///
/// multiplied by the [scrollFactor] (typically 0.15) so a single wheel
/// notch (~120px on Windows) covers roughly `120 / plotHeight * 0.15`
/// of the visible Y range — fast enough to be responsive, slow enough
/// to feel precise. The `range.span` term keeps the visible speed
/// roughly constant across zoom levels: a notch pans proportionally less
/// value space when the user is zoomed in and more when zoomed out.
double graphYScrollDeltaValue({
  required double scrollDeltaY,
  required double plotHeight,
  required TimelineGraphValueRange range,
  required double scrollFactor,
}) {
  if (plotHeight <= 0) {
    return 0;
  }
  return -scrollDeltaY / plotHeight * range.span * scrollFactor;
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
