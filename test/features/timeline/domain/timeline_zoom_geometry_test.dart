import 'dart:ui';

import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_zoom_geometry.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test('visible frame range accounts for gutter and scroll offset', () {
    final atStart = timelineVisibleFrameRange(
      durationFrames: 600,
      pixelsPerFrame: 10,
      viewportWidth: 212,
      horizontalScrollOffset: 0,
    );

    expect(atStart.startFrame, 0);
    expect(atStart.endFrame, 20);

    final inMiddle = timelineVisibleFrameRange(
      durationFrames: 600,
      pixelsPerFrame: 10,
      viewportWidth: 200,
      horizontalScrollOffset: AppDims.timelineFrameStartGutter + 120,
    );

    expect(inMiddle.startFrame, 12);
    expect(inMiddle.endFrame, 32);
  });

  test('pixels per frame for requested range clamps to zoom bounds', () {
    expect(
      timelinePixelsPerFrameForRange(
        durationFrames: 600,
        visibleStartFrame: 0,
        visibleEndFrame: 60,
        viewportWidth: 612,
      ),
      10,
    );
    expect(
      timelinePixelsPerFrameForRange(
        durationFrames: 600,
        visibleStartFrame: 0,
        visibleEndFrame: 1,
        viewportWidth: 900,
      ),
      TimelinePanelState.maxPixelsPerFrame,
    );
    expect(
      timelinePixelsPerFrameForRange(
        durationFrames: 600,
        visibleStartFrame: 0,
        visibleEndFrame: 600,
        viewportWidth: 120,
      ),
      TimelinePanelState.minPixelsPerFrame,
    );
    expect(
      timelinePixelsPerFrameForRange(
        durationFrames: 4200,
        visibleStartFrame: 0,
        visibleEndFrame: 4200,
        viewportWidth: 852,
        minPixelsPerFrame: timelineMinPixelsPerFrameForViewport(
          durationFrames: 4200,
          viewportWidth: 852,
        ),
      ),
      0.2,
    );
  });

  test('adaptive minimum pixels per frame can fit long timelines', () {
    expect(
      timelineMinPixelsPerFrameForViewport(
        durationFrames: 600,
        viewportWidth: 1200,
      ),
      1.98,
    );
    expect(
      timelineMinPixelsPerFrameForViewport(
        durationFrames: 4200,
        viewportWidth: 852,
      ),
      0.2,
    );
  });

  test('adaptive minimum pixels per frame keeps short timelines in bounds', () {
    const viewportWidth = 1360.0;
    final minPixelsPerFrame = timelineMinPixelsPerFrameForViewport(
      durationFrames: 300,
      viewportWidth: viewportWidth,
    );

    expect(minPixelsPerFrame, closeTo(4.493333333333333, 0.0001));
    expect(
      timelineContentWidth(
        durationFrames: 300,
        pixelsPerFrame: minPixelsPerFrame,
      ),
      closeTo(viewportWidth, 0.0001),
    );
  });

  test('adaptive minimum pixels per frame respects maximum zoom bound', () {
    expect(
      timelineMinPixelsPerFrameForViewport(
        durationFrames: 10,
        viewportWidth: 1200,
      ),
      TimelinePanelState.maxPixelsPerFrame,
    );
  });

  test('scale range expands around center until timeline start anchors', () {
    final centered = timelineScaleVisibleRange(
      durationFrames: 600,
      currentRange: const TimelineVisibleFrameRange(
        startFrame: 160,
        endFrame: 240,
      ),
      targetFrameSpan: 120,
    );

    expect(centered.startFrame, 140);
    expect(centered.endFrame, 260);

    final anchoredLeft = timelineScaleVisibleRange(
      durationFrames: 600,
      currentRange: const TimelineVisibleFrameRange(
        startFrame: 12,
        endFrame: 92,
      ),
      targetFrameSpan: 140,
    );

    expect(anchoredLeft.startFrame, 0);
    expect(anchoredLeft.endFrame, 140);

    final alreadyAnchoredLeft = timelineScaleVisibleRange(
      durationFrames: 600,
      currentRange: const TimelineVisibleFrameRange(
        startFrame: 0,
        endFrame: 80,
      ),
      targetFrameSpan: 140,
    );

    expect(alreadyAnchoredLeft.startFrame, 0);
    expect(alreadyAnchoredLeft.endFrame, 140);

    final latchedLeft = timelineScaleVisibleRange(
      durationFrames: 600,
      currentRange: const TimelineVisibleFrameRange(
        startFrame: 160,
        endFrame: 240,
      ),
      targetFrameSpan: 80,
      anchorLeft: true,
    );

    expect(latchedLeft.startFrame, 0);
    expect(latchedLeft.endFrame, 80);
  });

  test('cursor anchored zoom allocates range change by anchor position', () {
    final leftAnchored = timelineZoomVisibleRangeAtAnchor(
      durationFrames: 600,
      currentRange: const TimelineVisibleFrameRange(
        startFrame: 100,
        endFrame: 200,
      ),
      targetFrameSpan: 50,
      anchorFraction: 0,
    );

    expect(leftAnchored.startFrame, 100);
    expect(leftAnchored.endFrame, 150);

    final centered = timelineZoomVisibleRangeAtAnchor(
      durationFrames: 600,
      currentRange: const TimelineVisibleFrameRange(
        startFrame: 100,
        endFrame: 200,
      ),
      targetFrameSpan: 50,
      anchorFraction: 0.5,
    );

    expect(centered.startFrame, 125);
    expect(centered.endFrame, 175);

    final rightAnchored = timelineZoomVisibleRangeAtAnchor(
      durationFrames: 600,
      currentRange: const TimelineVisibleFrameRange(
        startFrame: 100,
        endFrame: 200,
      ),
      targetFrameSpan: 50,
      anchorFraction: 1,
    );

    expect(rightAnchored.startFrame, 150);
    expect(rightAnchored.endFrame, 200);
  });

  test('cursor anchored zoom clamps at timeline bounds', () {
    final leftBound = timelineZoomVisibleRangeAtAnchor(
      durationFrames: 600,
      currentRange: const TimelineVisibleFrameRange(
        startFrame: 0,
        endFrame: 100,
      ),
      targetFrameSpan: 150,
      anchorFraction: 0.25,
    );

    expect(leftBound.startFrame, 0);
    expect(leftBound.endFrame, 150);

    final rightBound = timelineZoomVisibleRangeAtAnchor(
      durationFrames: 600,
      currentRange: const TimelineVisibleFrameRange(
        startFrame: 500,
        endFrame: 600,
      ),
      targetFrameSpan: 150,
      anchorFraction: 0.75,
    );

    expect(rightBound.startFrame, 450);
    expect(rightBound.endFrame, 600);
  });

  test('scroll offset calculation clamps to content bounds', () {
    expect(
      timelineScrollOffsetForStartFrame(
        durationFrames: 600,
        pixelsPerFrame: 10,
        viewportWidth: 300,
        startFrame: 0,
      ),
      0,
    );
    expect(
      timelineScrollOffsetForStartFrame(
        durationFrames: 600,
        pixelsPerFrame: 10,
        viewportWidth: 300,
        startFrame: 20,
      ),
      AppDims.timelineFrameStartGutter + 200,
    );
    expect(
      timelineScrollOffsetForStartFrame(
        durationFrames: 600,
        pixelsPerFrame: 10,
        viewportWidth: 300,
        startFrame: 9999,
      ),
      timelineContentWidth(durationFrames: 600, pixelsPerFrame: 10) - 300,
    );
  });

  test('scrollbar thumb geometry reflects visible content portion', () {
    final geometry = timelineScrollbarGeometry(
      contentWidth: 1000,
      viewportWidth: 250,
      scrollOffset: 375,
      trackWidth: 400,
    );

    expect(geometry.thumbWidth, 100);
    expect(geometry.thumbLeft, 150);

    final full = timelineScrollbarGeometry(
      contentWidth: 250,
      viewportWidth: 250,
      scrollOffset: 0,
      trackWidth: 400,
    );

    expect(full.thumbWidth, 400);
    expect(full.thumbLeft, 0);
  });

  test(
    'graph plot rect aligns the X origin with the timeline frame gutter',
    () {
      final rect = graphPlotRect(const Size(400, 200));
      // Left edge equals the timeline frame gutter so the graph X axis
      // shares the same origin as the dope sheet ruler, the playhead
      // and the keyframe diamonds. Top, right and bottom still get the
      // standard graph plot inset.
      expect(rect, const Rect.fromLTWH(12, 14, 374, 172));
    },
  );

  test('graph leading inset offsets full timeline content', () {
    const leadingInset = AppDims.timelineGraphYAxisWidth;
    const pixelsPerFrame = 10.0;

    expect(
      timelineContentWidth(
        durationFrames: 60,
        pixelsPerFrame: pixelsPerFrame,
        leadingInset: leadingInset,
      ),
      leadingInset + AppDims.timelineFrameStartGutter + 60 * pixelsPerFrame,
    );

    final visible = timelineVisibleFrameRange(
      durationFrames: 60,
      pixelsPerFrame: pixelsPerFrame,
      viewportWidth: 248,
      horizontalScrollOffset: 0,
      leadingInset: leadingInset,
    );
    expect(visible.startFrame, 0);
    expect(visible.endFrame, 20);

    expect(
      timelineScrollOffsetForStartFrame(
        durationFrames: 60,
        pixelsPerFrame: pixelsPerFrame,
        viewportWidth: 248,
        startFrame: 13,
        leadingInset: leadingInset,
      ),
      leadingInset + AppDims.timelineFrameStartGutter + 13 * pixelsPerFrame,
    );
  });

  test('graph plot rect clamps width and height to zero on tiny widgets', () {
    final rect = graphPlotRect(const Size(20, 10));
    // 20 - 12 - 14 is negative; width must clamp to 0. Height 10 - 28 is
    // negative; height must clamp to 0.
    expect(rect.left, AppDims.timelineFrameStartGutter);
    expect(rect.top, graphPlotInset);
    expect(rect.width, 0);
    expect(rect.height, 0);
  });

  test('graph value range span floors at a positive minimum', () {
    const flat = TimelineGraphValueRange(min: 5, max: 5);
    expect(flat.span, 0.0001);
  });

  test('graph Y scroll returns positive delta for wheel up (dy < 0)', () {
    const range = TimelineGraphValueRange(min: 0, max: 100);
    // 120 px wheel up on a 200 px plot with the default factor 0.15
    // should yield a delta of about +9 (15% of the 60 % of span covered
    // by 120 / 200 of the plot).
    final delta = graphYScrollDeltaValue(
      scrollDeltaY: -120,
      plotHeight: 200,
      range: range,
      scrollFactor: 0.15,
    );
    expect(delta, closeTo(9.0, 0.0001));
  });

  test('graph Y scroll returns negative delta for wheel down (dy > 0)', () {
    const range = TimelineGraphValueRange(min: 0, max: 100);
    final delta = graphYScrollDeltaValue(
      scrollDeltaY: 80,
      plotHeight: 200,
      range: range,
      scrollFactor: 0.15,
    );
    // 80 / 200 * 100 * 0.15 = 6, negated because dy > 0.
    expect(delta, closeTo(-6.0, 0.0001));
  });

  test('graph Y scroll scales with the range span (zoom-adaptive)', () {
    const zoomedIn = TimelineGraphValueRange(min: 0, max: 10);
    const zoomedOut = TimelineGraphValueRange(min: 0, max: 1000);
    final deltaZoomedIn = graphYScrollDeltaValue(
      scrollDeltaY: -120,
      plotHeight: 200,
      range: zoomedIn,
      scrollFactor: 0.15,
    );
    final deltaZoomedOut = graphYScrollDeltaValue(
      scrollDeltaY: -120,
      plotHeight: 200,
      range: zoomedOut,
      scrollFactor: 0.15,
    );
    // Same wheel notch: zoomed-out user covers 100x more value space.
    expect(deltaZoomedOut / deltaZoomedIn, closeTo(100.0, 0.0001));
  });

  test('graph Y scroll returns zero when plot height is non-positive', () {
    const range = TimelineGraphValueRange(min: 0, max: 100);
    expect(
      graphYScrollDeltaValue(
        scrollDeltaY: -120,
        plotHeight: 0,
        range: range,
        scrollFactor: 0.15,
      ),
      0,
    );
  });

  test('graph value range equality compares both bounds', () {
    const a = TimelineGraphValueRange(min: -1, max: 2);
    const b = TimelineGraphValueRange(min: -1, max: 2);
    const c = TimelineGraphValueRange(min: -1, max: 3);
    expect(a, b);
    expect(a, isNot(c));
    expect(a.hashCode, b.hashCode);
  });
}
