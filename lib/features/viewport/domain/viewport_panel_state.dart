import 'dart:ui';

import 'package:animation_app/features/viewport/domain/viewport_transform.dart';
import 'package:animation_app/shared/engine/engine_service.dart';

class ViewportComposition {
  const ViewportComposition({
    required this.id,
    required this.title,
    required this.nativeCompositionId,
    required this.width,
    required this.height,
    this.requestedFrame = 0,
    this.viewportTexture,
  });

  final String id;
  final String title;
  final int nativeCompositionId;
  final int width;
  final int height;
  final int requestedFrame;
  final EngineViewportTexture? viewportTexture;
}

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
  final List<ViewportComposition> compositions;
  final String activeCompositionId;
  final ViewportTransformState transform;

  const ViewportPanelState({
    required this.compositions,
    required this.activeCompositionId,
    required this.transform,
  });

  factory ViewportPanelState.initial() => const ViewportPanelState(
    compositions: [
      ViewportComposition(
        id: 'comp-1',
        title: 'Composition 1',
        nativeCompositionId: 1,
        width: 1920,
        height: 1080,
      ),
    ],
    activeCompositionId: 'comp-1',
    transform: ViewportTransformState(
      zoomMode: ViewportZoomMode.fit,
      manualScale: 1.0,
      pan: Offset.zero,
    ),
  );

  ViewportComposition get activeComposition => compositions.firstWhere(
    (composition) => composition.id == activeCompositionId,
  );

  ViewportPanelState copyWith({
    List<ViewportComposition>? compositions,
    String? activeCompositionId,
    ViewportTransformState? transform,
  }) {
    return ViewportPanelState(
      compositions: compositions ?? this.compositions,
      activeCompositionId: activeCompositionId ?? this.activeCompositionId,
      transform: transform ?? this.transform,
    );
  }
}
