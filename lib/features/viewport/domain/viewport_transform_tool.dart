enum ViewportTransformMode { rect, translate, rotate, scale }

enum ViewportTransformSpace { local, world }

enum ViewportTransformTarget { layer, cel }

class ViewportTransformToolState {
  const ViewportTransformToolState({
    required this.mode,
    required this.target,
    required this.space,
    required this.pivotCompensationEnabled,
    required this.snapEnabled,
    required this.maintainAspectRatioEnabled,
    required this.translateSnap,
    required this.rotateSnapDegrees,
    required this.scaleSnap,
  });

  final ViewportTransformMode mode;
  final ViewportTransformTarget target;
  final ViewportTransformSpace space;
  final bool pivotCompensationEnabled;
  final bool snapEnabled;
  final bool maintainAspectRatioEnabled;
  final double translateSnap;
  final double rotateSnapDegrees;
  final double scaleSnap;

  static const defaults = ViewportTransformToolState(
    mode: ViewportTransformMode.rect,
    target: ViewportTransformTarget.layer,
    space: ViewportTransformSpace.local,
    pivotCompensationEnabled: true,
    snapEnabled: false,
    maintainAspectRatioEnabled: false,
    translateSnap: 8.0,
    rotateSnapDegrees: 15.0,
    scaleSnap: 0.1,
  );

  ViewportTransformToolState copyWith({
    ViewportTransformMode? mode,
    ViewportTransformTarget? target,
    ViewportTransformSpace? space,
    bool? pivotCompensationEnabled,
    bool? snapEnabled,
    bool? maintainAspectRatioEnabled,
    double? translateSnap,
    double? rotateSnapDegrees,
    double? scaleSnap,
  }) {
    return ViewportTransformToolState(
      mode: mode ?? this.mode,
      target: target ?? this.target,
      space: space ?? this.space,
      pivotCompensationEnabled:
          pivotCompensationEnabled ?? this.pivotCompensationEnabled,
      snapEnabled: snapEnabled ?? this.snapEnabled,
      maintainAspectRatioEnabled:
          maintainAspectRatioEnabled ?? this.maintainAspectRatioEnabled,
      translateSnap: translateSnap ?? this.translateSnap,
      rotateSnapDegrees: rotateSnapDegrees ?? this.rotateSnapDegrees,
      scaleSnap: scaleSnap ?? this.scaleSnap,
    );
  }

  @override
  bool operator ==(Object other) {
    return other is ViewportTransformToolState &&
        other.mode == mode &&
        other.target == target &&
        other.space == space &&
        other.pivotCompensationEnabled == pivotCompensationEnabled &&
        other.snapEnabled == snapEnabled &&
        other.maintainAspectRatioEnabled == maintainAspectRatioEnabled &&
        other.translateSnap == translateSnap &&
        other.rotateSnapDegrees == rotateSnapDegrees &&
        other.scaleSnap == scaleSnap;
  }

  @override
  int get hashCode => Object.hash(
    mode,
    target,
    space,
    pivotCompensationEnabled,
    snapEnabled,
    maintainAspectRatioEnabled,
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

String viewportTransformTargetLabel(ViewportTransformTarget target) {
  return switch (target) {
    ViewportTransformTarget.layer => 'Frame',
    ViewportTransformTarget.cel => 'Artwork',
  };
}
