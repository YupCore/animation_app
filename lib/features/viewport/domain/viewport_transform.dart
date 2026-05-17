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

NativePresentationSize computeNativePresentationSize({
  required Size compositionSize,
  required double displayScale,
}) {
  if (compositionSize.width <= 0 ||
      compositionSize.height <= 0 ||
      displayScale <= 0 ||
      !displayScale.isFinite) {
    return const NativePresentationSize(width: 1, height: 1);
  }

  final cappedScale = math.min(displayScale, 1.0);
  final width = (compositionSize.width * cappedScale)
      .round()
      .clamp(1, compositionSize.width.round())
      .toInt();
  final height = (compositionSize.height * cappedScale)
      .round()
      .clamp(1, compositionSize.height.round())
      .toInt();
  return NativePresentationSize(width: width, height: height);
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
