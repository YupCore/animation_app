import 'dart:ui';

import 'package:animation_app/features/viewport/domain/viewport_transform.dart';

class ViewportTransformState {
  const ViewportTransformState({
    required this.zoomMode,
    required this.manualScale,
    required this.pan,
  });

  final ViewportZoomMode zoomMode;
  final double manualScale;
  final Offset pan;

  factory ViewportTransformState.initial() => const ViewportTransformState(
    zoomMode: ViewportZoomMode.fit,
    manualScale: 1.0,
    pan: Offset.zero,
  );

  ViewportTransformState copyWith({
    ViewportZoomMode? zoomMode,
    double? manualScale,
    Offset? pan,
  }) {
    return ViewportTransformState(
      zoomMode: zoomMode ?? this.zoomMode,
      manualScale: manualScale ?? this.manualScale,
      pan: pan ?? this.pan,
    );
  }
}

class ViewportPanelState {
  final int activeCompositionId;
  final String activeCompositionTitle;
  final int compositionWidth;
  final int compositionHeight;
  final ViewportTransformState transform;

  const ViewportPanelState({
    required this.activeCompositionId,
    required this.activeCompositionTitle,
    required this.compositionWidth,
    required this.compositionHeight,
    required this.transform,
  });

  factory ViewportPanelState.initial() => const ViewportPanelState(
    activeCompositionId: 1,
    activeCompositionTitle: 'Composition 1',
    compositionWidth: 1920,
    compositionHeight: 1080,
    transform: ViewportTransformState(
      zoomMode: ViewportZoomMode.fit,
      manualScale: 1.0,
      pan: Offset.zero,
    ),
  );

  ViewportPanelState copyWith({
    int? activeCompositionId,
    String? activeCompositionTitle,
    int? compositionWidth,
    int? compositionHeight,
    ViewportTransformState? transform,
  }) {
    return ViewportPanelState(
      activeCompositionId: activeCompositionId ?? this.activeCompositionId,
      activeCompositionTitle:
          activeCompositionTitle ?? this.activeCompositionTitle,
      compositionWidth: compositionWidth ?? this.compositionWidth,
      compositionHeight: compositionHeight ?? this.compositionHeight,
      transform: transform ?? this.transform,
    );
  }
}
