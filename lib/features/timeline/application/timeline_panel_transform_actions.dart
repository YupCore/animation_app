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
    if (isLayerEditLocked(layer) || !timelineLayerSupportsTransform(layer)) {
      return;
    }
    final before = timelineLayerPropertiesFromLayer(layer);
    final after = normalizeTimelineLayerProperties(properties);
    await _recordLayerPropertiesChange(layer, before: before, after: after);
  }

  // Called by right panel transform UI and viewport tool. Keep provider facade stable.
  Future<void> setTransformTarget(TimelineTransformTarget target) async {
    if (target == TimelineTransformTarget.cel &&
        !timelineActiveArtworkTransformAvailable(
          state,
          state.activeCompositionId ?? 0,
        )) {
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
        .setTransformTarget(viewportTransformTargetForTimelineTarget(target));
    if (target == TimelineTransformTarget.cel) {
      if (_hasLoadedActiveCelTransformForState()) {
        return;
      }
      await _syncActiveSourceInstanceTransform();
    }
  }

  // Called by tool coordinator and editor hotkeys. Keep provider facade stable.
  Future<void> syncTransformToolTargetForActiveLayer() {
    final activeLayer = timelineActiveLayerForComposition(
      state,
      state.activeCompositionId ?? 0,
    );
    if (activeLayer != null && !timelineLayerSupportsTransform(activeLayer)) {
      return Future.value();
    }
    final preferredTarget =
        timelineActiveArtworkTransformAvailable(
          state,
          state.activeCompositionId ?? 0,
        )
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
    if (!timelineLayerSupportsTransform(layer)) {
      return;
    }
    await _recordLayerPropertiesChange(
      layer,
      before: normalizeTimelineLayerProperties(beforeProperties),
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
      before: beforeTransform,
      after: afterTransform,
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
    final after = transform;
    await _recordActiveCelTransformChange(
      compositionId: compositionId,
      layerId: layerId,
      drawingId: drawingId,
      before: before,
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
    if (isLayerEditLocked(layer) || !timelineLayerSupportsTransform(layer)) {
      return;
    }
    final normalized = normalizeTimelineLayerProperties(properties);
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
    if (!timelineLayerSupportsTransform(layer)) {
      return;
    }
    final defaults = TimelineLayerProperties.identityForLayer(
      layer,
      projectSnapshot: ref.read(engineServiceProvider).projectSnapshot,
    );
    if (beforeProperties == null) {
      await setLayerProperties(layer, properties: defaults);
      return;
    }
    await _recordLayerPropertiesChange(
      layer,
      before: normalizeTimelineLayerProperties(beforeProperties),
      after: normalizeTimelineLayerProperties(defaults),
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
    if (isLayerEditLocked(layer)) {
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
      maxLayerDurationFrames: timelineLayerMaxDurationFrames(layer),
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
    if (isLayerEditLocked(layer)) {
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

  bool _hasLoadedActiveCelTransformForState() {
    if (!timelineActiveArtworkTransformAvailable(
      state,
      state.activeCompositionId ?? 0,
    )) {
      return false;
    }
    return state.activeCelDrawingId == timelineActiveDrawingId(state) &&
        state.activeCelTransform != null;
  }

  Future<void> _applyCelTransform({
    required int compositionId,
    required int layerId,
    required int drawingId,
    required TimelineCelTransform transform,
    required String operation,
    required bool refreshTimeline,
  }) async {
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
              positionX: transform.positionX,
              positionY: transform.positionY,
              scaleX: transform.scaleX,
              scaleY: transform.scaleY,
              rotationRadians:
                  transform.rotationDegrees * (3.141592653589793 / 180.0),
            ),
          );
    } catch (error) {
      state = state.copyWith(
        errorMessage: () => '${_capitalize(operation)} failed: $error',
      );
      return;
    }
    if (state.activeCompositionId == compositionId &&
        state.activeLayerId == layerId &&
        state.activeCelDrawingId == drawingId) {
      state = state.copyWith(
        activeCelTransform: () => transform,
        errorMessage: () => null,
      );
    } else {
      state = state.copyWith(errorMessage: () => null);
    }
    if (refreshTimeline) {
      await _refreshLayersAndTimelineAfter(operation, compositionId);
    }
  }

  Future<void> _syncActiveSourceInstanceTransform() async {
    if (!timelineActiveArtworkTransformAvailable(
      state,
      state.activeCompositionId ?? 0,
    )) {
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
    final drawingId = timelineActiveDrawingId(state);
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
          timelineActiveDrawingId(state) != drawingId) {
        return;
      }
      state = state.copyWith(
        activeCelDrawingId: drawingId,
        activeCelTransform: () =>
            timelineCelTransformFromEngineTransform(transform),
      );
    } catch (_) {
      state = state.copyWith(
        activeCelDrawingId: 0,
        activeCelTransform: () => null,
      );
    }
  }

  String _capitalize(String value) {
    if (value.isEmpty) {
      return value;
    }
    return '${value[0].toUpperCase()}${value.substring(1)}';
  }
}
