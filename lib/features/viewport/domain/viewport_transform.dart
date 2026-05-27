import 'dart:math' as math;
import 'dart:ui';

enum ViewportZoomMode { fit, manual }

class ViewportDisplayMetrics {
  const ViewportDisplayMetrics({
    required this.fitScale,
    required this.displayScale,
    required this.canvasRect,
  });

  final double fitScale;
  final double displayScale;
  final Rect canvasRect;
}

class NativePresentationSize {
  const NativePresentationSize({required this.width, required this.height});

  final int width;
  final int height;
}

class NativeOverlayPresentationMetrics {
  const NativeOverlayPresentationMetrics({
    required this.size,
    required this.visibleRect,
    required this.canvasOrigin,
    required this.scale,
  });

  final NativePresentationSize size;
  final Rect visibleRect;
  final Offset canvasOrigin;
  final Offset scale;
}

NativePresentationSize computeNativePresentationSize({
  required Size compositionSize,
  required Size displaySize,
  required double devicePixelRatio,
}) {
  if (compositionSize.width <= 0 ||
      compositionSize.height <= 0 ||
      displaySize.width <= 0 ||
      displaySize.height <= 0) {
    return const NativePresentationSize(width: 1, height: 1);
  }

  final pixelRatio = devicePixelRatio.isFinite && devicePixelRatio > 0
      ? devicePixelRatio
      : 1.0;
  final width = (displaySize.width * pixelRatio)
      .round()
      .clamp(1, compositionSize.width.round())
      .toInt();
  final height = (displaySize.height * pixelRatio)
      .round()
      .clamp(1, compositionSize.height.round())
      .toInt();
  return NativePresentationSize(width: width, height: height);
}

NativeOverlayPresentationMetrics computeNativeOverlayPresentationMetrics({
  required Size viewportSize,
  required Rect canvasRect,
  required Size compositionSize,
  required Size displaySize,
  required double devicePixelRatio,
}) {
  final viewportRect = Offset.zero & viewportSize;
  final visibleRect = canvasRect.intersect(viewportRect);
  if (visibleRect.isEmpty ||
      compositionSize.width <= 0 ||
      compositionSize.height <= 0 ||
      displaySize.width <= 0 ||
      displaySize.height <= 0) {
    return const NativeOverlayPresentationMetrics(
      size: NativePresentationSize(width: 1, height: 1),
      visibleRect: Rect.zero,
      canvasOrigin: Offset.zero,
      scale: Offset(1, 1),
    );
  }

  final pixelRatio = devicePixelRatio.isFinite && devicePixelRatio > 0
      ? devicePixelRatio
      : 1.0;
  final width = (visibleRect.width * pixelRatio).round().clamp(1, 8192).toInt();
  final height = (visibleRect.height * pixelRatio)
      .round()
      .clamp(1, 8192)
      .toInt();
  final visibleCanvasWidth =
      visibleRect.width / canvasRect.width * compositionSize.width;
  final visibleCanvasHeight =
      visibleRect.height / canvasRect.height * compositionSize.height;
  final canvasOrigin = Offset(
    (visibleRect.left - canvasRect.left) /
        canvasRect.width *
        compositionSize.width,
    (visibleRect.top - canvasRect.top) /
        canvasRect.height *
        compositionSize.height,
  );
  return NativeOverlayPresentationMetrics(
    size: NativePresentationSize(width: width, height: height),
    visibleRect: visibleRect,
    canvasOrigin: canvasOrigin,
    scale: Offset(width / visibleCanvasWidth, height / visibleCanvasHeight),
  );
}

ViewportDisplayMetrics computeViewportDisplayMetrics({
  required Size viewportSize,
  required Size compositionSize,
  required ViewportZoomMode zoomMode,
  required double manualScale,
  required Offset pan,
}) {
  if (viewportSize.width <= 0 ||
      viewportSize.height <= 0 ||
      compositionSize.width <= 0 ||
      compositionSize.height <= 0) {
    return const ViewportDisplayMetrics(
      fitScale: 1.0,
      displayScale: 1.0,
      canvasRect: Rect.zero,
    );
  }

  final fitScale = math.min(
    viewportSize.width / compositionSize.width,
    viewportSize.height / compositionSize.height,
  );
  final displayScale = zoomMode == ViewportZoomMode.fit
      ? fitScale
      : manualScale;
  final displayWidth = compositionSize.width * displayScale;
  final displayHeight = compositionSize.height * displayScale;
  final centerLeft = (viewportSize.width - displayWidth) * 0.5;
  final centerTop = (viewportSize.height - displayHeight) * 0.5;

  return ViewportDisplayMetrics(
    fitScale: fitScale,
    displayScale: displayScale,
    canvasRect: Rect.fromLTWH(
      centerLeft + pan.dx,
      centerTop + pan.dy,
      displayWidth,
      displayHeight,
    ),
  );
}

ViewportDisplayMetrics snapViewportDisplayMetricsToDevicePixels(
  ViewportDisplayMetrics metrics, {
  required double devicePixelRatio,
  required Size compositionSize,
}) {
  if (!devicePixelRatio.isFinite ||
      devicePixelRatio <= 0 ||
      metrics.canvasRect.isEmpty ||
      compositionSize.width <= 0 ||
      compositionSize.height <= 0) {
    return metrics;
  }

  double snap(double value) =>
      (value * devicePixelRatio).round() / devicePixelRatio;

  final snappedRect = Rect.fromLTRB(
    snap(metrics.canvasRect.left),
    snap(metrics.canvasRect.top),
    snap(metrics.canvasRect.right),
    snap(metrics.canvasRect.bottom),
  );
  if (snappedRect.width <= 0 || snappedRect.height <= 0) {
    return metrics;
  }

  return ViewportDisplayMetrics(
    fitScale: metrics.fitScale,
    displayScale: snappedRect.width / compositionSize.width,
    canvasRect: snappedRect,
  );
}

Offset? mapViewportToCanvas({
  required Offset viewportPoint,
  required Size compositionSize,
  required Rect canvasRect,
  required bool requireInside,
  required bool clampToBounds,
}) {
  if (canvasRect.width <= 0 ||
      canvasRect.height <= 0 ||
      compositionSize.width <= 0 ||
      compositionSize.height <= 0) {
    return null;
  }

  final inside = canvasRect.contains(viewportPoint);
  if (requireInside && !inside) {
    return null;
  }

  var x =
      (viewportPoint.dx - canvasRect.left) /
      canvasRect.width *
      compositionSize.width;
  var y =
      (viewportPoint.dy - canvasRect.top) /
      canvasRect.height *
      compositionSize.height;

  if (clampToBounds) {
    x = x.clamp(0.0, compositionSize.width - 1.0);
    y = y.clamp(0.0, compositionSize.height - 1.0);
  }

  return Offset(x, y);
}

Offset smoothZoomedOutCanvasPoint({
  required Offset? previous,
  required Offset next,
  required double displayScale,
}) {
  if (previous == null || displayScale >= 1.0) {
    return next;
  }

  final zoomOutT = ((1.0 - displayScale) / 0.9).clamp(0.0, 1.0);
  final alpha = lerpDouble(0.72, 0.30, zoomOutT)!;
  return Offset(
    previous.dx + (next.dx - previous.dx) * alpha,
    previous.dy + (next.dy - previous.dy) * alpha,
  );
}
