import 'package:animation_app/features/timeline/domain/timeline_metrics.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test('time major ticks keep readable spacing across zoom levels', () {
    const zoomedOut = TimelineMetrics(
      durationFrames: 36000,
      pixelsPerFrame: 0.02,
      fpsNumerator: 60,
      fpsDenominator: 1,
    );
    const defaultZoom = TimelineMetrics(
      durationFrames: 600,
      pixelsPerFrame: 4,
      fpsNumerator: 60,
      fpsDenominator: 1,
    );
    const zoomedIn = TimelineMetrics(
      durationFrames: 120,
      pixelsPerFrame: 48,
      fpsNumerator: 60,
      fpsDenominator: 1,
    );

    expect(
      zoomedOut.timeMajorTickEvery,
      greaterThan(defaultZoom.timeMajorTickEvery),
    );
    expect(
      defaultZoom.timeMajorTickEvery,
      greaterThan(zoomedIn.timeMajorTickEvery),
    );
    expect(
      zoomedOut.timeMajorTickEvery * zoomedOut.pixelsPerFrame,
      greaterThanOrEqualTo(150),
    );
    expect(
      defaultZoom.timeMajorTickEvery * defaultZoom.pixelsPerFrame,
      greaterThanOrEqualTo(150),
    );
    expect(
      zoomedIn.timeMajorTickEvery * zoomedIn.pixelsPerFrame,
      greaterThanOrEqualTo(150),
    );
  });

  test('time labels switch between minutes seconds and frame timecode', () {
    const metrics = TimelineMetrics(
      durationFrames: 6000,
      pixelsPerFrame: 12,
      fpsNumerator: 60,
      fpsDenominator: 1,
    );

    expect(metrics.timeLabelForFrame(0), '0:00s');
    expect(metrics.timeLabelForFrame(60), '00:01s');
    expect(metrics.timeLabelForFrame(150), '02:30s');
    expect(metrics.timeLabelForFrame(3600), '1m');
    expect(metrics.timeLabelForFrame(4500), '01:15s');
    expect(metrics.timeLabelForFrame(4597), '01:16:37');
  });

  test('frame ticks thin out when zoomed out', () {
    const zoomedOut = TimelineMetrics(
      durationFrames: 4200,
      pixelsPerFrame: 0.2,
      fpsNumerator: 60,
      fpsDenominator: 1,
    );
    const defaultZoom = TimelineMetrics(
      durationFrames: 600,
      pixelsPerFrame: 4,
      fpsNumerator: 60,
      fpsDenominator: 1,
    );
    const zoomedIn = TimelineMetrics(
      durationFrames: 120,
      pixelsPerFrame: 48,
      fpsNumerator: 60,
      fpsDenominator: 1,
    );

    expect(zoomedOut.majorTickEvery, greaterThan(defaultZoom.majorTickEvery));
    expect(defaultZoom.majorTickEvery, greaterThan(zoomedIn.majorTickEvery));
    expect(
      zoomedOut.majorTickEvery * zoomedOut.pixelsPerFrame,
      greaterThanOrEqualTo(28),
    );
    expect(
      defaultZoom.majorTickEvery * defaultZoom.pixelsPerFrame,
      greaterThanOrEqualTo(28),
    );
    expect(zoomedIn.majorTickEvery, 1);
    expect(zoomedOut.minorTickEvery, lessThan(zoomedOut.majorTickEvery));
    expect(
      zoomedOut.minorTickEvery * zoomedOut.pixelsPerFrame,
      greaterThanOrEqualTo(8),
    );
  });
}
