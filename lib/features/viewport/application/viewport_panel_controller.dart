import 'dart:async';
import 'dart:math' as math;
import 'dart:ui';

import 'package:animation_app/features/viewport/domain/viewport_panel_state.dart';
import 'package:animation_app/features/viewport/domain/viewport_output_size.dart';
import 'package:animation_app/features/viewport/domain/viewport_transform_tool.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/engine/engine_viewport_sampling_mode.dart';
import 'package:flutter/foundation.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';

part 'viewport_panel_controller.g.dart';

@Riverpod(keepAlive: true)
class ViewportPanelController extends _$ViewportPanelController {
  Size? _lastViewportSize;
  ViewportOutputSize? _lastOutputSize;
  double _lastDevicePixelRatio = 1.0;
  EngineViewportCameraContext? _lastCameraContext;
  final Map<String, ViewportTransformToolState> _transformStateByProjectKey =
      <String, ViewportTransformToolState>{};
  String? _activeTransformProjectKey;
  EngineTransformOverlaySettings? _lastTransformOverlaySettings;

  @override
  ViewportPanelState build() {
    final initial = ViewportPanelState.initial();
    final engineState = ref.read(engineServiceProvider);
    final snapshot = engineState.projectSnapshot;
    if (snapshot == null || snapshot.compositions.isEmpty) {
      _activeTransformProjectKey = null;
      _lastTransformOverlaySettings = null;
      return initial;
    }
    final activeComposition = _activeCompositionFromSnapshot(snapshot);
    final transformState = _projectTransformStateFor(
      snapshot: snapshot,
      currentFilePath: engineState.currentFilePath,
      fallback: initial.transformTool,
    );
    return initial.copyWith(
      activeCompositionId: activeComposition.id,
      activeCompositionTitle: activeComposition.name,
      compositionWidth: activeComposition.width,
      compositionHeight: activeComposition.height,
      transformTool: transformState,
      cursorTransformActive: false,
      clearCursorHoverPreview: true,
    );
  }

  void rememberViewportSize(Size size) {
    if (size.width <= 0 || size.height <= 0) {
      return;
    }
    _lastViewportSize = size;
  }

  void rememberViewportMetrics({
    required Size viewportSize,
    required ViewportOutputSize outputSize,
    required double devicePixelRatio,
  }) {
    rememberViewportSize(viewportSize);
    _lastOutputSize = outputSize;
    _lastDevicePixelRatio = devicePixelRatio;
  }

  Future<void> syncViewportCameraContext() async {
    final viewportSize = _lastViewportSize;
    final outputSize = _lastOutputSize;
    if (viewportSize == null || outputSize == null) {
      return;
    }
    if (state.compositionWidth <= 0 || state.compositionHeight <= 0) {
      return;
    }

    final cameraContext = EngineViewportCameraContext(
      viewportWidth: viewportSize.width.round().clamp(1, 0x7fffffff).toInt(),
      viewportHeight: viewportSize.height.round().clamp(1, 0x7fffffff).toInt(),
      compositionWidth: state.compositionWidth,
      compositionHeight: state.compositionHeight,
      devicePixelRatio: _lastDevicePixelRatio,
    );
    final previous = _lastCameraContext;
    if (previous != null &&
        previous.viewportWidth == cameraContext.viewportWidth &&
        previous.viewportHeight == cameraContext.viewportHeight &&
        previous.compositionWidth == cameraContext.compositionWidth &&
        previous.compositionHeight == cameraContext.compositionHeight &&
        previous.devicePixelRatio == cameraContext.devicePixelRatio) {
      return;
    }

    try {
      await ref
          .read(engineServiceProvider.notifier)
          .setViewportCameraContext(cameraContext);
      _lastCameraContext = cameraContext;
    } catch (error, stackTrace) {
      FlutterError.reportError(
        FlutterErrorDetails(
          exception: error,
          stack: stackTrace,
          library: 'viewport',
          context: ErrorDescription('while syncing viewport camera context'),
        ),
      );
      _lastCameraContext = null;
    }
  }

  void applyProjectSnapshot(EngineProjectSnapshot snapshot) {
    final activeComposition = _activeCompositionFromSnapshot(snapshot);
    final resetContext =
        state.activeCompositionId != activeComposition.id ||
        state.compositionWidth != activeComposition.width ||
        state.compositionHeight != activeComposition.height;
    final transformState = _projectTransformStateFor(
      snapshot: snapshot,
      currentFilePath: ref.read(engineServiceProvider).currentFilePath,
      fallback: state.transformTool,
    );
    state = state.copyWith(
      activeCompositionId: activeComposition.id,
      activeCompositionTitle: activeComposition.name,
      compositionWidth: activeComposition.width,
      compositionHeight: activeComposition.height,
      transformTool: transformState,
      cursorTransformActive: false,
      clearCursorHoverPreview: true,
    );
    if (resetContext) {
      _lastCameraContext = null;
      _lastTransformOverlaySettings = null;
    }
  }

  void panBy({required Offset delta}) {
    final viewportSize = _lastViewportSize;
    final outputSize = _lastOutputSize;
    if (viewportSize == null || outputSize == null) {
      return;
    }
    if (viewportSize.width <= 0 ||
        viewportSize.height <= 0 ||
        (delta.dx == 0 && delta.dy == 0)) {
      return;
    }
    final outputDx = delta.dx * outputSize.width / viewportSize.width;
    final outputDy = delta.dy * outputSize.height / viewportSize.height;
    _dispatchCameraCommand(
      operation: 'pan viewport',
      action: () => ref
          .read(engineServiceProvider.notifier)
          .panViewportBy(outputDx: outputDx, outputDy: outputDy),
    );
  }

  void resetView() {
    _dispatchCameraCommand(
      operation: 'reset viewport camera',
      action: () =>
          ref.read(engineServiceProvider.notifier).resetViewportCamera(),
    );
  }

  void setActualSize() {
    _dispatchCameraCommand(
      operation: 'set viewport actual size',
      action: () =>
          ref.read(engineServiceProvider.notifier).setViewportActualSize(),
    );
  }

  void setSamplingMode(EngineViewportSamplingMode mode) {
    if (state.samplingMode == mode) {
      return;
    }
    state = state.copyWith(samplingMode: mode);
    _dispatchCameraCommand(
      operation: 'set viewport sampling mode',
      action: () => ref
          .read(engineServiceProvider.notifier)
          .setViewportSamplingMode(mode),
    );
  }

  Future<void> syncTransformOverlaySettings({
    required bool enabled,
    required int activeLayerId,
    required ViewportTransformToolState transformTool,
    bool force = false,
  }) async {
    if (!ref.read(engineServiceProvider).initialized) {
      return;
    }
    final celTarget = transformTool.target == ViewportTransformTarget.cel;
    final settings = EngineTransformOverlaySettings(
      enabled: enabled,
      mode: _toEngineTransformOverlayMode(transformTool.mode),
      activeCompositionId: state.activeCompositionId,
      activeLayerId: state.activeCompositionId > 0 ? activeLayerId : 0,
      targetKind: _toEngineTransformTargetKind(transformTool.target),
      space: celTarget
          ? EngineTransformOverlaySpace.local
          : _toEngineTransformOverlaySpace(transformTool.space),
      pivotCompensationEnabled: celTarget
          ? false
          : transformTool.pivotCompensationEnabled,
      snapEnabled: transformTool.snapEnabled,
      maintainAspectRatioEnabled: transformTool.maintainAspectRatioEnabled,
      translateSnap: transformTool.translateSnap,
      rotateSnapDegrees: transformTool.rotateSnapDegrees,
      scaleSnap: transformTool.scaleSnap,
    );
    if (!force && _lastTransformOverlaySettings == settings) {
      return;
    }
    try {
      await ref
          .read(engineServiceProvider.notifier)
          .setTransformOverlaySettings(settings);
      _lastTransformOverlaySettings = settings;
    } catch (error, stackTrace) {
      FlutterError.reportError(
        FlutterErrorDetails(
          exception: error,
          stack: stackTrace,
          library: 'viewport',
          context: ErrorDescription('while syncing transform overlay settings'),
        ),
      );
      _lastTransformOverlaySettings = null;
    }
  }

  void setTransformMode(ViewportTransformMode mode) {
    if (state.transformTool.mode == mode) {
      return;
    }
    _setTransformToolState(state.transformTool.copyWith(mode: mode));
  }

  void cycleTransformMode() {
    final modes = ViewportTransformMode.values;
    final currentIndex = modes.indexOf(state.transformTool.mode);
    final nextIndex = currentIndex < 0 ? 0 : (currentIndex + 1) % modes.length;
    setTransformMode(modes[nextIndex]);
  }

  void setTransformSpace(ViewportTransformSpace space) {
    if (state.transformTool.space == space) {
      return;
    }
    _setTransformToolState(state.transformTool.copyWith(space: space));
  }

  void setTransformTarget(ViewportTransformTarget target) {
    if (state.transformTool.target == target) {
      return;
    }
    _setTransformToolState(state.transformTool.copyWith(target: target));
  }

  void setCursorTransformActive(bool active) {
    if (state.cursorTransformActive == active) {
      return;
    }
    state = state.copyWith(cursorTransformActive: active);
  }

  void setCursorHoverPreview(ViewportCursorTransformPreview? preview) {
    if (state.cursorHoverPreview == preview) {
      return;
    }
    state = state.copyWith(cursorHoverPreview: preview);
  }

  void clearCursorTransformSession() {
    if (!state.cursorTransformActive && state.cursorHoverPreview == null) {
      return;
    }
    state = state.copyWith(
      cursorTransformActive: false,
      clearCursorHoverPreview: true,
    );
  }

  void toggleTransformPivotCompensation() {
    _setTransformToolState(
      state.transformTool.copyWith(
        pivotCompensationEnabled: !state.transformTool.pivotCompensationEnabled,
      ),
    );
  }

  void toggleTransformSnapEnabled() {
    _setTransformToolState(
      state.transformTool.copyWith(
        snapEnabled: !state.transformTool.snapEnabled,
      ),
    );
  }

  void toggleTransformMaintainAspectRatio() {
    _setTransformToolState(
      state.transformTool.copyWith(
        maintainAspectRatioEnabled:
            !state.transformTool.maintainAspectRatioEnabled,
      ),
    );
  }

  void zoomAtViewportCenter(double zoomFactor) {
    final outputSize = _lastOutputSize;
    if (outputSize == null) {
      return;
    }
    zoomAtOutput(
      anchorOutput: Offset(outputSize.width * 0.5, outputSize.height * 0.5),
      zoomFactor: zoomFactor,
    );
  }

  void zoomAt({required Offset anchorLogical, required double zoomFactor}) {
    final viewportSize = _lastViewportSize;
    final outputSize = _lastOutputSize;
    if (viewportSize == null || outputSize == null) {
      return;
    }
    if (viewportSize.width <= 0 || viewportSize.height <= 0) {
      return;
    }
    final anchorOutput = Offset(
      anchorLogical.dx * outputSize.width / viewportSize.width,
      anchorLogical.dy * outputSize.height / viewportSize.height,
    );
    zoomAtOutput(anchorOutput: anchorOutput, zoomFactor: zoomFactor);
  }

  void zoomAtOutput({
    required Offset anchorOutput,
    required double zoomFactor,
  }) {
    _dispatchCameraCommand(
      operation: 'zoom viewport',
      action: () => ref
          .read(engineServiceProvider.notifier)
          .zoomViewportAt(
            anchorOutputX: anchorOutput.dx,
            anchorOutputY: anchorOutput.dy,
            zoomFactor: zoomFactor,
          ),
    );
  }

  double zoomFactorFromScrollDelta(double scrollDeltaDy) {
    return math.exp(-scrollDeltaDy * 0.0015);
  }

  void _setTransformToolState(ViewportTransformToolState next) {
    if (state.transformTool == next) {
      return;
    }
    state = state.copyWith(transformTool: next);
    final projectKey = _activeTransformProjectKey;
    if (projectKey != null && projectKey.isNotEmpty) {
      _transformStateByProjectKey[projectKey] = next;
    }
  }

  ViewportTransformToolState _projectTransformStateFor({
    required EngineProjectSnapshot snapshot,
    required String? currentFilePath,
    required ViewportTransformToolState fallback,
  }) {
    final key = _transformProjectKey(
      snapshot: snapshot,
      currentFilePath: currentFilePath,
    );
    _activeTransformProjectKey = key;
    return _transformStateByProjectKey.putIfAbsent(key, () => fallback);
  }

  String _transformProjectKey({
    required EngineProjectSnapshot snapshot,
    required String? currentFilePath,
  }) {
    final normalizedPath = currentFilePath?.trim();
    if (normalizedPath != null && normalizedPath.isNotEmpty) {
      return 'file:$normalizedPath';
    }
    return 'unsaved:${snapshot.defaultCompositionId}';
  }

  void _dispatchCameraCommand({
    required String operation,
    required Future<void> Function() action,
  }) {
    unawaited(
      action().catchError((Object error, StackTrace stackTrace) {
        FlutterError.reportError(
          FlutterErrorDetails(
            exception: error,
            stack: stackTrace,
            library: 'viewport',
            context: ErrorDescription('while trying to $operation'),
          ),
        );
      }),
    );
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

EngineTransformOverlayMode _toEngineTransformOverlayMode(
  ViewportTransformMode mode,
) {
  return switch (mode) {
    ViewportTransformMode.rect => EngineTransformOverlayMode.rect,
    ViewportTransformMode.translate => EngineTransformOverlayMode.translate,
    ViewportTransformMode.rotate => EngineTransformOverlayMode.rotate,
    ViewportTransformMode.scale => EngineTransformOverlayMode.scale,
  };
}

EngineTransformOverlaySpace _toEngineTransformOverlaySpace(
  ViewportTransformSpace space,
) {
  return switch (space) {
    ViewportTransformSpace.local => EngineTransformOverlaySpace.local,
    ViewportTransformSpace.world => EngineTransformOverlaySpace.world,
  };
}

EngineTransformTargetKind _toEngineTransformTargetKind(
  ViewportTransformTarget target,
) {
  return switch (target) {
    ViewportTransformTarget.layer => EngineTransformTargetKind.layer,
    ViewportTransformTarget.cel => EngineTransformTargetKind.sourceInstance,
  };
}
