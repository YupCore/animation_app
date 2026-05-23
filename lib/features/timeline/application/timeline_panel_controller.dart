import 'dart:async';

import 'package:animation_app/features/editor_shell/application/editor_preferences_controller.dart';
import 'package:animation_app/features/editor_shell/domain/editor_preferences_models.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_range_editing.dart';
import 'package:animation_app/features/timeline/domain/timeline_zoom_geometry.dart';
import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';

part 'timeline_panel_controller.g.dart';

@Riverpod(keepAlive: true)
class TimelinePanelController extends _$TimelinePanelController {
  Timer? _playbackTimer;
  bool _playbackTickInFlight = false;
  int _activeFrameCommitGeneration = 0;

  @override
  TimelinePanelState build() {
    ref.onDispose(_stopPlaybackTimer);
    return TimelinePanelState.initial();
  }

  Future<void> refreshActiveCompositionLayers() async {
    final engineState = ref.read(engineServiceProvider);
    if (!engineState.initialized || !engineState.projectReady) {
      clearLayers();
      return;
    }

    final compositionId = ref
        .read(viewportPanelControllerProvider)
        .activeCompositionId;
    if (compositionId <= 0) {
      clearLayers();
      return;
    }

    final keepCurrentRows =
        state.activeCompositionId == compositionId &&
        state.layers.every((layer) => layer.compositionId == compositionId);
    state = state.copyWith(
      activeCompositionId: () => compositionId,
      activeLayerId: keepCurrentRows ? state.activeLayerId : 0,
      selectedLayerIds: keepCurrentRows ? state.selectedLayerIds : const {},
      layers: keepCurrentRows ? state.layers : const <EngineLayerSnapshot>[],
      rasterLayerTimelinesByLayerId: keepCurrentRows
          ? state.rasterLayerTimelinesByLayerId
          : const <int, EngineRasterLayerTimelineSnapshot>{},
      inlineRenameLayerId: keepCurrentRows ? state.inlineRenameLayerId : 0,
      inlineRenameRequestId: keepCurrentRows ? state.inlineRenameRequestId : 0,
      activeFrame: keepCurrentRows ? state.activeFrame : 0,
      playbackActive: keepCurrentRows ? state.playbackActive : false,
      loading: true,
    );
    if (!keepCurrentRows) {
      _stopPlaybackTimer();
    }
    try {
      await _refreshLayersAndTimeline(
        compositionId,
        staleCompositionGuard: true,
      );
    } catch (error) {
      state = state.copyWith(
        loading: false,
        errorMessage: () => 'Timeline refresh failed: $error',
      );
    }
  }

  void applyActiveCompositionLayers(
    EngineCompositionLayerList layerList, {
    EngineCompositionTimelineSnapshot? timeline,
  }) {
    final sameComposition =
        state.activeCompositionId == layerList.compositionId;
    final keepInlineRename =
        sameComposition &&
        state.inlineRenameLayerId != 0 &&
        layerList.layers.any((layer) => layer.id == state.inlineRenameLayerId);
    final availableLayerIds = {for (final layer in layerList.layers) layer.id};
    final activeLayerId = timeline?.activeLayerId ?? layerList.activeLayerId;
    final retainedSelection = sameComposition
        ? {
            for (final layerId in state.selectedLayerIds)
              if (availableLayerIds.contains(layerId)) layerId,
          }
        : <int>{};
    final selectedLayerIds =
        activeLayerId != 0 && availableLayerIds.contains(activeLayerId)
        ? (retainedSelection.contains(activeLayerId)
              ? retainedSelection
              : {activeLayerId})
        : <int>{};
    final durationFrames =
        timeline?.durationFrames ??
        _durationFramesFromLayers(layerList.layers, state.durationFrames);
    state = state.copyWith(
      activeCompositionId: () => layerList.compositionId,
      activeLayerId: activeLayerId,
      selectedLayerIds: selectedLayerIds,
      durationFrames: durationFrames,
      activeFrame: _clampFrame(
        timeline?.activeFrame ?? (sameComposition ? state.activeFrame : 0),
        durationFrames,
      ),
      activeFrameCommitInFlight: false,
      fpsNumerator: timeline?.fpsNumerator ?? state.fpsNumerator,
      fpsDenominator: timeline?.fpsDenominator ?? state.fpsDenominator,
      onionSkin: timeline?.onionSkin ?? state.onionSkin,
      layers: layerList.layers,
      rasterLayerTimelinesByLayerId:
          timeline?.rasterLayersByLayerId ??
          state.rasterLayerTimelinesByLayerId,
      inlineRenameLayerId: keepInlineRename ? state.inlineRenameLayerId : 0,
      inlineRenameRequestId: keepInlineRename ? state.inlineRenameRequestId : 0,
      playbackActive: sameComposition ? state.playbackActive : false,
      loading: false,
      errorMessage: () => null,
    );
    if (state.playbackActive) {
      _startPlaybackTimer();
    } else {
      _stopPlaybackTimer();
    }
  }

  Future<void> createRasterLayerAndEditName() async {
    final engineState = ref.read(engineServiceProvider);
    if (!engineState.initialized || !engineState.projectReady) {
      return;
    }
    final compositionId = ref
        .read(viewportPanelControllerProvider)
        .activeCompositionId;
    if (compositionId <= 0) {
      return;
    }

    state = state.copyWith(loading: true);
    late final int layerId;
    try {
      layerId = await ref
          .read(engineServiceProvider.notifier)
          .createRasterLayer(
            compositionId: compositionId,
            labelSlot: _defaultLabelSlot('paint'),
          );
      await ref
          .read(engineServiceProvider.notifier)
          .setActiveLayer(compositionId: compositionId, layerId: layerId);
    } catch (error) {
      state = state.copyWith(
        loading: false,
        errorMessage: () => 'Create raster layer failed: $error',
      );
      return;
    }

    final refreshed = await _refreshLayersAndTimelineAfter(
      'create raster layer',
      compositionId,
    );
    if (!refreshed) {
      return;
    }
    if (state.activeCompositionId == compositionId &&
        state.layers.any((layer) => layer.id == layerId)) {
      state = state.copyWith(
        activeLayerId: layerId,
        inlineRenameLayerId: layerId,
        inlineRenameRequestId: state.inlineRenameRequestId + 1,
        errorMessage: () => null,
      );
    }
  }

  bool canCreateCompositionLayerFromMedia(int sourceCompositionId) {
    final engineState = ref.read(engineServiceProvider);
    if (!engineState.initialized || !engineState.projectReady) {
      return false;
    }
    final snapshot = engineState.projectSnapshot;
    if (snapshot == null ||
        sourceCompositionId <= 0 ||
        sourceCompositionId == snapshot.defaultCompositionId ||
        !snapshot.compositions.any(
          (composition) => composition.id == sourceCompositionId,
        )) {
      return false;
    }
    final activeCompositionId = ref
        .read(viewportPanelControllerProvider)
        .activeCompositionId;
    return activeCompositionId > 0 &&
        sourceCompositionId != activeCompositionId;
  }

  Future<void> createCompositionLayerFromMedia(int sourceCompositionId) async {
    if (!canCreateCompositionLayerFromMedia(sourceCompositionId)) {
      return;
    }
    final compositionId = ref
        .read(viewportPanelControllerProvider)
        .activeCompositionId;

    state = state.copyWith(loading: true);
    late final int layerId;
    try {
      layerId = await ref
          .read(engineServiceProvider.notifier)
          .createCompositionLayer(
            compositionId: compositionId,
            sourceCompositionId: sourceCompositionId,
            labelSlot: _defaultLabelSlot('composition'),
          );
      await ref
          .read(engineServiceProvider.notifier)
          .setActiveLayer(compositionId: compositionId, layerId: layerId);
    } catch (error) {
      state = state.copyWith(
        loading: false,
        errorMessage: () => 'Create composition layer failed: $error',
      );
      return;
    }

    final refreshed = await _refreshLayersAndTimelineAfter(
      'create composition layer',
      compositionId,
    );
    if (!refreshed) {
      return;
    }
    if (state.activeCompositionId == compositionId &&
        state.layers.any((layer) => layer.id == layerId)) {
      state = state.copyWith(activeLayerId: layerId, errorMessage: () => null);
    }
  }

  Future<void> renameLayer({
    required int compositionId,
    required int layerId,
    required String name,
  }) async {
    final trimmed = name.trim();
    if (trimmed.isEmpty) {
      return;
    }
    final existing = state.layers.where((layer) => layer.id == layerId);
    if (existing.isNotEmpty && existing.first.name == trimmed) {
      return;
    }
    try {
      await ref
          .read(engineServiceProvider.notifier)
          .renameLayer(
            compositionId: compositionId,
            layerId: layerId,
            name: trimmed,
          );
    } catch (error) {
      state = state.copyWith(
        loading: false,
        errorMessage: () => 'Rename layer failed: $error',
      );
      return;
    }
    await _refreshLayersAndTimelineAfter('rename layer', compositionId);
  }

  Future<void> setLayerLabelSlot({
    required EngineLayerSnapshot layer,
    required int labelSlot,
  }) async {
    final compositionId = _activeCompositionIdForLayer(layer);
    if (compositionId == null) {
      return;
    }
    final targetLayerIds = state.selectedLayerIds.contains(layer.id)
        ? state.selectedLayerIds
        : {layer.id};
    try {
      for (final layerId in targetLayerIds) {
        await ref
            .read(engineServiceProvider.notifier)
            .setLayerLabelSlot(
              compositionId: compositionId,
              layerId: layerId,
              labelSlot: labelSlot,
            );
      }
    } catch (error) {
      state = state.copyWith(
        loading: false,
        errorMessage: () => 'Set layer label failed: $error',
      );
      return;
    }
    await _refreshLayersAndTimelineAfter('set layer label', compositionId);
  }

  Future<void> deleteLayer(EngineLayerSnapshot layer) async {
    final compositionId = state.activeCompositionId;
    if (compositionId == null) {
      return;
    }
    try {
      await ref
          .read(engineServiceProvider.notifier)
          .deleteLayer(compositionId: compositionId, layerId: layer.id);
    } catch (error) {
      state = state.copyWith(
        loading: false,
        errorMessage: () => 'Delete layer failed: $error',
      );
      return;
    }
    await _refreshLayersAndTimelineAfter('delete layer', compositionId);
  }

  Future<void> deleteActiveLayer() async {
    final layerId = state.activeLayerId;
    if (layerId == 0) {
      return;
    }
    for (final layer in state.layers) {
      if (layer.id == layerId) {
        await deleteLayer(layer);
        return;
      }
    }
  }

  Future<void> clearActiveLayer() async {
    final compositionId = state.activeCompositionId;
    if (compositionId == null ||
        compositionId <= 0 ||
        state.activeLayerId == 0) {
      return;
    }
    try {
      await ref
          .read(engineServiceProvider.notifier)
          .setActiveLayer(compositionId: compositionId, layerId: 0);
      if (state.activeCompositionId == compositionId) {
        state = state.copyWith(
          activeLayerId: 0,
          selectedLayerIds: const {},
          errorMessage: () => null,
        );
      }
    } catch (error) {
      state = state.copyWith(errorMessage: () => 'Clear layer failed: $error');
    }
  }

  Future<void> moveActiveLayerVisual(int delta) async {
    if (delta == 0 || state.activeLayerId == 0 || state.layers.length < 2) {
      return;
    }
    final oldIndex = state.layers.indexWhere(
      (layer) => layer.id == state.activeLayerId,
    );
    if (oldIndex < 0) {
      return;
    }
    final targetIndex = delta < 0 ? oldIndex + 2 : oldIndex - 1;
    await moveLayerToIndex(
      layerId: state.activeLayerId,
      targetIndex: targetIndex,
    );
  }

  Future<void> moveLayerToIndex({
    required int layerId,
    required int targetIndex,
  }) async {
    final layers = state.layers;
    final oldIndex = layers.indexWhere((layer) => layer.id == layerId);
    if (oldIndex < 0 || layers.length < 2) {
      return;
    }

    final boundedTargetIndex = targetIndex.clamp(0, layers.length);
    if (boundedTargetIndex == oldIndex || boundedTargetIndex == oldIndex + 1) {
      return;
    }

    final movingLayer = layers[oldIndex];
    final compositionId = _activeCompositionIdForLayer(movingLayer);
    if (compositionId == null) {
      return;
    }
    final remaining = [
      for (final layer in layers)
        if (layer.id != layerId) layer,
    ];
    final insertionIndex = boundedTargetIndex > oldIndex
        ? boundedTargetIndex - 1
        : boundedTargetIndex;
    final beforeLayerId = insertionIndex >= remaining.length
        ? 0
        : remaining[insertionIndex].id;

    try {
      await ref
          .read(engineServiceProvider.notifier)
          .moveLayer(
            compositionId: compositionId,
            layerId: layerId,
            beforeLayerId: beforeLayerId,
          );
    } catch (error) {
      state = state.copyWith(
        loading: false,
        errorMessage: () => 'Move layer failed: $error',
      );
      return;
    }
    await _refreshLayersAndTimelineAfter('move layer', compositionId);
  }

  void consumeInlineRenameRequest({
    required int layerId,
    required int requestId,
  }) {
    if (state.inlineRenameLayerId != layerId ||
        state.inlineRenameRequestId != requestId) {
      return;
    }
    state = state.copyWith(inlineRenameLayerId: 0, inlineRenameRequestId: 0);
  }

  Future<void> selectLayer(EngineLayerSnapshot layer) async {
    final compositionId = _activeCompositionIdForLayer(layer);
    if (compositionId == null) {
      return;
    }
    try {
      await ref
          .read(engineServiceProvider.notifier)
          .setActiveLayer(compositionId: compositionId, layerId: layer.id);
      if (state.activeCompositionId == compositionId &&
          state.layers.any((entry) => entry.id == layer.id)) {
        state = state.copyWith(
          activeLayerId: layer.id,
          selectedLayerIds: {layer.id},
          errorMessage: () => null,
        );
      }
    } catch (error) {
      state = state.copyWith(errorMessage: () => 'Select layer failed: $error');
    }
  }

  Future<void> toggleLayerMultiSelection(EngineLayerSnapshot layer) async {
    final compositionId = _activeCompositionIdForLayer(layer);
    if (compositionId == null) {
      return;
    }
    final selectedLayerIds = Set<int>.of(state.selectedLayerIds);
    if (!selectedLayerIds.remove(layer.id)) {
      selectedLayerIds.add(layer.id);
    }
    final nextActiveLayerId = selectedLayerIds.contains(layer.id)
        ? layer.id
        : selectedLayerIds.contains(state.activeLayerId)
        ? state.activeLayerId
        : (selectedLayerIds.isEmpty ? 0 : selectedLayerIds.first);
    if (state.activeCompositionId == compositionId) {
      state = state.copyWith(
        activeLayerId: nextActiveLayerId,
        selectedLayerIds: selectedLayerIds,
        errorMessage: () => null,
      );
    }
    try {
      await ref
          .read(engineServiceProvider.notifier)
          .setActiveLayer(
            compositionId: compositionId,
            layerId: nextActiveLayerId,
          );
      if (state.activeCompositionId == compositionId &&
          state.layers.any((entry) => entry.id == nextActiveLayerId)) {
        state = state.copyWith(
          activeLayerId: nextActiveLayerId,
          selectedLayerIds: selectedLayerIds,
          errorMessage: () => null,
        );
      }
    } catch (error) {
      if (state.activeCompositionId == compositionId &&
          state.layers.any((entry) => entry.id == layer.id)) {
        state = state.copyWith(
          errorMessage: () => 'Select layer failed: $error',
        );
      }
    }
  }

  Future<void> selectLayerRangeTo(EngineLayerSnapshot layer) async {
    final compositionId = _activeCompositionIdForLayer(layer);
    if (compositionId == null) {
      return;
    }
    final targetIndex = state.layers.indexWhere(
      (entry) => entry.id == layer.id,
    );
    final anchorIndex = state.layers.indexWhere(
      (entry) => entry.id == state.activeLayerId,
    );
    if (targetIndex < 0 || anchorIndex < 0) {
      await selectLayer(layer);
      return;
    }

    final startIndex = anchorIndex < targetIndex ? anchorIndex : targetIndex;
    final endIndex = anchorIndex < targetIndex ? targetIndex : anchorIndex;
    final selectedLayerIds = {
      for (var index = startIndex; index <= endIndex; index += 1)
        state.layers[index].id,
    };
    if (state.activeCompositionId == compositionId) {
      state = state.copyWith(
        activeLayerId: layer.id,
        selectedLayerIds: selectedLayerIds,
        errorMessage: () => null,
      );
    }
    try {
      await ref
          .read(engineServiceProvider.notifier)
          .setActiveLayer(compositionId: compositionId, layerId: layer.id);
      if (state.activeCompositionId == compositionId &&
          state.layers.any((entry) => entry.id == layer.id)) {
        state = state.copyWith(
          activeLayerId: layer.id,
          selectedLayerIds: selectedLayerIds,
          errorMessage: () => null,
        );
      }
    } catch (error) {
      if (state.activeCompositionId == compositionId &&
          state.layers.any((entry) => entry.id == layer.id)) {
        state = state.copyWith(
          errorMessage: () => 'Select layer failed: $error',
        );
      }
    }
  }

  void openPrecomposeDialog() {
    if (state.selectedLayerIds.length < 2) {
      return;
    }
    state = state.copyWith(
      precomposeDialogOpen: true,
      precomposeDialogRequestId: state.precomposeDialogRequestId + 1,
      errorMessage: () => null,
    );
  }

  void closePrecomposeDialog() {
    if (!state.precomposeDialogOpen) {
      return;
    }
    state = state.copyWith(precomposeDialogOpen: false);
  }

  void openOnionSkinSettingsWindow() {
    state = state.copyWith(
      onionSettingsOpen: true,
      onionSettingsRequestId: state.onionSettingsRequestId + 1,
      errorMessage: () => null,
    );
  }

  void closeOnionSkinSettingsWindow() {
    if (!state.onionSettingsOpen) {
      return;
    }
    state = state.copyWith(onionSettingsOpen: false);
  }

  Future<bool> precomposeSelectedLayers({
    required String name,
    bool openComposition = false,
  }) async {
    final compositionId = state.activeCompositionId;
    if (compositionId == null || compositionId <= 0) {
      return false;
    }
    final trimmedName = name.trim();
    if (trimmedName.isEmpty) {
      state = state.copyWith(
        errorMessage: () => 'Precompose layers failed: name is required.',
      );
      return false;
    }
    final selectedLayerIds = [
      for (final layer in state.layers)
        if (state.selectedLayerIds.contains(layer.id)) layer.id,
    ];
    if (selectedLayerIds.length < 2) {
      return false;
    }

    state = state.copyWith(loading: true);
    late final int newCompositionId;
    late final int layerId;
    try {
      final defaultLabelSlot = _defaultLabelSlot('composition');
      final result = await ref
          .read(engineServiceProvider.notifier)
          .precomposeLayers(
            compositionId: compositionId,
            layerIds: selectedLayerIds,
            name: trimmedName,
            labelSlot: defaultLabelSlot,
          );
      newCompositionId = result.$1;
      layerId = result.$2;
    } catch (error) {
      state = state.copyWith(
        loading: false,
        errorMessage: () => 'Precompose layers failed: $error',
      );
      return false;
    }

    if (openComposition) {
      try {
        final engine = ref.read(engineServiceProvider.notifier);
        await engine.setActiveComposition(newCompositionId);
        final snapshot =
            ref.read(engineServiceProvider).projectSnapshot ??
            await engine.getProjectSnapshot();
        ref
            .read(viewportPanelControllerProvider.notifier)
            .applyProjectSnapshot(snapshot);
        state = state.copyWith(
          activeCompositionId: () => newCompositionId,
          activeLayerId: 0,
          selectedLayerIds: const {},
          layers: const <EngineLayerSnapshot>[],
          rasterLayerTimelinesByLayerId:
              const <int, EngineRasterLayerTimelineSnapshot>{},
        );
      } catch (error) {
        state = state.copyWith(
          loading: false,
          errorMessage: () => 'Open precomposition failed: $error',
        );
        return false;
      }

      final refreshed = await _refreshLayersAndTimelineAfter(
        'open precomposition',
        newCompositionId,
      );
      if (!refreshed) {
        return false;
      }
      closePrecomposeDialog();
      return true;
    }

    final refreshed = await _refreshLayersAndTimelineAfter(
      'precompose layers',
      compositionId,
    );
    if (!refreshed) {
      return false;
    }
    if (state.activeCompositionId == compositionId &&
        state.layers.any((layer) => layer.id == layerId)) {
      state = state.copyWith(
        activeLayerId: layerId,
        selectedLayerIds: {layerId},
        errorMessage: () => null,
      );
    }
    closePrecomposeDialog();
    return true;
  }

  Future<void> setActiveFrame(int frameIndex) async {
    await _commitActiveFrame(frameIndex);
  }

  Future<void> stepActiveFrame(int delta) async {
    if (delta == 0 || state.durationFrames <= 0) {
      return;
    }
    await _commitActiveFrame(state.activeFrame + delta);
  }

  void setPixelsPerFrame(double pixelsPerFrame, {double? minPixelsPerFrame}) {
    final minPixels =
        (minPixelsPerFrame ?? TimelinePanelState.minPixelsPerFrame)
            .clamp(
              TimelinePanelState.absoluteMinPixelsPerFrame,
              TimelinePanelState.maxPixelsPerFrame,
            )
            .toDouble();
    final next = pixelsPerFrame
        .clamp(minPixels, TimelinePanelState.maxPixelsPerFrame)
        .toDouble();
    if ((next - state.pixelsPerFrame).abs() < 0.001) {
      return;
    }
    state = state.copyWith(pixelsPerFrame: next);
  }

  void zoomTimelineBy(double factor) {
    if (factor <= 0) {
      return;
    }
    setPixelsPerFrame(state.pixelsPerFrame * factor);
  }

  void fitTimelineToWidth(double visibleWidth) {
    if (visibleWidth <= 0 || state.durationFrames <= 0) {
      return;
    }
    setPixelsPerFrame(
      visibleWidth / state.durationFrames,
      minPixelsPerFrame: timelineMinPixelsPerFrameForViewport(
        durationFrames: state.durationFrames,
        viewportWidth: visibleWidth,
      ),
    );
  }

  void setPlaybackActive(bool active) {
    if (active == state.playbackActive) {
      return;
    }
    final compositionId = state.activeCompositionId;
    if (active &&
        (compositionId == null ||
            compositionId <= 0 ||
            state.durationFrames <= 1)) {
      return;
    }

    state = state.copyWith(
      playbackActive: active,
      errorMessage: active ? () => null : null,
    );
    if (active) {
      _startPlaybackTimer();
    } else {
      _stopPlaybackTimer();
    }
  }

  void togglePlayback() {
    setPlaybackActive(!state.playbackActive);
  }

  Future<bool> _commitActiveFrame(int frameIndex) async {
    final boundedFrame = frameIndex.clamp(0, state.durationFrames - 1).toInt();
    if (boundedFrame == state.activeFrame) {
      return true;
    }
    final compositionId = state.activeCompositionId;
    if (compositionId == null || compositionId <= 0) {
      return false;
    }
    final commitGeneration = ++_activeFrameCommitGeneration;
    state = state.copyWith(activeFrameCommitInFlight: true);
    try {
      await ref
          .read(engineServiceProvider.notifier)
          .setActiveFrame(
            compositionId: compositionId,
            frameIndex: boundedFrame,
          );
      if (commitGeneration == _activeFrameCommitGeneration) {
        state = state.activeCompositionId == compositionId
            ? state.copyWith(
                activeFrame: boundedFrame,
                activeFrameCommitInFlight: false,
                errorMessage: () => null,
              )
            : state.copyWith(activeFrameCommitInFlight: false);
      }
      return true;
    } catch (error) {
      if (commitGeneration == _activeFrameCommitGeneration) {
        state = state.copyWith(
          activeFrameCommitInFlight: false,
          errorMessage: () => error.toString(),
        );
      }
      return false;
    }
  }

  Future<void> createBlankFrameAtActiveFrame() {
    return _runActiveRasterFrameCommand(
      (engine, compositionId, layerId, frameIndex) => engine.createBlankFrame(
        compositionId: compositionId,
        layerId: layerId,
        frameIndex: frameIndex,
      ),
    );
  }

  Future<void> duplicateDrawingAtActiveFrame() {
    return _runActiveRasterFrameCommand(
      (engine, compositionId, layerId, frameIndex) => engine.duplicateDrawing(
        compositionId: compositionId,
        layerId: layerId,
        frameIndex: frameIndex,
      ),
    );
  }

  Future<void> duplicateLinkedDrawingAtActiveFrame() {
    return _runActiveRasterFrameCommand(
      (engine, compositionId, layerId, frameIndex) =>
          engine.duplicateLinkedDrawing(
            compositionId: compositionId,
            layerId: layerId,
            frameIndex: frameIndex,
          ),
    );
  }

  Future<void> insertHoldFrameAtActiveFrame() {
    return _runActiveRasterFrameCommand(
      (engine, compositionId, layerId, frameIndex) => engine.insertHoldFrame(
        compositionId: compositionId,
        layerId: layerId,
        frameIndex: frameIndex,
      ),
    );
  }

  Future<void> clearExposureAtActiveFrame() {
    return _runActiveRasterFrameCommand(
      (engine, compositionId, layerId, frameIndex) => engine.clearExposure(
        compositionId: compositionId,
        layerId: layerId,
        frameIndex: frameIndex,
      ),
    );
  }

  Future<void> setExposureCreationMode(
    EngineExposureCreationMode creationMode,
  ) {
    return _setActiveRasterExposureOptions(creationMode: creationMode);
  }

  Future<void> setFixedExposureLength(int fixedExposureLength) {
    return _setActiveRasterExposureOptions(
      fixedExposureLength: fixedExposureLength,
    );
  }

  Future<void> setRasterExposureFrameRange({
    required EngineExposureSpanSnapshot exposure,
    required int startFrame,
    required int endFrameExclusive,
  }) async {
    final compositionId = state.activeCompositionId;
    if (compositionId == null ||
        compositionId <= 0 ||
        exposure.compositionId != compositionId ||
        exposure.layerId <= 0) {
      return;
    }
    final layer = state.layers.where((entry) => entry.id == exposure.layerId);
    final timeline = state.rasterLayerTimelinesByLayerId[exposure.layerId];
    if (layer.isEmpty ||
        layer.first.kind != EngineLayerKind.raster ||
        timeline == null ||
        !timeline.exposures.any(
          (entry) =>
              entry.start == exposure.start &&
              entry.length == exposure.length &&
              entry.drawingId == exposure.drawingId,
        )) {
      return;
    }

    final layerStart = layer.first.startFrame
        .clamp(0, state.durationFrames - 1)
        .toInt();
    final layerEnd = layer.first.endFrameExclusive
        .clamp(layerStart + 1, state.durationFrames)
        .toInt();
    final boundedRange = clampTimelineExposureFrameRange(
      exposure: exposure,
      exposures: timeline.exposures,
      layerStart: layerStart,
      layerEnd: layerEnd,
      startFrame: startFrame,
      endFrameExclusive: endFrameExclusive,
    );
    final boundedStart = boundedRange.startFrame;
    final boundedEnd = boundedRange.endFrameExclusive;
    if (boundedStart == exposure.start &&
        boundedEnd == exposure.start + exposure.length) {
      return;
    }

    try {
      await ref
          .read(engineServiceProvider.notifier)
          .setRasterExposureFrameRange(
            compositionId: compositionId,
            layerId: exposure.layerId,
            originalStartFrame: exposure.start,
            startFrame: boundedStart,
            endFrameExclusive: boundedEnd,
          );
    } catch (error) {
      state = state.copyWith(
        errorMessage: () => 'Exposure range command failed: $error',
      );
      return;
    }

    try {
      await _refreshTimelineOnly(compositionId);
    } catch (error) {
      state = state.copyWith(
        errorMessage: () =>
            'Timeline refresh failed after exposure range command: $error',
      );
    }
  }

  Future<void> setPreBehavior(EnginePrePostBehavior preBehavior) {
    return _setActiveRasterExposureOptions(preBehavior: preBehavior);
  }

  Future<void> setPostBehavior(EnginePrePostBehavior postBehavior) {
    return _setActiveRasterExposureOptions(postBehavior: postBehavior);
  }

  Future<void> setOnionSkinEnabled(bool enabled) {
    return _setOnionSkinSettings(enabled: enabled);
  }

  Future<void> setOnionSkinPreviousCount(int previousCount) {
    return _setOnionSkinSettings(previousCount: previousCount);
  }

  Future<void> setOnionSkinNextCount(int nextCount) {
    return _setOnionSkinSettings(nextCount: nextCount);
  }

  Future<void> setOnionSkinSampling(EngineOnionSkinSampling sampling) {
    return _setOnionSkinSettings(sampling: sampling);
  }

  Future<void> applyOnionSkinSettings(
    EngineOnionSkinSettingsSnapshot settings,
  ) {
    return _setOnionSkinSettings(
      enabled: settings.enabled,
      previousCount: settings.previousCount,
      nextCount: settings.nextCount,
      colorMode: settings.colorMode,
      opacityLevelsEnabled: settings.opacityLevelsEnabled,
      opacityStart: settings.opacityStart,
      opacityStep: settings.opacityStep,
      previousTintRgba: settings.previousTintRgba,
      nextTintRgba: settings.nextTintRgba,
      sampling: settings.sampling,
    );
  }

  Future<void> toggleLayerVisibility(EngineLayerSnapshot layer) async {
    final compositionId = _activeCompositionIdForLayer(layer);
    if (compositionId == null) {
      return;
    }
    try {
      await ref
          .read(engineServiceProvider.notifier)
          .setLayerVisible(
            compositionId: compositionId,
            layerId: layer.id,
            visible: !layer.visible,
          );
    } catch (error) {
      state = state.copyWith(
        loading: false,
        errorMessage: () => 'Layer visibility command failed: $error',
      );
      return;
    }
    await _refreshLayersAndTimelineAfter(
      'layer visibility command',
      compositionId,
    );
  }

  Future<void> toggleActiveLayerVisibility() async {
    final layerId = state.activeLayerId;
    if (layerId == 0) {
      return;
    }
    for (final layer in state.layers) {
      if (layer.id == layerId) {
        await toggleLayerVisibility(layer);
        return;
      }
    }
  }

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

    try {
      await ref
          .read(engineServiceProvider.notifier)
          .setLayerFrameRange(
            compositionId: compositionId,
            layerId: layer.id,
            startFrame: boundedStart,
            endFrameExclusive: boundedEnd,
          );
      if (state.activeFrame < boundedStart || state.activeFrame >= boundedEnd) {
        await ref
            .read(engineServiceProvider.notifier)
            .setActiveFrame(
              compositionId: compositionId,
              frameIndex: state.activeFrame
                  .clamp(boundedStart, boundedEnd - 1)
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

  void clearLayers() {
    _stopPlaybackTimer();
    if (state.activeCompositionId == null &&
        state.activeLayerId == 0 &&
        state.selectedLayerIds.isEmpty &&
        state.layers.isEmpty &&
        state.inlineRenameLayerId == 0 &&
        state.inlineRenameRequestId == 0 &&
        !state.precomposeDialogOpen &&
        state.precomposeDialogRequestId == 0 &&
        !state.onionSettingsOpen &&
        state.onionSettingsRequestId == 0 &&
        !state.playbackActive &&
        !state.loading &&
        state.errorMessage == null) {
      return;
    }
    state = TimelinePanelState.initial();
  }

  int? _activeCompositionIdForLayer(EngineLayerSnapshot layer) {
    final compositionId = state.activeCompositionId;
    if (compositionId != null && compositionId != layer.compositionId) {
      return null;
    }
    return compositionId ?? layer.compositionId;
  }

  int _defaultLabelSlot(String key) {
    return defaultLabelSlotForLayerKind(
      ref.read(editorPreferencesValueProvider),
      key,
    );
  }

  Future<void> _runActiveRasterFrameCommand(
    Future<void> Function(
      EngineService engine,
      int compositionId,
      int layerId,
      int frameIndex,
    )
    command,
  ) async {
    final compositionId = state.activeCompositionId;
    final layerId = state.activeLayerId;
    if (compositionId == null || compositionId <= 0 || layerId <= 0) {
      return;
    }
    final activeLayer = state.layers.where((layer) => layer.id == layerId);
    if (activeLayer.isEmpty ||
        activeLayer.first.kind != EngineLayerKind.raster) {
      return;
    }
    if (!activeLayer.first.containsFrame(state.activeFrame)) {
      return;
    }

    try {
      await command(
        ref.read(engineServiceProvider.notifier),
        compositionId,
        layerId,
        state.activeFrame,
      );
    } catch (error) {
      state = state.copyWith(
        errorMessage: () => 'Frame command failed: $error',
      );
      return;
    }

    try {
      await _refreshTimelineOnly(compositionId);
    } catch (error) {
      state = state.copyWith(
        errorMessage: () =>
            'Timeline refresh failed after frame command: $error',
      );
    }
  }

  Future<void> _setActiveRasterExposureOptions({
    EngineExposureCreationMode? creationMode,
    int? fixedExposureLength,
    EnginePrePostBehavior? preBehavior,
    EnginePrePostBehavior? postBehavior,
  }) async {
    final compositionId = state.activeCompositionId;
    final layerId = state.activeLayerId;
    if (compositionId == null || compositionId <= 0 || layerId <= 0) {
      return;
    }
    final activeLayer = state.layers.where((layer) => layer.id == layerId);
    final timeline = state.rasterLayerTimelinesByLayerId[layerId];
    if (activeLayer.isEmpty ||
        activeLayer.first.kind != EngineLayerKind.raster ||
        timeline == null) {
      return;
    }

    try {
      await ref
          .read(engineServiceProvider.notifier)
          .setPaintLayerExposureOptions(
            compositionId: compositionId,
            layerId: layerId,
            creationMode: creationMode ?? timeline.creationMode,
            fixedExposureLength:
                (fixedExposureLength ?? timeline.fixedExposureLength)
                    .clamp(1, 999)
                    .toInt(),
            preBehavior: preBehavior ?? timeline.preBehavior,
            postBehavior: postBehavior ?? timeline.postBehavior,
          );
    } catch (error) {
      state = state.copyWith(
        errorMessage: () => 'Exposure option command failed: $error',
      );
      return;
    }

    _applyActiveRasterExposureOptions(
      layerId: layerId,
      creationMode: creationMode ?? timeline.creationMode,
      fixedExposureLength: (fixedExposureLength ?? timeline.fixedExposureLength)
          .clamp(1, 999)
          .toInt(),
      preBehavior: preBehavior ?? timeline.preBehavior,
      postBehavior: postBehavior ?? timeline.postBehavior,
    );

    try {
      await _refreshTimelineOnly(compositionId);
    } catch (error) {
      state = state.copyWith(
        errorMessage: () =>
            'Timeline refresh failed after exposure option command: $error',
      );
    }
  }

  Future<void> _refreshTimelineOnly(int compositionId) async {
    final timeline = await ref
        .read(engineServiceProvider.notifier)
        .getCompositionTimeline(compositionId);
    if (state.activeCompositionId != compositionId) {
      return;
    }
    state = state.copyWith(
      activeLayerId: timeline.activeLayerId,
      durationFrames: timeline.durationFrames,
      activeFrame: _clampFrame(timeline.activeFrame, timeline.durationFrames),
      fpsNumerator: timeline.fpsNumerator,
      fpsDenominator: timeline.fpsDenominator,
      onionSkin: timeline.onionSkin,
      rasterLayerTimelinesByLayerId: timeline.rasterLayersByLayerId,
      errorMessage: () => null,
    );
  }

  void _applyActiveRasterExposureOptions({
    required int layerId,
    required EngineExposureCreationMode creationMode,
    required int fixedExposureLength,
    required EnginePrePostBehavior preBehavior,
    required EnginePrePostBehavior postBehavior,
  }) {
    final timeline = state.rasterLayerTimelinesByLayerId[layerId];
    if (timeline == null) {
      return;
    }
    final timelines = Map<int, EngineRasterLayerTimelineSnapshot>.of(
      state.rasterLayerTimelinesByLayerId,
    );
    timelines[layerId] = EngineRasterLayerTimelineSnapshot(
      compositionId: timeline.compositionId,
      layerId: timeline.layerId,
      creationMode: creationMode,
      fixedExposureLength: fixedExposureLength,
      preBehavior: preBehavior,
      postBehavior: postBehavior,
      exposures: timeline.exposures,
    );
    state = state.copyWith(
      rasterLayerTimelinesByLayerId: timelines,
      errorMessage: () => null,
    );
  }

  Future<void> _refreshLayersAndTimeline(
    int compositionId, {
    bool staleCompositionGuard = false,
  }) async {
    final layerList = await ref
        .read(engineServiceProvider.notifier)
        .getCompositionLayers(compositionId);
    final timeline = await ref
        .read(engineServiceProvider.notifier)
        .getCompositionTimeline(compositionId);
    if (staleCompositionGuard &&
        ref.read(viewportPanelControllerProvider).activeCompositionId !=
            layerList.compositionId) {
      return;
    }
    if (state.activeCompositionId != null &&
        state.activeCompositionId != compositionId) {
      return;
    }
    applyActiveCompositionLayers(layerList, timeline: timeline);
  }

  Future<bool> _refreshLayersAndTimelineAfter(
    String action,
    int compositionId,
  ) async {
    try {
      await _refreshLayersAndTimeline(compositionId);
      return true;
    } catch (error) {
      state = state.copyWith(
        loading: false,
        errorMessage: () => 'Timeline refresh failed after $action: $error',
      );
      return false;
    }
  }

  int _clampFrame(int frameIndex, int durationFrames) {
    final maxFrame = durationFrames <= 0 ? 0 : durationFrames - 1;
    return frameIndex.clamp(0, maxFrame).toInt();
  }

  int _durationFramesFromLayers(
    List<EngineLayerSnapshot> layers,
    int fallback,
  ) {
    var durationFrames = fallback <= 0 ? 1 : fallback;
    for (final layer in layers) {
      if (layer.endFrameExclusive > durationFrames) {
        durationFrames = layer.endFrameExclusive;
      }
    }
    return durationFrames;
  }

  Future<void> _setOnionSkinSettings({
    bool? enabled,
    int? previousCount,
    int? nextCount,
    EngineOnionSkinColorMode? colorMode,
    bool? opacityLevelsEnabled,
    double? opacityStart,
    double? opacityStep,
    List<double>? previousTintRgba,
    List<double>? nextTintRgba,
    EngineOnionSkinSampling? sampling,
  }) async {
    final compositionId = state.activeCompositionId;
    if (compositionId == null || compositionId <= 0) {
      return;
    }
    final current = state.onionSkin;
    final nextEnabled = enabled ?? current.enabled;
    final nextPreviousCount = (previousCount ?? current.previousCount)
        .clamp(0, 8)
        .toInt();
    final nextNextCount = (nextCount ?? current.nextCount).clamp(0, 8).toInt();
    final nextColorMode = colorMode ?? current.colorMode;
    final nextOpacityLevelsEnabled =
        opacityLevelsEnabled ?? current.opacityLevelsEnabled;
    final nextOpacityStart = (opacityStart ?? current.opacityStart)
        .clamp(0.0, 1.0)
        .toDouble();
    final nextOpacityStep = (opacityStep ?? current.opacityStep)
        .clamp(0.0, 1.0)
        .toDouble();
    final nextPreviousTintRgba = _normalizedRgba(
      previousTintRgba ?? current.previousTintRgba,
      fallback: current.previousTintRgba,
    );
    final nextNextTintRgba = _normalizedRgba(
      nextTintRgba ?? current.nextTintRgba,
      fallback: current.nextTintRgba,
    );
    final nextSampling = sampling ?? current.sampling;
    try {
      await ref
          .read(engineServiceProvider.notifier)
          .setOnionSkinSettings(
            compositionId: compositionId,
            enabled: nextEnabled,
            previousCount: nextPreviousCount,
            nextCount: nextNextCount,
            colorMode: nextColorMode,
            opacityLevelsEnabled: nextOpacityLevelsEnabled,
            opacityStart: nextOpacityStart,
            opacityStep: nextOpacityStep,
            previousTintRgba: nextPreviousTintRgba,
            nextTintRgba: nextNextTintRgba,
            sampling: nextSampling,
          );
    } catch (error) {
      state = state.copyWith(
        errorMessage: () => 'Onion skin command failed: $error',
      );
      return;
    }

    state = state.copyWith(
      onionSkin: EngineOnionSkinSettingsSnapshot(
        enabled: nextEnabled,
        previousCount: nextPreviousCount,
        nextCount: nextNextCount,
        colorMode: nextColorMode,
        opacityLevelsEnabled: nextOpacityLevelsEnabled,
        opacityStart: nextOpacityStart,
        opacityStep: nextOpacityStep,
        previousTintRgba: nextPreviousTintRgba,
        nextTintRgba: nextNextTintRgba,
        sampling: nextSampling,
      ),
      errorMessage: () => null,
    );

    try {
      await _refreshTimelineOnly(compositionId);
    } catch (error) {
      state = state.copyWith(
        errorMessage: () =>
            'Timeline refresh failed after onion skin command: $error',
      );
    }
  }

  List<double> _normalizedRgba(
    List<double> rgba, {
    required List<double> fallback,
  }) {
    final source = rgba.length == 4 ? rgba : fallback;
    return List<double>.unmodifiable(
      source.map((value) => value.clamp(0.0, 1.0).toDouble()),
    );
  }

  void _startPlaybackTimer() {
    _playbackTimer?.cancel();
    _playbackTimer = Timer.periodic(
      _playbackInterval(),
      (_) => _advancePlaybackFrame(),
    );
  }

  void _stopPlaybackTimer() {
    _playbackTimer?.cancel();
    _playbackTimer = null;
    _playbackTickInFlight = false;
  }

  Duration _playbackInterval() {
    final numerator = state.fpsNumerator <= 0 ? 60 : state.fpsNumerator;
    final denominator = state.fpsDenominator <= 0 ? 1 : state.fpsDenominator;
    final microseconds =
        (Duration.microsecondsPerSecond * denominator) ~/ numerator;
    return Duration(
      microseconds: microseconds.clamp(1000, Duration.microsecondsPerSecond),
    );
  }

  void _advancePlaybackFrame() {
    if (!state.playbackActive || _playbackTickInFlight) {
      return;
    }
    if (state.activeCompositionId == null || state.durationFrames <= 1) {
      setPlaybackActive(false);
      return;
    }

    final nextFrame = state.activeFrame + 1 >= state.durationFrames
        ? 0
        : state.activeFrame + 1;
    _playbackTickInFlight = true;
    unawaited(
      _commitActiveFrame(nextFrame)
          .then((success) {
            if (!success) {
              setPlaybackActive(false);
            }
          })
          .whenComplete(() {
            _playbackTickInFlight = false;
          }),
    );
  }
}
