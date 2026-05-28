import 'dart:ui';

import 'package:animation_app/features/viewport/domain/viewport_transform.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  const compositionSize = Size(1920, 1080);

  test('fit keeps 16:9 centered in wide viewport', () {
    const viewportSize = Size(1600, 800);
    final metrics = computeViewportDisplayMetrics(
      viewportSize: viewportSize,
      compositionSize: compositionSize,
      zoomMode: ViewportZoomMode.fit,
      manualScale: 1.0,
      pan: Offset.zero,
    );

    expect(
      metrics.canvasRect.width / metrics.canvasRect.height,
      closeTo(16 / 9, 0.0001),
    );
    expect(
      metrics.canvasRect.center.dx,
      closeTo(viewportSize.width / 2, 0.0001),
    );
    expect(
      metrics.canvasRect.center.dy,
      closeTo(viewportSize.height / 2, 0.0001),
    );
  });

  test('fit keeps 16:9 centered in tall viewport', () {
    const viewportSize = Size(900, 900);
    final metrics = computeViewportDisplayMetrics(
      viewportSize: viewportSize,
      compositionSize: compositionSize,
      zoomMode: ViewportZoomMode.fit,
      manualScale: 1.0,
      pan: Offset.zero,
    );

    expect(
      metrics.canvasRect.width / metrics.canvasRect.height,
      closeTo(16 / 9, 0.0001),
    );
    expect(
      metrics.canvasRect.center.dx,
      closeTo(viewportSize.width / 2, 0.0001),
    );
    expect(
      metrics.canvasRect.center.dy,
      closeTo(viewportSize.height / 2, 0.0001),
    );
  });

  test('viewport center maps to canvas center in fit mode', () {
    const viewportSize = Size(1600, 800);
    final metrics = computeViewportDisplayMetrics(
      viewportSize: viewportSize,
      compositionSize: compositionSize,
      zoomMode: ViewportZoomMode.fit,
      manualScale: 1.0,
      pan: Offset.zero,
    );
    final canvasPoint = mapViewportToCanvas(
      viewportPoint: const Offset(800, 400),
      compositionSize: compositionSize,
      canvasRect: metrics.canvasRect,
      requireInside: true,
      clampToBounds: false,
    );

    expect(canvasPoint, isNotNull);
    expect(canvasPoint!.dx, closeTo(960, 0.5));
    expect(canvasPoint.dy, closeTo(540, 0.5));
  });

  test('manual pan shifts mapping by delta', () {
    const viewportSize = Size(1600, 900);
    final fitMetrics = computeViewportDisplayMetrics(
      viewportSize: viewportSize,
      compositionSize: compositionSize,
      zoomMode: ViewportZoomMode.fit,
      manualScale: 1.0,
      pan: Offset.zero,
    );
    final panMetrics = computeViewportDisplayMetrics(
      viewportSize: viewportSize,
      compositionSize: compositionSize,
      zoomMode: ViewportZoomMode.manual,
      manualScale: fitMetrics.displayScale,
      pan: const Offset(120, 40),
    );
    final sample = fitMetrics.canvasRect.topLeft + const Offset(300, 200);
    final fitCanvas = mapViewportToCanvas(
      viewportPoint: sample,
      compositionSize: compositionSize,
      canvasRect: fitMetrics.canvasRect,
      requireInside: true,
      clampToBounds: false,
    );
    final panCanvas = mapViewportToCanvas(
      viewportPoint: sample + const Offset(120, 40),
      compositionSize: compositionSize,
      canvasRect: panMetrics.canvasRect,
      requireInside: true,
      clampToBounds: false,
    );

    expect(fitCanvas, isNotNull);
    expect(panCanvas, isNotNull);
    expect(panCanvas!.dx, closeTo(fitCanvas!.dx, 0.0001));
    expect(panCanvas.dy, closeTo(fitCanvas.dy, 0.0001));
  });

  test('outside point returns null when requireInside=true', () {
    const viewportSize = Size(800, 600);
    final metrics = computeViewportDisplayMetrics(
      viewportSize: viewportSize,
      compositionSize: compositionSize,
      zoomMode: ViewportZoomMode.fit,
      manualScale: 1.0,
      pan: Offset.zero,
    );
    final canvasPoint = mapViewportToCanvas(
      viewportPoint: const Offset(2, 2),
      compositionSize: compositionSize,
      canvasRect: metrics.canvasRect,
      requireInside: true,
      clampToBounds: false,
    );

    expect(canvasPoint, isNull);
  });

  test('zoomed-out canvas input smoothing dampens large canvas jumps', () {
    final smoothed = smoothZoomedOutCanvasPoint(
      previous: const Offset(100, 100),
      next: const Offset(200, 100),
      displayScale: 0.25,
    );

    expect(smoothed.dx, greaterThan(100));
    expect(smoothed.dx, lessThan(200));
    expect(smoothed.dy, 100);
  });

  test('canvas input smoothing is bypassed at 100 percent and above', () {
    final smoothed = smoothZoomedOutCanvasPoint(
      previous: const Offset(100, 100),
      next: const Offset(200, 150),
      displayScale: 1.0,
    );

    expect(smoothed, const Offset(200, 150));
  });

  test('native presentation size follows fit scale below 100 percent', () {
    final size = computeNativePresentationSize(
      compositionSize: compositionSize,
      displaySize: const Size(960, 540),
      devicePixelRatio: 1.0,
    );

    expect(size.width, 960);
    expect(size.height, 540);
  });

  test('native presentation size uses physical display pixels', () {
    final size = computeNativePresentationSize(
      compositionSize: compositionSize,
      displaySize: const Size(480, 270),
      devicePixelRatio: 2.0,
    );

    expect(size.width, 960);
    expect(size.height, 540);
  });

  test(
    'native presentation size caps zoomed-in output at composition size',
    () {
      final size = computeNativePresentationSize(
        compositionSize: compositionSize,
        displaySize: const Size(15360, 8640),
        devicePixelRatio: 2.0,
      );

      expect(size.width, 1920);
      expect(size.height, 1080);
    },
  );

  test('native presentation size ignores pan-only changes', () {
    final fitMetrics = computeViewportDisplayMetrics(
      viewportSize: const Size(960, 540),
      compositionSize: compositionSize,
      zoomMode: ViewportZoomMode.fit,
      manualScale: 1.0,
      pan: Offset.zero,
    );
    final panMetrics = computeViewportDisplayMetrics(
      viewportSize: const Size(960, 540),
      compositionSize: compositionSize,
      zoomMode: ViewportZoomMode.manual,
      manualScale: fitMetrics.displayScale,
      pan: const Offset(240, 120),
    );

    final fitSize = computeNativePresentationSize(
      compositionSize: compositionSize,
      displaySize: fitMetrics.canvasRect.size,
      devicePixelRatio: 1.0,
    );
    final panSize = computeNativePresentationSize(
      compositionSize: compositionSize,
      displaySize: panMetrics.canvasRect.size,
      devicePixelRatio: 1.0,
    );

    expect(panSize.width, fitSize.width);
    expect(panSize.height, fitSize.height);
  });

  test('native presentation size returns safe 1x1 for invalid dimensions', () {
    final size = computeNativePresentationSize(
      compositionSize: const Size(0, 1080),
      displaySize: const Size(960, 540),
      devicePixelRatio: 1.0,
    );

    expect(size.width, 1);
    expect(size.height, 1);
  });

  test('viewport canvas rect snaps to device pixels', () {
    final metrics = computeViewportDisplayMetrics(
      viewportSize: const Size(801, 601),
      compositionSize: const Size(100, 100),
      zoomMode: ViewportZoomMode.manual,
      manualScale: 2.335,
      pan: Offset.zero,
    );

    final snapped = snapViewportDisplayMetricsToDevicePixels(
      metrics,
      devicePixelRatio: 2.0,
      compositionSize: const Size(100, 100),
    );

    expect(snapped.canvasRect.left * 2.0, closeTo(568, 0.0001));
    expect(snapped.canvasRect.width * 2.0, closeTo(467, 0.0001));
  });
}
