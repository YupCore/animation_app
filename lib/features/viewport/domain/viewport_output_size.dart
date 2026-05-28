import 'dart:ui';

class ViewportOutputSize {
  const ViewportOutputSize({required this.width, required this.height});

  final int width;
  final int height;
}

ViewportOutputSize computeViewportOutputSize({
  required Size viewportSize,
  required double devicePixelRatio,
}) {
  if (viewportSize.width <= 0 || viewportSize.height <= 0) {
    return const ViewportOutputSize(width: 1, height: 1);
  }

  final pixelRatio = devicePixelRatio.isFinite && devicePixelRatio > 0
      ? devicePixelRatio
      : 1.0;
  final width = (viewportSize.width * pixelRatio)
      .round()
      .clamp(1, 0x7fffffff)
      .toInt();
  final height = (viewportSize.height * pixelRatio)
      .round()
      .clamp(1, 0x7fffffff)
      .toInt();
  return ViewportOutputSize(width: width, height: height);
}
