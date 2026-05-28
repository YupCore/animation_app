enum ViewportTransformMode { rect, translate, rotate, scale }

enum ViewportTransformBoundsPolicy { sourceBounds, contentBounds }

class ViewportTransformToolState {
  const ViewportTransformToolState({
    required this.mode,
    required this.boundsPolicy,
    required this.pivotCompensationEnabled,
  });

  final ViewportTransformMode mode;
  final ViewportTransformBoundsPolicy boundsPolicy;
  final bool pivotCompensationEnabled;

  static const defaults = ViewportTransformToolState(
    mode: ViewportTransformMode.rect,
    boundsPolicy: ViewportTransformBoundsPolicy.sourceBounds,
    pivotCompensationEnabled: true,
  );

  ViewportTransformToolState copyWith({
    ViewportTransformMode? mode,
    ViewportTransformBoundsPolicy? boundsPolicy,
    bool? pivotCompensationEnabled,
  }) {
    return ViewportTransformToolState(
      mode: mode ?? this.mode,
      boundsPolicy: boundsPolicy ?? this.boundsPolicy,
      pivotCompensationEnabled:
          pivotCompensationEnabled ?? this.pivotCompensationEnabled,
    );
  }

  @override
  bool operator ==(Object other) {
    return other is ViewportTransformToolState &&
        other.mode == mode &&
        other.boundsPolicy == boundsPolicy &&
        other.pivotCompensationEnabled == pivotCompensationEnabled;
  }

  @override
  int get hashCode => Object.hash(mode, boundsPolicy, pivotCompensationEnabled);
}

String viewportTransformModeLabel(ViewportTransformMode mode) {
  return switch (mode) {
    ViewportTransformMode.rect => 'Rect',
    ViewportTransformMode.translate => 'Translate',
    ViewportTransformMode.rotate => 'Rotate',
    ViewportTransformMode.scale => 'Scale',
  };
}

String viewportTransformBoundsPolicyLabel(
  ViewportTransformBoundsPolicy policy,
) {
  return switch (policy) {
    ViewportTransformBoundsPolicy.sourceBounds => 'Source bounds',
    ViewportTransformBoundsPolicy.contentBounds => 'Content bounds',
  };
}
