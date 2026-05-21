import 'dart:math' as math;
import 'dart:ui';

import 'package:animation_app/features/viewport/domain/viewport_panel_state.dart';
import 'package:animation_app/features/viewport/domain/viewport_transform.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';

part 'viewport_panel_controller.g.dart';

@Riverpod(keepAlive: true)
class ViewportPanelController extends _$ViewportPanelController {
  static const double minManualScale = 0.02;
  static const double maxManualScale = 8.0;
  static const double fitSnapFraction = 0.035;
  static const double actualSizeSnapFraction = 0.035;

  Size? _lastViewportSize;

  @override
  ViewportPanelState build() {
    final initial = ViewportPanelState.initial();
    final snapshot = ref.read(engineServiceProvider).projectSnapshot;
    if (snapshot == null || snapshot.compositions.isEmpty) {
      return initial;
    }
    final activeComposition = _activeCompositionFromSnapshot(snapshot);
    return initial.copyWith(
      activeCompositionId: activeComposition.id,
      activeCompositionTitle: activeComposition.name,
      compositionWidth: activeComposition.width,
      compositionHeight: activeComposition.height,
    );
  }

  void rememberViewportSize(Size size) {
    if (size.width <= 0 || size.height <= 0) {
      return;
    }
    _lastViewportSize = size;
  }

  void applyProjectSnapshot(EngineProjectSnapshot snapshot) {
    final activeComposition = _activeCompositionFromSnapshot(snapshot);
    final resetTransform =
        state.activeCompositionId != activeComposition.id ||
        state.compositionWidth != activeComposition.width ||
        state.compositionHeight != activeComposition.height;
    state = state.copyWith(
      activeCompositionId: activeComposition.id,
      activeCompositionTitle: activeComposition.name,
      compositionWidth: activeComposition.width,
      compositionHeight: activeComposition.height,
      transform: resetTransform ? ViewportTransformState.initial() : null,
    );
  }

  void panBy({required Offset delta, required Size viewportSize}) {
    if (delta == Offset.zero) {
      return;
    }
    final transform = state.transform;
    final compositionSize = Size(
      state.compositionWidth.toDouble(),
      state.compositionHeight.toDouble(),
    );
    final metrics = computeViewportDisplayMetrics(
      viewportSize: viewportSize,
      compositionSize: compositionSize,
      zoomMode: transform.zoomMode,
      manualScale: transform.manualScale,
      pan: transform.pan,
    );
    state = state.copyWith(
      transform: transform.copyWith(
        zoomMode: ViewportZoomMode.manual,
        manualScale: metrics.displayScale,
        pan: transform.pan + delta,
      ),
    );
  }

  void resetView() {
    final transform = state.transform;
    if (transform.zoomMode == ViewportZoomMode.fit &&
        transform.pan == Offset.zero &&
        transform.manualScale == 1.0) {
      return;
    }
    state = state.copyWith(transform: ViewportTransformState.initial());
  }

  void setActualSize() {
    final transform = state.transform;
    if (transform.zoomMode == ViewportZoomMode.manual &&
        transform.manualScale == 1.0 &&
        transform.pan == Offset.zero) {
      return;
    }
    state = state.copyWith(
      transform: transform.copyWith(
        zoomMode: ViewportZoomMode.manual,
        manualScale: 1.0,
        pan: Offset.zero,
      ),
    );
  }

  void zoomAtViewportCenter(double zoomFactor) {
    final viewportSize = _lastViewportSize;
    if (viewportSize == null) {
      return;
    }
    zoomAt(
      anchor: Offset(viewportSize.width * 0.5, viewportSize.height * 0.5),
      viewportSize: viewportSize,
      zoomFactor: zoomFactor,
    );
  }

  void zoomAt({
    required Offset anchor,
    required Size viewportSize,
    required double zoomFactor,
  }) {
    final compositionSize = Size(
      state.compositionWidth.toDouble(),
      state.compositionHeight.toDouble(),
    );
    final metrics = computeViewportDisplayMetrics(
      viewportSize: viewportSize,
      compositionSize: compositionSize,
      zoomMode: state.transform.zoomMode,
      manualScale: state.transform.manualScale,
      pan: state.transform.pan,
    );
    final currentScale = metrics.displayScale;
    if (currentScale <= 0 || zoomFactor <= 0) {
      return;
    }

    var nextScale = (currentScale * zoomFactor).clamp(
      minManualScale,
      maxManualScale,
    );
    if ((nextScale - currentScale).abs() < 0.0001) {
      return;
    }

    final fitDistance =
        ((nextScale - metrics.fitScale).abs() / metrics.fitScale).abs();
    if (fitDistance <= fitSnapFraction) {
      state = state.copyWith(
        transform: state.transform.copyWith(
          zoomMode: ViewportZoomMode.fit,
          manualScale: 1.0,
          pan: Offset.zero,
        ),
      );
      return;
    }

    if ((nextScale - 1.0).abs() <= actualSizeSnapFraction) {
      nextScale = 1.0;
    }

    final canvasPoint = mapViewportToCanvas(
      viewportPoint: anchor,
      compositionSize: compositionSize,
      canvasRect: metrics.canvasRect,
      requireInside: false,
      clampToBounds: false,
    );
    if (canvasPoint == null) {
      return;
    }

    final nextCenterLeft =
        (viewportSize.width - compositionSize.width * nextScale) * 0.5;
    final nextCenterTop =
        (viewportSize.height - compositionSize.height * nextScale) * 0.5;
    final nextPan = Offset(
      anchor.dx - nextCenterLeft - canvasPoint.dx * nextScale,
      anchor.dy - nextCenterTop - canvasPoint.dy * nextScale,
    );

    state = state.copyWith(
      transform: state.transform.copyWith(
        zoomMode: ViewportZoomMode.manual,
        manualScale: nextScale,
        pan: nextPan,
      ),
    );
  }

  double zoomFactorFromScrollDelta(double scrollDeltaDy) {
    return math.exp(-scrollDeltaDy * 0.0015);
  }
}

EngineCompositionSnapshot _activeCompositionFromSnapshot(
  EngineProjectSnapshot snapshot,
) {
  var activeComposition = snapshot.compositions.firstWhere(
    (composition) => composition.id == snapshot.activeCompositionId,
    orElse: () => snapshot.compositions.first,
  );
  if (activeComposition.id != snapshot.activeCompositionId) {
    activeComposition = snapshot.compositions.firstWhere(
      (composition) => composition.id == snapshot.defaultCompositionId,
      orElse: () => activeComposition,
    );
  }
  return activeComposition;
}
