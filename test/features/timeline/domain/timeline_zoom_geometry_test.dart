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
}
