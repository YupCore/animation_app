enum ViewportTransformMode { rect, translate, rotate, scale }

enum ViewportTransformBoundsPolicy { sourceBounds, contentBounds }

enum ViewportTransformSpace { local, world }

class ViewportTransformToolState {
  const ViewportTransformToolState({
    required this.mode,
    required this.boundsPolicy,
    required this.space,
    required this.pivotCompensationEnabled,
    required this.snapEnabled,
    required this.translateSnap,
    required this.rotateSnapDegrees,
    required this.scaleSnap,
  });

  final ViewportTransformMode mode;
  final ViewportTransformBoundsPolicy boundsPolicy;
  final ViewportTransformSpace space;
  final bool pivotCompensationEnabled;
  final bool snapEnabled;
  final double translateSnap;
  final double rotateSnapDegrees;
  final double scaleSnap;

  static const defaults = ViewportTransformToolState(
    mode: ViewportTransformMode.rect,
    boundsPolicy: ViewportTransformBoundsPolicy.sourceBounds,
    space: ViewportTransformSpace.local,
    pivotCompensationEnabled: true,
    snapEnabled: false,
    translateSnap: 8.0,
    rotateSnapDegrees: 15.0,
    scaleSnap: 0.1,
  );

  ViewportTransformToolState copyWith({
    ViewportTransformMode? mode,
    ViewportTransformBoundsPolicy? boundsPolicy,
    ViewportTransformSpace? space,
    bool? pivotCompensationEnabled,
    bool? snapEnabled,
    double? translateSnap,
    double? rotateSnapDegrees,
    double? scaleSnap,
  }) {
    return ViewportTransformToolState(
      mode: mode ?? this.mode,
      boundsPolicy: boundsPolicy ?? this.boundsPolicy,
      space: space ?? this.space,
      pivotCompensationEnabled:
          pivotCompensationEnabled ?? this.pivotCompensationEnabled,
      snapEnabled: snapEnabled ?? this.snapEnabled,
      translateSnap: translateSnap ?? this.translateSnap,
      rotateSnapDegrees: rotateSnapDegrees ?? this.rotateSnapDegrees,
      scaleSnap: scaleSnap ?? this.scaleSnap,
    );
  }

  @override
  bool operator ==(Object other) {
    return other is ViewportTransformToolState &&
        other.mode == mode &&
        other.boundsPolicy == boundsPolicy &&
        other.space == space &&
        other.pivotCompensationEnabled == pivotCompensationEnabled &&
        other.snapEnabled == snapEnabled &&
        other.translateSnap == translateSnap &&
        other.rotateSnapDegrees == rotateSnapDegrees &&
        other.scaleSnap == scaleSnap;
  }

  @override
  int get hashCode => Object.hash(
    mode,
    boundsPolicy,
    space,
    pivotCompensationEnabled,
    snapEnabled,
    translateSnap,
    rotateSnapDegrees,
    scaleSnap,
  );
}

String viewportTransformModeLabel(ViewportTransformMode mode) {
  return switch (mode) {
    ViewportTransformMode.rect => 'Rect',
    ViewportTransformMode.translate => 'Translate',
    ViewportTransformMode.rotate => 'Rotate',
    ViewportTransformMode.scale => 'Scale',
  };
}

String viewportTransformSpaceLabel(ViewportTransformSpace space) {
  return switch (space) {
    ViewportTransformSpace.local => 'Local',
    ViewportTransformSpace.world => 'World',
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
