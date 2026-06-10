part of 'timeline_panel_controller.dart';

// Extension methods on a Riverpod Notifier subclass are semantically the same
// as instance methods, but the analyzer still treats them as external and
// reports the protected/visibleForTesting members. The warnings are noise
// here; the extension can only be applied to TimelinePanelController.
// ignore_for_file: invalid_use_of_protected_member, invalid_use_of_visible_for_testing_member

extension TimelinePanelTransformActions on TimelinePanelController {
  // Called by right panel transform UI and track names panel. Keep provider facade stable.
  Future<void> setLayerProperties(
    EngineLayerSnapshot layer, {
    required TimelineLayerProperties properties,
  }) async {
    final compositionId = _activeCompositionIdForLayer(layer);
    if (compositionId == null || compositionId <= 0 || layer.id <= 0) {
      return;
    }
    if (layer.locked) {
      return;
    }
    final before = timelineLayerPropertiesFromLayer(layer);
    final after = _normalizeLayerProperties(properties);
    await _recordLayerPropertiesChange(layer, before: before, after: after);
  }

  // Called by right panel transform UI and viewport tool. Keep provider facade stable.
  Future<void> setTransformTarget(TimelineTransformTarget target) async {
    if (target == TimelineTransformTarget.cel &&
        !_canTargetActiveCelFromState()) {
      return;
    }
    if (state.transformTarget == target) {
      if (target == TimelineTransformTarget.cel) {
        await _syncActiveSourceInstanceTransform();
      }
      return;
    }
    state = state.copyWith(transformTarget: target, errorMessage: () => null);
    ref
        .read(viewportPanelControllerProvider.notifier)
        .setTransformTarget(_viewportTransformTarget(target));
    if (target == TimelineTransformTarget.cel) {
      if (_hasLoadedActiveCelTransformForState()) {
        return;
      }
      await _syncActiveSourceInstanceTransform();
    }
  }

  // Called by tool coordinator and editor hotkeys. Keep provider facade stable.
  Future<void> syncTransformToolTargetForActiveLayer() {
    final preferredTarget = _canTargetActiveCelFromState()
        ? TimelineTransformTarget.cel
        : TimelineTransformTarget.layer;
    return setTransformTarget(preferredTarget);
  }

  Future<void> _recordLayerPropertiesChange(
    EngineLayerSnapshot layer, {
    required TimelineLayerProperties before,
    required TimelineLayerProperties after,
    bool alreadyApplied = false,
  }) async {
    if (before == after) {
      return;
    }
    final command = ValueChangeHistoryCommand<TimelineLayerProperties>(
      label: 'Layer Transform',
      before: before,
      after: after,
      apply: (ref, value) => ref
          .read(timelinePanelControllerProvider.notifier)
          .applyLayerTransform(
            layer: layer,
            properties: value,
            recordHistory: false,
            refreshTimeline: true,
          ),
    );
    if (alreadyApplied) {
      ref.read(editorHistoryControllerProvider.notifier).recordApplied(command);
      return;
    }
    await ref.read(editorHistoryControllerProvider.notifier).perform(command);
  }

  Future<void> _recordActiveCelTransformChange({
    required int compositionId,
    required int layerId,
    required int drawingId,
    required TimelineCelTransform before,
    required TimelineCelTransform after,
    bool alreadyApplied = false,
  }) async {
    if (before == after) {
      return;
    }
    final command = ValueChangeHistoryCommand<TimelineCelTransform>(
      label: 'Cel Transform',
      before: before,
      after: after,
      apply: (ref, value) => ref
          .read(timelinePanelControllerProvider.notifier)
          .applyCelTransform(
            compositionId: compositionId,
            layerId: layerId,
            drawingId: drawingId,
            transform: value,
          ),
    );
    if (alreadyApplied) {
      ref.read(editorHistoryControllerProvider.notifier).recordApplied(command);
      return;
    }
    await ref.read(editorHistoryControllerProvider.notifier).perform(command);
  }

  // Called by viewport drag commit. Keep provider facade stable.
  Future<void> commitExternalLayerTransform({
    required int compositionId,
    required int layerId,
    required TimelineLayerProperties beforeProperties,
  }) async {
    if (compositionId <= 0 || layerId <= 0) {
      return;
    }
    if (state.activeCompositionId != compositionId) {
      return;
    }
    final matching = state.layers.where((layer) => layer.id == layerId);
    if (matching.isEmpty) {
      return;
    }
    final layer = matching.first;
    await _recordLayerPropertiesChange(
      layer,
      before: _normalizeLayerProperties(beforeProperties),
      after: timelineLayerPropertiesFromLayer(layer),
      alreadyApplied: true,
    );
  }

  // Called by viewport cel drag commit. Keep provider facade stable.
  Future<void> commitExternalCelTransform({
    required int compositionId,
    required int layerId,
    required int drawingId,
    required TimelineCelTransform beforeTransform,
  }) async {
    if (compositionId <= 0 || layerId <= 0 || drawingId <= 0) {
      return;
    }
    final afterTransform =
        state.activeCompositionId == compositionId &&
            state.activeLayerId == layerId &&
            state.activeCelDrawingId == drawingId
        ? state.activeCelTransform
        : null;
    if (afterTransform == null) {
      state = state.copyWith(
        errorMessage: () =>
            'Cel transform history sync failed: active cel state unavailable.',
      );
      return;
    }
    await _recordActiveCelTransformChange(
      compositionId: compositionId,
      layerId: layerId,
      drawingId: drawingId,
      before: _normalizeCelTransform(beforeTransform),
      after: _normalizeCelTransform(afterTransform),
      alreadyApplied: true,
    );
  }

  // Called by right panel transform UI via setCelTransform history apply. Keep provider facade stable.
  Future<void> applyCelTransform({
    required int compositionId,
    required int layerId,
    required int drawingId,
    required TimelineCelTransform transform,
  }) async {
    await _applyCelTransform(
      compositionId: compositionId,
      layerId: layerId,
      drawingId: drawingId,
      transform: transform,
      operation: 'cel transform command',
      refreshTimeline: true,
    );
  }

  // Called by right panel transform UI drag. Keep provider facade stable.
  Future<void> previewCelTransform({
    required int compositionId,
    required int layerId,
    required int drawingId,
    required TimelineCelTransform transform,
  }) async {
    await _applyCelTransform(
      compositionId: compositionId,
      layerId: layerId,
      drawingId: drawingId,
      transform: transform,
      operation: 'cel transform preview',
      refreshTimeline: false,
    );
  }

  // Called by right panel transform UI. Keep provider facade stable.
  Future<void> setCelTransform({
    required int compositionId,
    required int layerId,
    required int drawingId,
    required TimelineCelTransform transform,
  }) async {
    if (compositionId <= 0 || layerId <= 0 || drawingId <= 0) {
      return;
    }
    final before =
        state.activeCompositionId == compositionId &&
            state.activeLayerId == layerId &&
            state.activeCelDrawingId == drawingId
        ? state.activeCelTransform
        : null;
    if (before == null) {
      return;
    }
    final after = _normalizeCelTransform(transform);
    await _recordActiveCelTransformChange(
      compositionId: compositionId,
      layerId: layerId,
      drawingId: drawingId,
      before: _normalizeCelTransform(before),
      after: after,
    );
  }

  // Called by setLayerProperties history apply and viewport commit. Keep provider facade stable.
  Future<void> applyLayerTransform({
    required EngineLayerSnapshot layer,
    required TimelineLayerProperties properties,
    required bool recordHistory,
    required bool refreshTimeline,
  }) async {
    final compositionId = _activeCompositionIdForLayer(layer);
    if (compositionId == null || compositionId <= 0 || layer.id <= 0) {
      return;
    }
    if (layer.locked) {
      return;
    }
    final normalized = _normalizeLayerProperties(properties);
    try {
      await ref
          .read(engineServiceProvider.notifier)
          .setLayerProperties(
            compositionId: compositionId,
            layerId: layer.id,
            positionX: normalized.positionX,
            positionY: normalized.positionY,
            scaleX: normalized.scaleX,
            scaleY: normalized.scaleY,
            rotationDegrees: normalized.rotationDegrees,
            anchorX: normalized.anchorX,
            anchorY: normalized.anchorY,
            opacity: normalized.opacity,
          );
    } catch (error) {
      state = state.copyWith(
        loading: false,
        errorMessage: () =>
            'Layer transform ${recordHistory ? 'command' : 'preview'} failed: $error',
      );
      return;
    }
    if (recordHistory) {
      await _recordLayerPropertiesChange(
        layer,
        before: timelineLayerPropertiesFromLayer(layer),
        after: normalized,
        alreadyApplied: true,
      );
    }
    if (refreshTimeline) {
      await _refreshLayersAndTimelineAfter(
        'layer transform ${recordHistory ? 'command' : 'preview'}',
        compositionId,
      );
    }
  }

  // Called by track names panel. Keep provider facade stable.
  Future<void> resetActiveLayerProperties() async {
    final layerId = state.activeLayerId;
    if (layerId == 0) {
      return;
    }
    final activeLayer = state.layers.where((layer) => layer.id == layerId);
    if (activeLayer.isEmpty) {
      return;
    }
    final layer = activeLayer.first;
    await resetLayerProperties(layer);
  }

  // Called by track names panel. Keep provider facade stable.
  Future<void> resetLayerProperties(
    EngineLayerSnapshot layer, {
    TimelineLayerProperties? beforeProperties,
  }) async {
    final defaults = _defaultLayerProperties(layer);
    if (beforeProperties == null) {
      await setLayerProperties(layer, properties: defaults);
      return;
    }
    await _recordLayerPropertiesChange(
      layer,
      before: _normalizeLayerProperties(beforeProperties),
      after: _normalizeLayerProperties(defaults),
    );
  }

  // Called by track names panel frame range UI. Keep provider facade stable.
  Future<void> setActiveLayerFrameRange({
    required int startFrame,
    required int endFrameExclusive,
  }) async {
    final layerId = state.activeLayerId;
    final activeLayer = state.layers.where((layer) => layer.id == layerId);
    if (activeLayer.isEmpty) {
      return;
    }
    return setLayerFrameRange(
      activeLayer.first,
      startFrame: startFrame,
      endFrameExclusive: endFrameExclusive,
    );
  }

  // Called by track names panel. Keep provider facade stable.
  Future<void> setLayerFrameRange(
    EngineLayerSnapshot layer, {
    required int startFrame,
    required int endFrameExclusive,
  }) async {
    final compositionId = _activeCompositionIdForLayer(layer);
    if (compositionId == null || compositionId <= 0 || layer.id <= 0) {
      return;
    }
    if (!state.layers.any((entry) => entry.id == layer.id)) {
      return;
    }

    final rasterTimeline = layer.kind == EngineLayerKind.raster
        ? state.rasterLayerTimelinesByLayerId[layer.id]
        : null;
    final boundedRange = clampTimelineLayerFrameRange(
      startFrame: startFrame,
      endFrameExclusive: endFrameExclusive,
      durationFrames: state.durationFrames,
      exposures: rasterTimeline?.exposures ?? const [],
    );
    final boundedStart = boundedRange.startFrame;
    final boundedEnd = boundedRange.endFrameExclusive;
    if (layer.startFrame == boundedStart &&
        layer.endFrameExclusive == boundedEnd) {
      return;
    }
    await ref
        .read(editorHistoryControllerProvider.notifier)
        .perform(
          ValueChangeHistoryCommand<TimelineFrameRange>(
            label: 'Layer Range',
            before: TimelineFrameRange(
              startFrame: layer.startFrame,
              endFrameExclusive: layer.endFrameExclusive,
            ),
            after: TimelineFrameRange(
              startFrame: boundedStart,
              endFrameExclusive: boundedEnd,
            ),
            apply: (ref, value) => ref
                .read(timelinePanelControllerProvider.notifier)
                .applyLayerFrameRange(
                  layerId: layer.id,
                  startFrame: value.startFrame,
                  endFrameExclusive: value.endFrameExclusive,
                ),
          ),
        );
  }

  // Called by setLayerFrameRange history apply. Keep provider facade stable.
  Future<void> applyLayerFrameRange({
    required int layerId,
    required int startFrame,
    required int endFrameExclusive,
  }) async {
    final matching = state.layers.where((layer) => layer.id == layerId);
    if (matching.isEmpty) {
      return;
    }
    final layer = matching.first;
    final compositionId = _activeCompositionIdForLayer(layer);
    if (compositionId == null || compositionId <= 0 || layer.id <= 0) {
      return;
    }
    try {
      await ref
          .read(engineServiceProvider.notifier)
          .setLayerFrameRange(
            compositionId: compositionId,
            layerId: layer.id,
            startFrame: startFrame,
            endFrameExclusive: endFrameExclusive,
          );
      if (state.activeFrame < startFrame ||
          state.activeFrame >= endFrameExclusive) {
        await ref
            .read(engineServiceProvider.notifier)
            .setActiveFrame(
              compositionId: compositionId,
              frameIndex: state.activeFrame
                  .clamp(startFrame, endFrameExclusive - 1)
                  .toInt(),
            );
      }
    } catch (error) {
      state = state.copyWith(
        loading: false,
        errorMessage: () => 'Layer range command failed: $error',
      );
      return;
    }

    await _refreshLayersAndTimelineAfter('layer range command', compositionId);
  }

  TimelineCelTransform _timelineCelTransformFromEngineTransform(
    EngineTransformOverride transform,
  ) {
    return TimelineCelTransform(
      positionX: transform.positionX,
      positionY: transform.positionY,
      scaleX: transform.scaleX,
      scaleY: transform.scaleY,
      rotationDegrees: transform.rotationRadians * (180.0 / 3.141592653589793),
    );
  }

  TimelineLayerProperties _normalizeLayerProperties(
    TimelineLayerProperties properties,
  ) {
    return TimelineLayerProperties(
      anchorX: properties.anchorX,
      anchorY: properties.anchorY,
      positionX: properties.positionX,
      positionY: properties.positionY,
      scaleX: properties.scaleX,
      scaleY: properties.scaleY,
      rotationDegrees: properties.rotationDegrees,
      opacity: properties.opacity.clamp(0.0, 1.0).toDouble(),
    );
  }

  TimelineCelTransform _normalizeCelTransform(TimelineCelTransform transform) {
    return TimelineCelTransform(
      positionX: transform.positionX,
      positionY: transform.positionY,
      scaleX: transform.scaleX,
      scaleY: transform.scaleY,
      rotationDegrees: transform.rotationDegrees,
    );
  }

  TimelineLayerProperties _defaultLayerProperties(EngineLayerSnapshot layer) {
    final (anchorX, anchorY) = _defaultLayerAnchor(layer);
    return TimelineLayerProperties(
      anchorX: anchorX,
      anchorY: anchorY,
      positionX: 0,
      positionY: 0,
      scaleX: 1,
      scaleY: 1,
      rotationDegrees: 0,
      opacity: 1,
    );
  }

  bool _canTargetActiveCelFromState() {
    final compositionId = state.activeCompositionId;
    if (compositionId == null ||
        compositionId <= 0 ||
        state.activeLayerId <= 0) {
      return false;
    }
    final activeLayer = state.layers.where(
      (layer) => layer.id == state.activeLayerId,
    );
    if (activeLayer.isEmpty ||
        activeLayer.first.kind != EngineLayerKind.raster) {
      return false;
    }
    return _resolveActiveDrawingIdFromState() > 0;
  }

  bool _hasLoadedActiveCelTransformForState() {
    if (!_canTargetActiveCelFromState()) {
      return false;
    }
    return state.activeCelDrawingId == _resolveActiveDrawingIdFromState() &&
        state.activeCelTransform != null;
  }

  ViewportTransformTarget _viewportTransformTarget(
    TimelineTransformTarget target,
  ) {
    return switch (target) {
      TimelineTransformTarget.layer => ViewportTransformTarget.layer,
      TimelineTransformTarget.cel => ViewportTransformTarget.cel,
    };
  }

  Future<void> _applyCelTransform({
    required int compositionId,
    required int layerId,
    required int drawingId,
    required TimelineCelTransform transform,
    required String operation,
    required bool refreshTimeline,
  }) async {
    final normalized = _normalizeCelTransform(transform);
    try {
      await ref
          .read(engineServiceProvider.notifier)
          .setTransform(
            EngineTransformOverride(
              compositionId: compositionId,
              layerId: layerId,
              targetKind: EngineTransformTargetKind.sourceInstance,
              sourceInstanceId: drawingId,
              anchorX: 0,
              anchorY: 0,
              positionX: normalized.positionX,
              positionY: normalized.positionY,
              scaleX: normalized.scaleX,
              scaleY: normalized.scaleY,
              rotationRadians:
                  normalized.rotationDegrees * (3.141592653589793 / 180.0),
            ),
          );
    } catch (error) {
      state = state.copyWith(
        errorMessage: () => '${_capitalizeOperation(operation)} failed: $error',
      );
      return;
    }
    if (state.activeCompositionId == compositionId &&
        state.activeLayerId == layerId &&
        state.activeCelDrawingId == drawingId) {
      state = state.copyWith(
        activeCelTransform: () => normalized,
        errorMessage: () => null,
      );
    } else {
      state = state.copyWith(errorMessage: () => null);
    }
    if (refreshTimeline) {
      await _refreshLayersAndTimelineAfter(operation, compositionId);
    }
  }

  String _capitalizeOperation(String value) {
    if (value.isEmpty) {
      return value;
    }
    return '${value[0].toUpperCase()}${value.substring(1)}';
  }

  (double, double) _defaultLayerAnchor(EngineLayerSnapshot layer) {
    final snapshot = ref.read(engineServiceProvider).projectSnapshot;
    if (snapshot == null) {
      return (layer.anchorX, layer.anchorY);
    }
    if (layer.kind == EngineLayerKind.composition &&
        layer.sourceCompositionId > 0) {
      for (final composition in snapshot.compositions) {
        if (composition.id == layer.sourceCompositionId) {
          return (composition.width * 0.5, composition.height * 0.5);
        }
      }
    }
    for (final composition in snapshot.compositions) {
      if (composition.id == layer.compositionId) {
        return (composition.width * 0.5, composition.height * 0.5);
      }
    }
    return (layer.anchorX, layer.anchorY);
  }

  Future<void> _syncActiveSourceInstanceTransform() async {
    if (!_canTargetActiveCelFromState()) {
      state = state.copyWith(
        activeCelDrawingId: 0,
        activeCelTransform: () => null,
      );
      if (state.transformTarget == TimelineTransformTarget.cel) {
        state = state.copyWith(transformTarget: TimelineTransformTarget.layer);
        ref
            .read(viewportPanelControllerProvider.notifier)
            .setTransformTarget(ViewportTransformTarget.layer);
      }
      return;
    }
    final compositionId = state.activeCompositionId!;
    final drawingId = _resolveActiveDrawingIdFromState();
    state = state.copyWith(
      activeCelDrawingId: drawingId,
      activeCelTransform: () => state.activeCelDrawingId == drawingId
          ? state.activeCelTransform
          : null,
    );
    try {
      final transform = await ref
          .read(engineServiceProvider.notifier)
          .getTransform(
            compositionId: compositionId,
            layerId: state.activeLayerId,
            targetKind: EngineTransformTargetKind.sourceInstance,
            sourceInstanceId: drawingId,
          );
      if (state.activeCompositionId != compositionId ||
          state.activeLayerId <= 0 ||
          _resolveActiveDrawingIdFromState() != drawingId) {
        return;
      }
      state = state.copyWith(
        activeCelDrawingId: drawingId,
        activeCelTransform: () =>
            _timelineCelTransformFromEngineTransform(transform),
      );
    } catch (_) {
      state = state.copyWith(
        activeCelDrawingId: 0,
        activeCelTransform: () => null,
      );
    }
  }
}
