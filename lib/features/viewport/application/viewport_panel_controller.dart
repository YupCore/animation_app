import 'dart:math' as math;
import 'dart:ui';

import 'package:animation_app/features/viewport/domain/viewport_panel_state.dart';
import 'package:animation_app/features/viewport/domain/viewport_transform.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/engine/engine_project_settings.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';

part 'viewport_panel_controller.g.dart';

@Riverpod(keepAlive: true)
class ViewportPanelController extends _$ViewportPanelController {
  static const double minManualScale = 0.02;
  static const double maxManualScale = 8.0;
  static const double fitSnapFraction = 0.035;
  static const double actualSizeSnapFraction = 0.035;

  @override
  ViewportPanelState build() => ViewportPanelState.initial();

  void setActiveComposition(String compositionId) {
    if (state.activeCompositionId == compositionId) {
      return;
    }
    if (!state.compositions.any(
      (composition) => composition.id == compositionId,
    )) {
      return;
    }
    final next = state.copyWith(activeCompositionId: compositionId);
    if (identical(next, state)) {
      return;
    }
    state = next;
  }

  void addComposition(String title) {
    final trimmedTitle = title.trim();
    if (trimmedTitle.isEmpty) {
      return;
    }
    final nextIndex = state.compositions.length + 1;
    final nextId = 'comp-$nextIndex';
    final nextCompositions = [
      ...state.compositions,
      ViewportComposition(
        id: nextId,
        title: trimmedTitle,
        nativeCompositionId: nextIndex,
        width: 1920,
        height: 1080,
      ),
    ];
    state = state.copyWith(
      compositions: nextCompositions,
      activeCompositionId: nextId,
    );
  }

  void applyProjectSettings(EngineProjectSettings settings) {
    final active = state.activeComposition;
    if (active.width == settings.width &&
        active.height == settings.height &&
        state.compositions.length == 1 &&
        state.activeCompositionId == active.id) {
      return;
    }
    state = state.copyWith(
      compositions: [
        ViewportComposition(
          id: active.id,
          title: active.title,
          nativeCompositionId: active.nativeCompositionId,
          width: settings.width,
          height: settings.height,
        ),
      ],
      activeCompositionId: active.id,
      transform: ViewportTransformState.initial(),
    );
  }

  void applyProjectSnapshot(EngineProjectSnapshot snapshot) {
    final nextCompositions = [
      for (final composition in snapshot.compositions)
        ViewportComposition(
          id: 'comp-${composition.id}',
          title: composition.name,
          nativeCompositionId: composition.id,
          width: composition.width,
          height: composition.height,
        ),
    ];
    if (nextCompositions.isEmpty) {
      return;
    }
    final nextActiveId = 'comp-${snapshot.activeCompositionId}';
    state = state.copyWith(
      compositions: nextCompositions,
      activeCompositionId:
          nextCompositions.any((composition) => composition.id == nextActiveId)
          ? nextActiveId
          : 'comp-${snapshot.defaultCompositionId}',
      transform: ViewportTransformState.initial(),
    );
  }

  void panBy({required Offset delta, required Size viewportSize}) {
    if (delta == Offset.zero) {
      return;
    }
    final transform = state.transform;
    final activeComposition = state.activeComposition;
    final compositionSize = Size(
      activeComposition.width.toDouble(),
      activeComposition.height.toDouble(),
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

  void zoomAt({
    required Offset anchor,
    required Size viewportSize,
    required double zoomFactor,
  }) {
    final activeComposition = state.activeComposition;
    final compositionSize = Size(
      activeComposition.width.toDouble(),
      activeComposition.height.toDouble(),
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
