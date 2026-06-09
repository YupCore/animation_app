import 'dart:async';
import 'dart:developer' as developer;
import 'dart:io';

import 'package:animation_app/features/editor_shell/application/editor_preferences_controller.dart';
import 'package:animation_app/features/editor_shell/application/editor_history_controller.dart';
import 'package:animation_app/features/editor_shell/domain/editor_history_models.dart';
import 'package:animation_app/features/editor_shell/domain/editor_preferences_models.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_range_editing.dart';
import 'package:animation_app/features/timeline/domain/timeline_virtualization.dart';
import 'package:animation_app/features/timeline/domain/timeline_zoom_geometry.dart';
import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/features/viewport/domain/viewport_transform_tool.dart';
import 'package:animation_app/shared/engine/engine_frame_library_provider.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_presentation_status.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:flutter/foundation.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';

part 'timeline_panel_controller.g.dart';

// Playback hot-path tracing. Mirrors ANIMATIONAPP_PLAYBACK_TRACE on the
// native side. When enabled, the controller logs native playback start/stop
// requests and presentation events. Off by default; flip it on in dev with:
//   flutter run --dart-define=ANIMATIONAPP_PLAYBACK_TRACE=true
// or set the env var on the host before launching the app.
bool get _playbackTraceEnabled {
  if (_playbackTraceOverride != null) {
    return _playbackTraceOverride!;
  }
  return _envTruthy(Platform.environment['ANIMATIONAPP_PLAYBACK_TRACE']);
}

bool? _playbackTraceOverride;

@visibleForTesting
void debugSetPlaybackTraceEnabled(bool? value) {
  _playbackTraceOverride = value;
}

void _logPlaybackTrace(String message) {
  developer.log(message, name: 'playback.trace');
}

bool _envTruthy(String? value) {
  if (value == null || value.isEmpty) {
    return false;
  }
  switch (value.toLowerCase()) {
    case '1':
    case 'true':
    case 'yes':
    case 'on':
      return true;
    default:
      return false;
  }
}

@Riverpod(keepAlive: true)
class TimelinePanelController extends _$TimelinePanelController {
  StreamSubscription<EnginePresentationEvent>? _presentationEventsSub;
  EngineService? _engineService;
  int? _nativePlaybackCompositionId;
  int _activeFrameCommitGeneration = 0;
  bool _scrubActive = false;
  bool _scrubCommitInFlight = false;
  bool _resumePlaybackAfterScrub = false;
  Future<void>? _nativePlaybackStopFuture;
  int? _playbackResumeFrameGate;
  int? _queuedScrubFrame;
  int? _scrubRollbackFrame;

  @override
  TimelinePanelState build() {
    final engineService = ref.read(engineServiceProvider.notifier);
    _engineService = engineService;
    _presentationEventsSub = engineService.presentationEvents.listen(
      _handlePresentationEvent,
      onError: (Object error, StackTrace stackTrace) {
        if (state.playbackActive) {
          state = state.copyWith(errorMessage: () => error.toString());
          setPlaybackActive(false);
        }
      },
    );
    ref.onDispose(() {
      unawaited(_presentationEventsSub?.cancel());
      _presentationEventsSub = null;
      final compositionId = _nativePlaybackCompositionId;
      _nativePlaybackCompositionId = null;
      _engineService = null;
      if (compositionId != null && compositionId > 0) {
        unawaited(
          engineService
              .setPreviewPlaybackActive(
                compositionId: compositionId,
                playing: false,
              )
              .catchError((Object _) {}),
        );
      }
    });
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
      expandedLayerIds: keepCurrentRows ? state.expandedLayerIds : const {},
      selectedCels: keepCurrentRows ? state.selectedCels : const {},
      selectedProperty: keepCurrentRows
          ? () => state.selectedProperty
          : () => null,
      selectedGraphProperties: keepCurrentRows
          ? state.selectedGraphProperties
          : const {},
      selectedGraphChannel: keepCurrentRows
          ? () => state.selectedGraphChannel
          : () => null,
      selectedKeyframes: keepCurrentRows ? state.selectedKeyframes : const {},
      keyframeSelectionAnchor: keepCurrentRows
          ? () => state.keyframeSelectionAnchor
          : () => null,
      keyframeClipboard: keepCurrentRows ? state.keyframeClipboard : const [],
      layers: keepCurrentRows ? state.layers : const <EngineLayerSnapshot>[],
      rasterLayerTimelinesByLayerId: keepCurrentRows
          ? state.rasterLayerTimelinesByLayerId
          : const <int, EngineRasterLayerTimelineSnapshot>{},
      animatedPropertyGroupsByLayerId: keepCurrentRows
          ? state.animatedPropertyGroupsByLayerId
          : const <int, List<EngineAnimatedPropertyGroupSnapshot>>{},
      inlineRenameLayerId: keepCurrentRows ? state.inlineRenameLayerId : 0,
      inlineRenameRequestId: keepCurrentRows ? state.inlineRenameRequestId : 0,
      activeFrame: keepCurrentRows ? state.activeFrame : 0,
      playbackActive: keepCurrentRows ? state.playbackActive : false,
      loading: true,
    );
    if (!keepCurrentRows) {
      _stopNativePlayback();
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
    bool scheduleActiveCelSync = true,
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
    final retainedExpanded = sameComposition
        ? {
            for (final layerId in state.expandedLayerIds)
              if (availableLayerIds.contains(layerId)) layerId,
          }
        : <int>{};
    final selectedLayerIds =
        activeLayerId != 0 && availableLayerIds.contains(activeLayerId)
        ? (retainedSelection.contains(activeLayerId)
              ? retainedSelection
              : {activeLayerId})
        : <int>{};
    final retainedCels = sameComposition && timeline != null
        ? {
            for (final selected in state.selectedCels)
              for (final rasterTimeline
                  in timeline.rasterLayersByLayerId.values)
                for (final exposure in rasterTimeline.exposures)
                  if (selected.matchesExposure(exposure)) selected,
          }
        : <TimelineCelSelection>{};
    final durationFrames =
        timeline?.durationFrames ??
        _durationFramesFromLayers(layerList.layers, state.durationFrames);
    state = state.copyWith(
      activeCompositionId: () => layerList.compositionId,
      activeLayerId: activeLayerId,
      selectedLayerIds: retainedCels.isEmpty ? selectedLayerIds : const {},
      expandedLayerIds: retainedExpanded,
      selectedCels: retainedCels,
      selectedProperty: sameComposition
          ? () => _retainedSelectedProperty(availableLayerIds)
          : () => null,
      selectedGraphProperties: sameComposition
          ? _retainedSelectedGraphProperties(availableLayerIds)
          : const {},
      selectedGraphChannel: sameComposition
          ? () => _retainedSelectedGraphChannel(availableLayerIds)
          : () => null,
      selectedKeyframes: sameComposition
          ? _retainedSelectedKeyframes(availableLayerIds)
          : const {},
      keyframeSelectionAnchor: sameComposition
          ? () => _retainedKeyframeSelectionAnchor(availableLayerIds)
          : () => null,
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
      animatedPropertyGroupsByLayerId: timeline != null
          ? _animatedGroupsByLayerId(timeline.animatedPropertyGroups)
          : state.animatedPropertyGroupsByLayerId,
      inlineRenameLayerId: keepInlineRename ? state.inlineRenameLayerId : 0,
      inlineRenameRequestId: keepInlineRename ? state.inlineRenameRequestId : 0,
      playbackActive: sameComposition ? state.playbackActive : false,
      loading: false,
      errorMessage: () => null,
    );
    ref.invalidate(projectFrameLibraryProvider);
    _syncNativePlaybackWithState();
    if (scheduleActiveCelSync) {
      unawaited(_syncActiveSourceInstanceTransform());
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
    Uint8List? redoSnapshot;
    ref
        .read(editorHistoryControllerProvider.notifier)
        .recordApplied(
          CallbackHistoryCommand(
            label: 'Create Layer',
            undo: (ref) async {
              _releaseNativeUndoTokenBestEffort(ref, redoSnapshot);
              redoSnapshot = await ref
                  .read(engineServiceProvider.notifier)
                  .deleteLayerForUndo(
                    compositionId: compositionId,
                    layerId: layerId,
                  );
              await ref
                  .read(timelinePanelControllerProvider.notifier)
                  ._refreshLayersAndTimelineAfter(
                    'undo create layer',
                    compositionId,
                  );
            },
            redo: (ref) async {
              final snapshot = redoSnapshot;
              if (snapshot == null) {
                throw StateError('Create layer redo snapshot is missing.');
              }
              await ref
                  .read(engineServiceProvider.notifier)
                  .restoreLayerFromUndoSnapshot(snapshot);
              await ref
                  .read(timelinePanelControllerProvider.notifier)
                  ._refreshLayersAndTimelineAfter(
                    'redo create layer',
                    compositionId,
                  );
            },
            dispose: (ref) =>
                _releaseNativeUndoTokenBestEffort(ref, redoSnapshot),
          ),
        );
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
    Uint8List? redoSnapshot;
    ref
        .read(editorHistoryControllerProvider.notifier)
        .recordApplied(
          CallbackHistoryCommand(
            label: 'Create Layer',
            undo: (ref) async {
              _releaseNativeUndoTokenBestEffort(ref, redoSnapshot);
              redoSnapshot = await ref
                  .read(engineServiceProvider.notifier)
                  .deleteLayerForUndo(
                    compositionId: compositionId,
                    layerId: layerId,
                  );
              await ref
                  .read(timelinePanelControllerProvider.notifier)
                  ._refreshLayersAndTimelineAfter(
                    'undo create layer',
                    compositionId,
                  );
            },
            redo: (ref) async {
              final snapshot = redoSnapshot;
              if (snapshot == null) {
                throw StateError('Create layer redo snapshot is missing.');
              }
              await ref
                  .read(engineServiceProvider.notifier)
                  .restoreLayerFromUndoSnapshot(snapshot);
              await ref
                  .read(timelinePanelControllerProvider.notifier)
                  ._refreshLayersAndTimelineAfter(
                    'redo create layer',
                    compositionId,
                  );
            },
            dispose: (ref) =>
                _releaseNativeUndoTokenBestEffort(ref, redoSnapshot),
          ),
        );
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
    if (existing.isEmpty) {
      return;
    }
    if (existing.isNotEmpty && existing.first.name == trimmed) {
      return;
    }
    final before = existing.first.name;
    await ref
        .read(editorHistoryControllerProvider.notifier)
        .perform(
          ValueChangeHistoryCommand<String>(
            label: 'Rename Layer',
            before: before,
            after: trimmed,
            apply: (ref, value) => ref
                .read(timelinePanelControllerProvider.notifier)
                .applyLayerName(
                  compositionId: compositionId,
                  layerId: layerId,
                  name: value,
                ),
          ),
        );
  }

  Future<void> applyLayerName({
    required int compositionId,
    required int layerId,
    required String name,
  }) async {
    final trimmed = name.trim();
    if (trimmed.isEmpty) {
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
    final before = <int, int>{
      for (final entry in state.layers)
        if (targetLayerIds.contains(entry.id)) entry.id: entry.labelSlot,
    };
    final after = <int, int>{
      for (final layerId in before.keys) layerId: labelSlot,
    };
    await ref
        .read(editorHistoryControllerProvider.notifier)
        .perform(
          CallbackHistoryCommand(
            label: 'Set Layer Label',
            isNoop: before.entries.every(
              (entry) => after[entry.key] == entry.value,
            ),
            undo: (ref) => ref
                .read(timelinePanelControllerProvider.notifier)
                .applyLayerLabelSlots(
                  compositionId: compositionId,
                  labelSlotsByLayerId: before,
                ),
            redo: (ref) => ref
                .read(timelinePanelControllerProvider.notifier)
                .applyLayerLabelSlots(
                  compositionId: compositionId,
                  labelSlotsByLayerId: after,
                ),
          ),
        );
  }

  Future<void> applyLayerLabelSlots({
    required int compositionId,
    required Map<int, int> labelSlotsByLayerId,
  }) async {
    try {
      for (final entry in labelSlotsByLayerId.entries) {
        await ref
            .read(engineServiceProvider.notifier)
            .setLayerLabelSlot(
              compositionId: compositionId,
              layerId: entry.key,
              labelSlot: entry.value,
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
    late Uint8List undoSnapshot;
    try {
      undoSnapshot = await ref
          .read(engineServiceProvider.notifier)
          .deleteLayerForUndo(compositionId: compositionId, layerId: layer.id);
    } catch (error) {
      state = state.copyWith(
        loading: false,
        errorMessage: () => 'Delete layer failed: $error',
      );
      return;
    }
    await _refreshLayersAndTimelineAfter('delete layer', compositionId);
    ref
        .read(editorHistoryControllerProvider.notifier)
        .recordApplied(
          CallbackHistoryCommand(
            label: 'Delete Layer',
            undo: (ref) async {
              await ref
                  .read(engineServiceProvider.notifier)
                  .restoreLayerFromUndoSnapshot(undoSnapshot);
              await ref
                  .read(timelinePanelControllerProvider.notifier)
                  ._refreshLayersAndTimelineAfter(
                    'undo delete layer',
                    compositionId,
                  );
            },
            redo: (ref) async {
              _releaseNativeUndoTokenBestEffort(ref, undoSnapshot);
              undoSnapshot = await ref
                  .read(engineServiceProvider.notifier)
                  .deleteLayerForUndo(
                    compositionId: compositionId,
                    layerId: layer.id,
                  );
              await ref
                  .read(timelinePanelControllerProvider.notifier)
                  ._refreshLayersAndTimelineAfter(
                    'redo delete layer',
                    compositionId,
                  );
            },
            dispose: (ref) =>
                _releaseNativeUndoTokenBestEffort(ref, undoSnapshot),
          ),
        );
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
          selectedCels: const {},
          selectedProperty: () => null,
          selectedGraphProperties: const {},
          selectedGraphChannel: () => null,
          selectedKeyframes: const {},
          keyframeSelectionAnchor: () => null,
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
    await ref
        .read(editorHistoryControllerProvider.notifier)
        .perform(
          CallbackHistoryCommand(
            label: 'Move Layer',
            undo: (ref) => ref
                .read(timelinePanelControllerProvider.notifier)
                .applyLayerMoveToIndex(layerId: layerId, targetIndex: oldIndex),
            redo: (ref) => ref
                .read(timelinePanelControllerProvider.notifier)
                .applyLayerMoveToIndex(
                  layerId: layerId,
                  targetIndex: boundedTargetIndex,
                ),
          ),
        );
  }

  Future<void> applyLayerMoveToIndex({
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
          selectedCels: const {},
          selectedProperty: () => null,
          selectedGraphProperties: const {},
          selectedGraphChannel: () => null,
          selectedKeyframes: const {},
          keyframeSelectionAnchor: () => null,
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
        selectedCels: const {},
        selectedProperty: () => null,
        selectedGraphProperties: const {},
        selectedGraphChannel: () => null,
        selectedKeyframes: const {},
        keyframeSelectionAnchor: () => null,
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
          selectedCels: const {},
          selectedProperty: () => null,
          selectedGraphProperties: const {},
          selectedGraphChannel: () => null,
          selectedKeyframes: const {},
          keyframeSelectionAnchor: () => null,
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
        selectedCels: const {},
        selectedProperty: () => null,
        selectedGraphProperties: const {},
        selectedGraphChannel: () => null,
        selectedKeyframes: const {},
        keyframeSelectionAnchor: () => null,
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
          selectedCels: const {},
          selectedProperty: () => null,
          selectedGraphProperties: const {},
          selectedGraphChannel: () => null,
          selectedKeyframes: const {},
          keyframeSelectionAnchor: () => null,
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
          selectedCels: const {},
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
        selectedCels: const {},
        errorMessage: () => null,
      );
    }
    closePrecomposeDialog();
    return true;
  }

  Future<void> setActiveFrame(int frameIndex) async {
    _scrubActive = false;
    _resumePlaybackAfterScrub = false;
    _playbackResumeFrameGate = null;
    _queuedScrubFrame = null;
    await _commitActiveFrame(frameIndex);
  }

  void beginScrub() {
    if (!_scrubActive) {
      _resumePlaybackAfterScrub = state.playbackActive;
      _scrubRollbackFrame = state.activeFrame;
      _playbackResumeFrameGate = null;
    }
    if (state.playbackActive) {
      setPlaybackActive(false);
    }
    _scrubActive = true;
    _queuedScrubFrame = null;
  }

  void scrubToFrame(int frameIndex) {
    if (state.durationFrames <= 0) {
      return;
    }
    final boundedFrame = frameIndex.clamp(0, state.durationFrames - 1).toInt();
    final compositionId = state.activeCompositionId;
    if (compositionId == null || compositionId <= 0) {
      return;
    }
    if (!_scrubActive) {
      beginScrub();
    }
    if (boundedFrame == state.activeFrame &&
        (_scrubCommitInFlight || _queuedScrubFrame == boundedFrame)) {
      return;
    }
    _queuedScrubFrame = boundedFrame;
    state = state.copyWith(
      activeFrame: boundedFrame,
      activeFrameCommitInFlight: true,
      errorMessage: () => null,
    );
    _pumpScrubCommit();
  }

  void endScrub() {
    _scrubActive = false;
    _pumpScrubCommit();
    _resumePlaybackAfterScrubIfIdle();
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

    if (_playbackTraceEnabled) {
      _logPlaybackTrace(
        'playback.toggle active=$active '
        'active_frame=${state.activeFrame} duration_frames=${state.durationFrames}',
      );
    }

    state = state.copyWith(
      playbackActive: active,
      activeFrameCommitInFlightForPlayback: active,
      previewBackPressureReason: active
          ? PreviewBackPressureReason.renderBusy
          : PreviewBackPressureReason.idle,
      errorMessage: active ? () => null : null,
    );
    if (active) {
      unawaited(_startNativePlayback(compositionId!));
    } else {
      _stopNativePlayback();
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
    if (_playbackTraceEnabled) {
      _logPlaybackTrace(
        'scrub.start from=${state.activeFrame} to=$boundedFrame '
        'composition_id=$compositionId',
      );
    }
    final commitGeneration = ++_activeFrameCommitGeneration;
    state = state.copyWith(activeFrameCommitInFlight: true);
    final scrubStart = _playbackTraceEnabled ? DateTime.now() : null;
    try {
      await _sendActiveFrameToEngine(compositionId, boundedFrame);
      if (commitGeneration == _activeFrameCommitGeneration) {
        state = state.activeCompositionId == compositionId
            ? state.copyWith(
                activeFrame: boundedFrame,
                activeFrameCommitInFlight: false,
                errorMessage: () => null,
              )
            : state.copyWith(activeFrameCommitInFlight: false);
      }
      if (_playbackTraceEnabled && scrubStart != null) {
        _logPlaybackTrace(
          'scrub.end from=${state.activeFrame} to=$boundedFrame '
          'await_ms=${DateTime.now().difference(scrubStart).inMilliseconds}',
        );
      }
      return true;
    } catch (error) {
      if (commitGeneration == _activeFrameCommitGeneration) {
        state = state.copyWith(
          activeFrameCommitInFlight: false,
          errorMessage: () => error.toString(),
        );
      }
      if (_playbackTraceEnabled && scrubStart != null) {
        _logPlaybackTrace('scrub.error to=$boundedFrame error=$error');
      }
      return false;
    }
  }

  Future<void> _sendActiveFrameToEngine(int compositionId, int frameIndex) {
    return ref
        .read(engineServiceProvider.notifier)
        .setActiveFrame(compositionId: compositionId, frameIndex: frameIndex);
  }

  Future<void> _requestPreviewFrameFromEngine(
    int compositionId,
    int frameIndex,
    int generation,
  ) {
    return ref
        .read(engineServiceProvider.notifier)
        .requestPreviewFrame(
          compositionId: compositionId,
          frameIndex: frameIndex,
          generation: generation,
        );
  }

  void _pumpScrubCommit() {
    if (_scrubCommitInFlight) {
      return;
    }
    final stopFuture = _nativePlaybackStopFuture;
    if (stopFuture != null) {
      unawaited(
        stopFuture.whenComplete(() {
          if (!_scrubCommitInFlight && _queuedScrubFrame != null) {
            _pumpScrubCommit();
          }
        }),
      );
      return;
    }
    final frame = _queuedScrubFrame;
    if (frame == null) {
      if (!_scrubActive && state.activeFrameCommitInFlight) {
        state = state.copyWith(activeFrameCommitInFlight: false);
      }
      return;
    }
    final compositionId = state.activeCompositionId;
    if (compositionId == null || compositionId <= 0) {
      _queuedScrubFrame = null;
      _scrubCommitInFlight = false;
      _resumePlaybackAfterScrub = false;
      state = state.copyWith(activeFrameCommitInFlight: false);
      return;
    }

    _queuedScrubFrame = null;
    _scrubCommitInFlight = true;
    final commitGeneration = ++_activeFrameCommitGeneration;
    unawaited(
      _requestPreviewFrameFromEngine(compositionId, frame, commitGeneration)
          .then((_) {
            if (commitGeneration != _activeFrameCommitGeneration) {
              return;
            }
            _scrubRollbackFrame = frame;
            if (state.activeCompositionId == compositionId) {
              state = state.copyWith(errorMessage: () => null);
            }
          })
          .catchError((Object error) {
            if (commitGeneration != _activeFrameCommitGeneration) {
              return;
            }
            final rollbackFrame = _scrubRollbackFrame ?? state.activeFrame;
            _queuedScrubFrame = null;
            _scrubActive = false;
            _resumePlaybackAfterScrub = false;
            state = state.copyWith(
              activeFrame: rollbackFrame,
              activeFrameCommitInFlight: false,
              errorMessage: () => error.toString(),
            );
          })
          .whenComplete(() {
            _scrubCommitInFlight = false;
            if (commitGeneration != _activeFrameCommitGeneration) {
              _queuedScrubFrame = null;
              _scrubActive = false;
              _resumePlaybackAfterScrub = false;
              return;
            }
            if (_queuedScrubFrame != null) {
              _pumpScrubCommit();
              return;
            }
            if (!state.playbackActive) {
              state = state.copyWith(activeFrameCommitInFlight: false);
            }
            _resumePlaybackAfterScrubIfIdle();
          }),
    );
  }

  void _resumePlaybackAfterScrubIfIdle() {
    if (!_resumePlaybackAfterScrub ||
        _scrubActive ||
        _scrubCommitInFlight ||
        _queuedScrubFrame != null) {
      return;
    }
    _resumePlaybackAfterScrub = false;
    if (!state.playbackActive) {
      _playbackResumeFrameGate = state.activeFrame;
      setPlaybackActive(true);
    }
  }

  Future<void> createBlankFrameAtActiveFrame() {
    return _runUndoableActiveRasterFrameCommand(
      label: 'Create Blank Frame',
      command: (engine, compositionId, layerId, frameIndex) =>
          engine.createBlankFrameForUndo(
            compositionId: compositionId,
            layerId: layerId,
            frameIndex: frameIndex,
          ),
    );
  }

  Future<void> duplicateDrawingAtActiveFrame() {
    return _runUndoableActiveRasterFrameCommand(
      label: 'Duplicate Drawing',
      command: (engine, compositionId, layerId, frameIndex) =>
          engine.duplicateDrawingForUndo(
            compositionId: compositionId,
            layerId: layerId,
            frameIndex: frameIndex,
          ),
    );
  }

  Future<void> createFrameReferenceAt({
    required int layerId,
    required int frameIndex,
    required int payloadId,
  }) async {
    final compositionId = state.activeCompositionId;
    if (compositionId == null || compositionId <= 0 || layerId <= 0) {
      return;
    }
    final targetLayer = state.layers.where((layer) => layer.id == layerId);
    if (targetLayer.isEmpty ||
        targetLayer.first.kind != EngineLayerKind.raster ||
        !targetLayer.first.containsFrame(frameIndex)) {
      return;
    }
    try {
      await ref
          .read(engineServiceProvider.notifier)
          .createFrameReference(
            compositionId: compositionId,
            layerId: layerId,
            frameIndex: frameIndex,
            payloadId: payloadId,
          );
    } catch (error) {
      state = state.copyWith(
        errorMessage: () => 'Frame reference command failed: $error',
      );
      return;
    }
    await _refreshTimelineOnly(compositionId);
  }

  Future<void> createFrameReferenceAtActiveFrame(int payloadId) async {
    final layerId = state.activeLayerId;
    if (layerId <= 0) {
      return;
    }
    await createFrameReferenceAt(
      layerId: layerId,
      frameIndex: state.activeFrame,
      payloadId: payloadId,
    );
  }

  Future<void> insertHoldFrameAtActiveFrame() {
    return _runUndoableActiveRasterFrameCommand(
      label: 'Insert Hold Frame',
      command: (engine, compositionId, layerId, frameIndex) =>
          engine.insertHoldFrameForUndo(
            compositionId: compositionId,
            layerId: layerId,
            frameIndex: frameIndex,
          ),
    );
  }

  Future<void> clearExposureAtActiveFrame() {
    return _runUndoableActiveRasterFrameCommand(
      label: 'Clear Exposure',
      command: (engine, compositionId, layerId, frameIndex) =>
          engine.clearExposureForUndo(
            compositionId: compositionId,
            layerId: layerId,
            frameIndex: frameIndex,
          ),
    );
  }

  Future<void> deleteSelection() async {
    if (state.selectedKeyframes.isNotEmpty) {
      await deleteSelectedKeyframes();
      return;
    }
    if (state.selectedCels.isNotEmpty) {
      await deleteSelectedCels();
      return;
    }
    await deleteActiveLayer();
  }

  Future<void> selectCel(
    EngineExposureSpanSnapshot exposure, {
    bool toggle = false,
    bool range = false,
  }) async {
    final compositionId = state.activeCompositionId;
    if (compositionId == null || exposure.compositionId != compositionId) {
      return;
    }
    final layer = state.layers.where((entry) => entry.id == exposure.layerId);
    if (layer.isEmpty || layer.first.kind != EngineLayerKind.raster) {
      return;
    }
    final cel = TimelineCelSelection.fromExposure(exposure);
    Set<TimelineCelSelection> selected;
    if (range) {
      final anchors = state.selectedCels.where(
        (entry) => entry.layerId == cel.layerId,
      );
      final anchor = anchors.isEmpty ? cel : anchors.last;
      final start = anchor.start < cel.start ? anchor.start : cel.start;
      final end = anchor.endExclusive > cel.endExclusive
          ? anchor.endExclusive
          : cel.endExclusive;
      final timeline = state.rasterLayerTimelinesByLayerId[cel.layerId];
      selected = {
        for (final exposure in timeline?.exposures ?? const [])
          if (exposure.start < end && exposure.endExclusive > start)
            TimelineCelSelection.fromExposure(exposure),
      };
    } else if (toggle) {
      selected = Set<TimelineCelSelection>.of(state.selectedCels);
      if (!selected.remove(cel)) {
        selected.add(cel);
      }
    } else {
      selected = {cel};
    }

    try {
      await ref
          .read(engineServiceProvider.notifier)
          .setActiveLayer(
            compositionId: compositionId,
            layerId: exposure.layerId,
          );
    } catch (error) {
      state = state.copyWith(errorMessage: () => 'Select cel failed: $error');
      return;
    }
    if (state.activeCompositionId == compositionId) {
      state = state.copyWith(
        activeLayerId: exposure.layerId,
        selectedLayerIds: const {},
        selectedCels: selected,
        selectedProperty: () => null,
        selectedGraphProperties: const {},
        selectedGraphChannel: () => null,
        selectedKeyframes: const {},
        keyframeSelectionAnchor: () => null,
        errorMessage: () => null,
      );
    }
  }

  Future<void> copySelectedCels() async {
    if (state.selectedKeyframes.isNotEmpty) {
      await copySelectedKeyframes();
      return;
    }
    final cels = _effectiveCelSelection();
    if (cels.isEmpty) {
      state = state.copyWith(
        errorMessage: () => 'Copy cels failed: no cel selected.',
      );
      return;
    }
    state = state.copyWith(
      celClipboard: _sortCelsForTimeline(cels),
      celClipboardAnchorLayerId: _clipboardAnchorLayerId(cels),
      errorMessage: () => null,
    );
  }

  Future<void> pasteCelsAtActiveFrame() async {
    if (state.keyframeClipboard.isNotEmpty) {
      await pasteKeyframesAtActiveFrame();
      return;
    }
    final compositionId = state.activeCompositionId;
    if (compositionId == null || state.celClipboard.isEmpty) {
      return;
    }
    final spans = _buildPasteSpans(state.activeFrame);
    if (spans.isEmpty) {
      state = state.copyWith(
        errorMessage: () => 'Paste cels failed: no valid target.',
      );
      return;
    }
    await _runUndoableRasterCelBatchEdit(
      label: 'Paste Cels',
      compositionId: compositionId,
      operation: EngineRasterCelEditOperation.pasteReference,
      spans: spans,
      clearSelectionOnUndo: true,
    );
  }

  Future<void> deleteSelectedCels() async {
    final compositionId = state.activeCompositionId;
    final selected = state.selectedCels;
    if (compositionId == null || selected.isEmpty) {
      return;
    }
    final spans = _deleteSpansForSelections(selected);
    await _runUndoableRasterCelBatchEdit(
      label: 'Delete Cels',
      compositionId: compositionId,
      operation: EngineRasterCelEditOperation.delete,
      spans: spans,
      clearSelectionAfterCommand: true,
      clearSelectionOnRedo: true,
    );
  }

  Future<void> moveSelectedCelsBy({
    required EngineExposureSpanSnapshot anchorExposure,
    required int frameDelta,
    required int layerDelta,
  }) async {
    final compositionId = state.activeCompositionId;
    if (compositionId == null || (frameDelta == 0 && layerDelta == 0)) {
      return;
    }
    final anchorCel = TimelineCelSelection.fromExposure(anchorExposure);
    final selected = state.selectedCels.contains(anchorCel)
        ? state.selectedCels
        : {anchorCel};
    final spans = _buildMoveSpans(
      selected,
      frameDelta: frameDelta,
      layerDelta: layerDelta,
    );
    if (spans.isEmpty) {
      return;
    }
    await _runUndoableRasterCelBatchEdit(
      label: 'Move Cels',
      compositionId: compositionId,
      operation: EngineRasterCelEditOperation.move,
      spans: spans,
      clearSelectionAfterCommand: true,
      clearSelectionOnUndo: true,
      clearSelectionOnRedo: true,
    );
  }

  Future<void> _runUndoableRasterCelBatchEdit({
    required String label,
    required int compositionId,
    required EngineRasterCelEditOperation operation,
    required List<EngineRasterCelEditSpan> spans,
    bool clearSelectionAfterCommand = false,
    bool clearSelectionOnUndo = false,
    bool clearSelectionOnRedo = false,
  }) async {
    late final Uint8List undoToken;
    try {
      undoToken = await ref
          .read(engineServiceProvider.notifier)
          .batchEditRasterExposuresForUndo(
            compositionId: compositionId,
            operation: operation,
            spans: spans,
          );
    } catch (error) {
      state = state.copyWith(errorMessage: () => 'Cel command failed: $error');
      return;
    }

    if (clearSelectionAfterCommand) {
      _clearSelectedCels();
    }

    try {
      await _refreshTimelineOnly(compositionId);
    } catch (error) {
      state = state.copyWith(
        errorMessage: () => 'Timeline refresh failed after cel command: $error',
      );
      return;
    }

    ref
        .read(editorHistoryControllerProvider.notifier)
        .recordApplied(
          CallbackHistoryCommand(
            label: label,
            undo: (ref) async {
              await ref
                  .read(engineServiceProvider.notifier)
                  .undoFrameCreation(undoToken);
              final controller = ref.read(
                timelinePanelControllerProvider.notifier,
              );
              if (clearSelectionOnUndo) {
                controller._clearSelectedCels();
              }
              await controller._refreshTimelineOnly(compositionId);
            },
            redo: (ref) async {
              await ref
                  .read(engineServiceProvider.notifier)
                  .redoFrameCreation(undoToken);
              final controller = ref.read(
                timelinePanelControllerProvider.notifier,
              );
              if (clearSelectionOnRedo) {
                controller._clearSelectedCels();
              }
              await controller._refreshTimelineOnly(compositionId);
            },
            dispose: (ref) {
              try {
                unawaited(
                  ref
                      .read(engineServiceProvider.notifier)
                      .releaseNativeUndoToken(undoToken)
                      .catchError((Object _) {}),
                );
              } catch (_) {}
            },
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

  Future<void> resizeRasterExposureFrameRange({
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
    late final Uint8List undoToken;
    try {
      undoToken = await ref
          .read(engineServiceProvider.notifier)
          .setRasterExposureFrameRangeForUndo(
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
      return;
    }
    ref
        .read(editorHistoryControllerProvider.notifier)
        .recordApplied(
          CallbackHistoryCommand(
            label: 'Exposure Range',
            undo: (ref) async {
              await ref
                  .read(engineServiceProvider.notifier)
                  .undoFrameCreation(undoToken);
              await ref
                  .read(timelinePanelControllerProvider.notifier)
                  ._refreshTimelineOnly(compositionId);
            },
            redo: (ref) async {
              await ref
                  .read(engineServiceProvider.notifier)
                  .redoFrameCreation(undoToken);
              await ref
                  .read(timelinePanelControllerProvider.notifier)
                  ._refreshTimelineOnly(compositionId);
            },
            dispose: (ref) {
              try {
                unawaited(
                  ref
                      .read(engineServiceProvider.notifier)
                      .releaseNativeUndoToken(undoToken)
                      .catchError((Object _) {}),
                );
              } catch (_) {}
            },
          ),
        );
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
    await ref
        .read(editorHistoryControllerProvider.notifier)
        .perform(
          ValueChangeHistoryCommand<bool>(
            label: 'Layer Visibility',
            before: layer.visible,
            after: !layer.visible,
            apply: (ref, value) => ref
                .read(timelinePanelControllerProvider.notifier)
                .applyLayerVisibility(
                  compositionId: compositionId,
                  layerId: layer.id,
                  visible: value,
                ),
          ),
        );
  }

  Future<void> applyLayerVisibility({
    required int compositionId,
    required int layerId,
    required bool visible,
  }) async {
    try {
      await ref
          .read(engineServiceProvider.notifier)
          .setLayerVisible(
            compositionId: compositionId,
            layerId: layerId,
            visible: visible,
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

  void toggleLayerExpanded(int layerId) {
    if (layerId <= 0) {
      return;
    }
    final next = Set<int>.from(state.expandedLayerIds);
    if (!next.remove(layerId)) {
      next.add(layerId);
    }
    state = state.copyWith(expandedLayerIds: next);
  }

  void revealAnimatedPropertiesForActiveLayer() {
    final layerId = state.activeLayerId;
    if (layerId <= 0) {
      return;
    }
    final groups = state.animatedPropertyGroupsByLayerId[layerId] ?? const [];
    if (groups.isEmpty) {
      return;
    }
    final animatedProperties = timelineAnimatedPropertiesForGroups(
      groups: groups,
    );
    final firstAnimatedProperty = animatedProperties.isEmpty
        ? TimelineTransformPropertyId.position.animatedProperty
        : animatedProperties.first;
    final firstGraphChannel = timelineFirstGraphChannelForProperty(
      layerId: layerId,
      groups: groups,
      propertyId: firstAnimatedProperty,
    );
    final expandedLayerIds = Set<int>.from(state.expandedLayerIds)
      ..add(layerId);
    state = state.copyWith(
      expandedLayerIds: expandedLayerIds,
      selectedProperty: () => TimelineAnimatedPropertySelection(
        layerId: layerId,
        propertyId: firstAnimatedProperty,
      ),
      selectedGraphProperties: {
        TimelineAnimatedPropertySelection(
          layerId: layerId,
          propertyId: firstAnimatedProperty,
        ),
      },
      selectedGraphChannel: () => firstGraphChannel,
      selectedKeyframes: _keyframeSelectionsAtFrame(
        layerId: layerId,
        propertyId: firstAnimatedProperty,
        frameIndex: state.activeFrame,
      ),
      keyframeSelectionAnchor: () => TimelineKeyframeSelection(
        layerId: layerId,
        propertyId: firstAnimatedProperty,
        frameIndex: state.activeFrame,
      ),
      errorMessage: () => null,
    );
  }

  void setViewMode(TimelineViewMode viewMode) {
    if (state.viewMode == viewMode) {
      return;
    }
    state = state.copyWith(viewMode: viewMode, errorMessage: () => null);
  }

  void setGraphView(TimelineGraphView graphView) {
    if (state.graphView == graphView) {
      return;
    }
    state = state.copyWith(graphView: graphView, errorMessage: () => null);
  }

  void setGraphSelectedOnly(bool selectedOnly) {
    if (state.graphSelectedOnly == selectedOnly) {
      return;
    }
    state = state.copyWith(
      graphSelectedOnly: selectedOnly,
      errorMessage: () => null,
    );
  }

  void setGraphSnapToFrames(bool snapToFrames) {
    if (state.graphSnapToFrames == snapToFrames) {
      return;
    }
    state = state.copyWith(
      graphSnapToFrames: snapToFrames,
      errorMessage: () => null,
    );
  }

  void toggleGraphChannelVisibility(TimelineGraphChannelAddress address) {
    final hidden = Set<TimelineGraphChannelAddress>.from(
      state.hiddenGraphChannels,
    );
    if (!hidden.add(address)) {
      hidden.remove(address);
    }
    state = state.copyWith(
      hiddenGraphChannels: hidden,
      errorMessage: () => null,
    );
  }

  void showAllGraphChannels() {
    if (state.hiddenGraphChannels.isEmpty) {
      return;
    }
    state = state.copyWith(
      hiddenGraphChannels: const <TimelineGraphChannelAddress>{},
      errorMessage: () => null,
    );
  }

  void selectProperty({
    required int layerId,
    required TimelineAnimatedPropertyId propertyId,
    bool toggle = false,
  }) {
    if (!state.layers.any((layer) => layer.id == layerId)) {
      return;
    }
    final selection = TimelineAnimatedPropertySelection(
      layerId: layerId,
      propertyId: propertyId,
    );
    final nextGraphProperties = _nextGraphPropertySelection(
      selection,
      toggle: toggle,
    );
    final nextProperty = nextGraphProperties.isEmpty
        ? null
        : nextGraphProperties.contains(selection)
        ? selection
        : state.selectedProperty != null &&
              nextGraphProperties.contains(state.selectedProperty)
        ? state.selectedProperty
        : nextGraphProperties.last;
    final graphChannel = _resolveGraphChannelForProperty(nextProperty);
    state = state.copyWith(
      selectedProperty: () => nextProperty,
      selectedGraphProperties: nextGraphProperties,
      selectedGraphChannel: () => graphChannel,
      selectedKeyframes: const {},
      keyframeSelectionAnchor: () => null,
      errorMessage: () => null,
    );
  }

  Future<void> togglePropertyAnimationForLayer({
    required EngineLayerSnapshot layer,
    required TimelineTransformPropertyId propertyId,
  }) async {
    await toggleAnimatedPropertyForLayer(
      layer: layer,
      propertyId: propertyId.animatedProperty,
    );
  }

  Future<void> toggleAnimatedPropertyForLayer({
    required EngineLayerSnapshot layer,
    required TimelineAnimatedPropertyId propertyId,
  }) async {
    final compositionId = _activeCompositionIdForLayer(layer);
    if (compositionId == null || layer.locked) {
      return;
    }
    final before = _capturePropertyChannelSnapshots(layer.id, propertyId);
    final transformProperty = propertyId.transformProperty;
    if (before.isEmpty && transformProperty == null) {
      state = state.copyWith(
        errorMessage: () =>
            'Effect animation needs an existing animated channel.',
      );
      return;
    }
    if (state.activeLayerId != layer.id) {
      await selectLayer(layer);
    }
    try {
      if (before.isEmpty && transformProperty != null) {
        for (
          var componentIndex = 0;
          componentIndex < transformProperty.componentCount;
          componentIndex += 1
        ) {
          await ref
              .read(engineServiceProvider.notifier)
              .togglePropertyAnimation(
                compositionId: compositionId,
                layerId: layer.id,
                domain: propertyId.domain,
                slotIndex: propertyId.slotIndex,
                componentIndex: componentIndex,
              );
        }
      } else {
        for (final channel in before) {
          await ref
              .read(engineServiceProvider.notifier)
              .togglePropertyAnimation(
                compositionId: compositionId,
                layerId: layer.id,
                domain: propertyId.domain,
                slotIndex: propertyId.slotIndex,
                componentIndex: channel.componentIndex,
              );
        }
      }
    } catch (error) {
      state = state.copyWith(
        errorMessage: () => 'Property animation command failed: $error',
      );
      return;
    }
    await _refreshTimelineOnly(compositionId);
    final after = _capturePropertyChannelSnapshots(layer.id, propertyId);
    ref
        .read(editorHistoryControllerProvider.notifier)
        .recordApplied(
          CallbackHistoryCommand(
            label: before.isEmpty ? 'Enable Animation' : 'Disable Animation',
            undo: (ref) => ref
                .read(timelinePanelControllerProvider.notifier)
                ._applyChannelSnapshots(
                  compositionId,
                  before,
                  touchedProperties: {
                    TimelineAnimatedPropertySelection(
                      layerId: layer.id,
                      propertyId: propertyId,
                    ),
                  },
                ),
            redo: (ref) => ref
                .read(timelinePanelControllerProvider.notifier)
                ._applyChannelSnapshots(
                  compositionId,
                  after,
                  touchedProperties: {
                    TimelineAnimatedPropertySelection(
                      layerId: layer.id,
                      propertyId: propertyId,
                    ),
                  },
                ),
          ),
        );
    state = state.copyWith(
      selectedProperty: after.isEmpty
          ? () => null
          : () => TimelineAnimatedPropertySelection(
              layerId: layer.id,
              propertyId: propertyId,
            ),
      selectedGraphProperties: after.isEmpty
          ? const {}
          : {
              TimelineAnimatedPropertySelection(
                layerId: layer.id,
                propertyId: propertyId,
              ),
            },
      selectedGraphChannel: after.isEmpty
          ? () => null
          : () => _resolveGraphChannelForProperty(
              TimelineAnimatedPropertySelection(
                layerId: layer.id,
                propertyId: propertyId,
              ),
            ),
      selectedKeyframes: after.isEmpty
          ? const {}
          : _keyframeSelectionsAtFrame(
              layerId: layer.id,
              propertyId: propertyId,
              frameIndex: state.activeFrame,
            ),
      keyframeSelectionAnchor: after.isEmpty
          ? () => null
          : () => TimelineKeyframeSelection(
              layerId: layer.id,
              propertyId: propertyId,
              frameIndex: state.activeFrame,
            ),
      errorMessage: () => null,
    );
  }

  Future<void> toggleSelectedPropertyKeyAtCurrentFrame() async {
    final selection = state.selectedProperty;
    if (selection == null) {
      return;
    }
    final layer = _layerById(selection.layerId);
    if (layer == null) {
      return;
    }
    await togglePropertyKeyAtCurrentFrame(
      layer: layer,
      propertyId: selection.propertyId,
    );
  }

  Future<void> togglePropertyKeyAtCurrentFrame({
    required EngineLayerSnapshot layer,
    required TimelineAnimatedPropertyId propertyId,
  }) async {
    final compositionId = _activeCompositionIdForLayer(layer);
    if (compositionId == null || layer.locked) {
      return;
    }
    final groups = state.animatedPropertyGroupsByLayerId[layer.id] ?? const [];
    final operationFrame = state.activeFrame;
    final beforeSelection = state.selectedKeyframes;
    final beforeAnchor = state.keyframeSelectionAnchor;
    final beforeProperty = state.selectedProperty;
    final wasDelete = timelinePropertyHasKeyAtFrame(
      groups: groups,
      propertyId: propertyId,
      frameIndex: operationFrame,
    );
    final operationSelection = _keyframeSelectionsAtFrame(
      layerId: layer.id,
      propertyId: propertyId,
      frameIndex: operationFrame,
    );
    if (!timelinePropertyIsAnimated(groups: groups, propertyId: propertyId)) {
      final transformProperty = propertyId.transformProperty;
      if (transformProperty == null) {
        state = state.copyWith(
          errorMessage: () =>
              'Effect keyframe creation needs an existing animated channel.',
        );
        return;
      }
      await togglePropertyAnimationForLayer(
        layer: layer,
        propertyId: transformProperty,
      );
      return;
    }
    final before = _capturePropertyChannelSnapshots(layer.id, propertyId);
    final frames = [state.activeFrame];
    final existingChannels = before;
    try {
      if (timelinePropertyHasKeyAtFrame(
        groups: groups,
        propertyId: propertyId,
        frameIndex: state.activeFrame,
      )) {
        for (final channel in existingChannels) {
          await ref
              .read(engineServiceProvider.notifier)
              .deletePropertyKeyframes(
                compositionId: compositionId,
                layerId: channel.layerId,
                domain: channel.propertyId.domain,
                slotIndex: channel.propertyId.slotIndex,
                componentIndex: channel.componentIndex,
                frames: frames,
              );
        }
      } else {
        for (final channel in existingChannels) {
          await ref
              .read(engineServiceProvider.notifier)
              .setPropertyKeyframe(
                compositionId: compositionId,
                layerId: channel.layerId,
                domain: channel.propertyId.domain,
                slotIndex: channel.propertyId.slotIndex,
                componentIndex: channel.componentIndex,
                frameIndex: state.activeFrame,
                value: _propertyComponentValueAtActiveFrame(
                  layer,
                  propertyId,
                  channel.componentIndex,
                ),
              );
        }
      }
    } catch (error) {
      state = state.copyWith(
        errorMessage: () => 'Keyframe command failed: $error',
      );
      return;
    }
    await _refreshTimelineOnly(compositionId);
    final after = _capturePropertyChannelSnapshots(layer.id, propertyId);
    final afterSelection = _keyframeSelectionsAtFrame(
      layerId: layer.id,
      propertyId: propertyId,
      frameIndex: state.activeFrame,
    );
    final afterAnchor = afterSelection.isEmpty
        ? null
        : TimelineKeyframeSelection(
            layerId: layer.id,
            propertyId: propertyId,
            frameIndex: state.activeFrame,
          );
    final afterProperty = afterSelection.isEmpty
        ? null
        : TimelineAnimatedPropertySelection(
            layerId: layer.id,
            propertyId: propertyId,
          );
    ref
        .read(editorHistoryControllerProvider.notifier)
        .recordApplied(
          CallbackHistoryCommand(
            label: wasDelete ? 'Delete Keyframe' : 'Add Keyframe',
            undo: (ref) async {
              await ref
                  .read(timelinePanelControllerProvider.notifier)
                  ._applyChannelSnapshots(
                    compositionId,
                    before,
                    touchedProperties: {
                      TimelineAnimatedPropertySelection(
                        layerId: layer.id,
                        propertyId: propertyId,
                      ),
                    },
                  );
              if (wasDelete) {
                ref
                    .read(timelinePanelControllerProvider.notifier)
                    .replaceSelectedKeyframes(
                      operationSelection,
                      anchor: operationSelection.isEmpty
                          ? null
                          : TimelineKeyframeSelection(
                              layerId: layer.id,
                              propertyId: propertyId,
                              frameIndex: operationFrame,
                            ),
                      selectedProperty: operationSelection.isEmpty
                          ? null
                          : TimelineAnimatedPropertySelection(
                              layerId: layer.id,
                              propertyId: propertyId,
                            ),
                    );
                return;
              }
              ref
                  .read(timelinePanelControllerProvider.notifier)
                  .replaceSelectedKeyframes(
                    beforeSelection,
                    anchor: beforeAnchor,
                    selectedProperty: beforeProperty,
                  );
            },
            redo: (ref) async {
              await ref
                  .read(timelinePanelControllerProvider.notifier)
                  ._applyChannelSnapshots(
                    compositionId,
                    after,
                    touchedProperties: {
                      TimelineAnimatedPropertySelection(
                        layerId: layer.id,
                        propertyId: propertyId,
                      ),
                    },
                  );
              if (wasDelete) {
                ref
                    .read(timelinePanelControllerProvider.notifier)
                    .replaceSelectedKeyframes(
                      const {},
                      anchor: null,
                      selectedProperty: null,
                    );
                return;
              }
              ref
                  .read(timelinePanelControllerProvider.notifier)
                  .replaceSelectedKeyframes(
                    afterSelection,
                    anchor: afterAnchor,
                    selectedProperty: afterProperty,
                  );
            },
          ),
        );
    state = state.copyWith(
      selectedProperty: () => TimelineAnimatedPropertySelection(
        layerId: layer.id,
        propertyId: propertyId,
      ),
      selectedGraphProperties: {
        TimelineAnimatedPropertySelection(
          layerId: layer.id,
          propertyId: propertyId,
        ),
      },
      selectedKeyframes: _keyframeSelectionsAtFrame(
        layerId: layer.id,
        propertyId: propertyId,
        frameIndex: state.activeFrame,
      ),
      keyframeSelectionAnchor: () => TimelineKeyframeSelection(
        layerId: layer.id,
        propertyId: propertyId,
        frameIndex: state.activeFrame,
      ),
      errorMessage: () => null,
    );
  }

  Future<void> jumpToPreviousKeyframe() async {
    await _jumpToAdjacentKeyframe(direction: -1);
  }

  Future<void> jumpToNextKeyframe() async {
    await _jumpToAdjacentKeyframe(direction: 1);
  }

  Future<void> jumpToPropertyKeyframe({
    required int layerId,
    required TimelineAnimatedPropertyId propertyId,
    required int direction,
  }) async {
    await _jumpToAdjacentKeyframe(
      direction: direction,
      propertySelection: TimelineAnimatedPropertySelection(
        layerId: layerId,
        propertyId: propertyId,
      ),
    );
  }

  Future<void> selectKeyframe({
    required EngineLayerSnapshot layer,
    required TimelineAnimatedPropertyId propertyId,
    TimelineGraphChannelAddress? channelAddress,
    int? frameIndex,
    int? timeUnits,
    bool toggle = false,
    bool additive = false,
    bool range = false,
  }) async {
    final resolvedTimeUnits = timeUnits ?? _frameIndexToTimeUnits(frameIndex!);
    if (state.activeLayerId != layer.id) {
      await selectLayer(layer);
    }
    final selectedKey = TimelineKeyframeSelection(
      layerId: layer.id,
      propertyId: propertyId,
      timeUnits: resolvedTimeUnits,
    );
    final nextSelection = range
        ? _keyframeRangeSelection(selectedKey)
        : additive || toggle
        ? Set<TimelineKeyframeSelection>.from(state.selectedKeyframes)
        : <TimelineKeyframeSelection>{};
    if (!range) {
      if (toggle && nextSelection.contains(selectedKey)) {
        nextSelection.remove(selectedKey);
      } else {
        nextSelection.add(selectedKey);
      }
    }
    final selectedGraphChannel =
        channelAddress ??
        _resolveGraphChannelForProperty(
          TimelineAnimatedPropertySelection(
            layerId: layer.id,
            propertyId: propertyId,
          ),
        );
    final selectedGraphProperties = _graphPropertiesFromKeyframeSelections(
      nextSelection,
    );
    state = state.copyWith(
      selectedProperty: () => TimelineAnimatedPropertySelection(
        layerId: layer.id,
        propertyId: propertyId,
      ),
      selectedGraphProperties: selectedGraphProperties,
      selectedGraphChannel: () => selectedGraphChannel,
      selectedKeyframes: nextSelection,
      keyframeSelectionAnchor: () =>
          toggle && nextSelection.isEmpty ? null : selectedKey,
      selectedCels: const {},
      errorMessage: () => null,
    );
    if (state.activeFrame != selectedKey.frameIndex) {
      await setActiveFrame(selectedKey.frameIndex);
    }
  }

  void replaceSelectedKeyframes(
    Set<TimelineKeyframeSelection> selection, {
    TimelineKeyframeSelection? anchor,
    TimelineAnimatedPropertySelection? selectedProperty,
    TimelineGraphChannelAddress? selectedGraphChannel,
  }) {
    final nextProperty =
        selectedProperty ??
        (selection.isEmpty ? null : _propertySelectionFrom(selection.first));
    final nextGraphProperties = _graphPropertiesFromKeyframeSelections(
      selection,
      fallback: nextProperty,
    );
    state = state.copyWith(
      selectedProperty: () => nextProperty,
      selectedGraphProperties: nextGraphProperties,
      selectedGraphChannel: () =>
          selectedGraphChannel ?? _resolveGraphChannelForProperty(nextProperty),
      selectedKeyframes: selection,
      keyframeSelectionAnchor: () => anchor ?? _selectionAnchorFrom(selection),
      selectedCels: const {},
      errorMessage: () => null,
    );
  }

  Future<void> moveSelectedKeyframesBy(int frameDelta) async {
    await moveSelectedKeyframesByTimeUnits(
      frameDelta * engineAnimationTimeUnitsPerFrame,
    );
  }

  Future<void> moveSelectedKeyframesByTimeUnits(int timeDeltaUnits) async {
    if (timeDeltaUnits == 0 || state.selectedKeyframes.isEmpty) {
      return;
    }
    final compositionId = state.activeCompositionId;
    if (compositionId == null || compositionId <= 0) {
      return;
    }
    final grouped = _selectedKeyframesByProperty();
    if (grouped.isEmpty) {
      return;
    }
    final beforeSelection = state.selectedKeyframes;
    final beforeAnchor = state.keyframeSelectionAnchor;
    final beforeProperty = state.selectedProperty;
    final before = _captureSelectedKeyChannelSnapshots(state.selectedKeyframes);
    try {
      for (final entry in grouped.entries) {
        final propertySelection = entry.key;
        final layer = _layerById(propertySelection.layerId);
        if (layer == null || layer.locked) {
          continue;
        }
        final channels = _capturePropertyChannelSnapshots(
          propertySelection.layerId,
          propertySelection.propertyId,
        );
        final keyTimes = entry.value.toList()..sort();
        for (final channel in channels) {
          await ref
              .read(engineServiceProvider.notifier)
              .movePropertyKeyframes(
                compositionId: compositionId,
                layerId: channel.layerId,
                domain: channel.propertyId.domain,
                slotIndex: channel.propertyId.slotIndex,
                componentIndex: channel.componentIndex,
                timeUnits: keyTimes,
                timeDeltaUnits: timeDeltaUnits,
              );
        }
      }
    } catch (error) {
      state = state.copyWith(
        errorMessage: () => 'Move keyframes failed: $error',
      );
      return;
    }
    await _refreshTimelineOnly(compositionId);
    final movedSelection = {
      for (final selection in state.selectedKeyframes)
        TimelineKeyframeSelection(
          layerId: selection.layerId,
          propertyId: selection.propertyId,
          timeUnits: selection.timeUnits + timeDeltaUnits,
        ),
    };
    final afterAnchor = _shiftRetainedSelectionAnchor(
      timeDeltaUnits: timeDeltaUnits,
    );
    final after = _captureSelectedKeyChannelSnapshots(movedSelection);
    ref
        .read(editorHistoryControllerProvider.notifier)
        .recordApplied(
          CallbackHistoryCommand(
            label: 'Move Keyframes',
            undo: (ref) async {
              await ref
                  .read(timelinePanelControllerProvider.notifier)
                  ._applyChannelSnapshots(
                    compositionId,
                    before,
                    touchedProperties: grouped.keys.toSet(),
                  );
              ref
                  .read(timelinePanelControllerProvider.notifier)
                  .replaceSelectedKeyframes(
                    beforeSelection,
                    anchor: beforeAnchor,
                    selectedProperty: beforeProperty,
                  );
            },
            redo: (ref) async {
              await ref
                  .read(timelinePanelControllerProvider.notifier)
                  ._applyChannelSnapshots(
                    compositionId,
                    after,
                    touchedProperties: grouped.keys.toSet(),
                  );
              ref
                  .read(timelinePanelControllerProvider.notifier)
                  .replaceSelectedKeyframes(
                    movedSelection,
                    anchor: afterAnchor,
                    selectedProperty: beforeProperty,
                  );
            },
          ),
        );
    state = state.copyWith(
      selectedKeyframes: movedSelection,
      keyframeSelectionAnchor: () => afterAnchor,
    );
  }

  Future<void> deleteSelectedKeyframes() async {
    if (state.selectedKeyframes.isEmpty) {
      return;
    }
    final compositionId = state.activeCompositionId;
    if (compositionId == null || compositionId <= 0) {
      return;
    }
    final grouped = _selectedKeyframesByProperty();
    final beforeSelection = state.selectedKeyframes;
    final beforeAnchor = state.keyframeSelectionAnchor;
    final beforeProperty = state.selectedProperty;
    final before = _captureSelectedKeyChannelSnapshots(state.selectedKeyframes);
    try {
      for (final entry in grouped.entries) {
        final propertySelection = entry.key;
        final channels = _capturePropertyChannelSnapshots(
          propertySelection.layerId,
          propertySelection.propertyId,
        );
        final keyTimes = entry.value.toList()..sort();
        for (final channel in channels) {
          await ref
              .read(engineServiceProvider.notifier)
              .deletePropertyKeyframes(
                compositionId: compositionId,
                layerId: channel.layerId,
                domain: channel.propertyId.domain,
                slotIndex: channel.propertyId.slotIndex,
                componentIndex: channel.componentIndex,
                timeUnits: keyTimes,
              );
        }
      }
    } catch (error) {
      state = state.copyWith(
        errorMessage: () => 'Delete keyframes failed: $error',
      );
      return;
    }
    await _refreshTimelineOnly(compositionId);
    final after = _captureSelectedKeyChannelSnapshots(const {});
    ref
        .read(editorHistoryControllerProvider.notifier)
        .recordApplied(
          CallbackHistoryCommand(
            label: 'Delete Keyframes',
            undo: (ref) async {
              await ref
                  .read(timelinePanelControllerProvider.notifier)
                  ._applyChannelSnapshots(
                    compositionId,
                    before,
                    touchedProperties: grouped.keys.toSet(),
                  );
              ref
                  .read(timelinePanelControllerProvider.notifier)
                  .replaceSelectedKeyframes(
                    beforeSelection,
                    anchor: beforeAnchor,
                    selectedProperty: beforeProperty,
                  );
            },
            redo: (ref) async {
              await ref
                  .read(timelinePanelControllerProvider.notifier)
                  ._applyChannelSnapshots(
                    compositionId,
                    after,
                    touchedProperties: grouped.keys.toSet(),
                  );
              ref
                  .read(timelinePanelControllerProvider.notifier)
                  .replaceSelectedKeyframes(
                    const {},
                    anchor: null,
                    selectedProperty: null,
                  );
            },
          ),
        );
    state = state.copyWith(
      selectedKeyframes: const {},
      keyframeSelectionAnchor: () => null,
      errorMessage: () => null,
    );
  }

  Future<void> copySelectedKeyframes() async {
    if (state.selectedKeyframes.isEmpty) {
      return;
    }
    state = state.copyWith(
      keyframeClipboard: _clipboardFromSelectedKeyframes(
        state.selectedKeyframes,
      ),
      errorMessage: () => null,
    );
  }

  Future<void> pasteKeyframesAtActiveFrame() async {
    await _pasteClipboardKeyframes(
      clipboard: state.keyframeClipboard,
      anchorFrame: state.activeFrame,
      label: 'Paste Keyframes',
    );
  }

  Future<void> duplicateSelectedKeyframes() async {
    if (state.selectedKeyframes.isEmpty) {
      return;
    }
    final clipboard = _clipboardFromSelectedKeyframes(state.selectedKeyframes);
    if (clipboard.isEmpty) {
      return;
    }
    var minFrame = clipboard.first.keyframe.frameIndex;
    var maxFrame = clipboard.first.keyframe.frameIndex;
    for (final entry in clipboard) {
      if (entry.keyframe.frameIndex < minFrame) {
        minFrame = entry.keyframe.frameIndex;
      }
      if (entry.keyframe.frameIndex > maxFrame) {
        maxFrame = entry.keyframe.frameIndex;
      }
    }
    await _pasteClipboardKeyframes(
      clipboard: clipboard,
      anchorFrame: minFrame + (maxFrame - minFrame + 1),
      label: 'Duplicate Keyframes',
    );
  }

  Future<void> transformSelectedGraphKeyframes({
    required Map<TimelineGraphChannelAddress, double> valueDeltaByChannel,
    int frameDelta = 0,
    int timeDeltaUnits = 0,
  }) async {
    if (state.selectedKeyframes.isEmpty) {
      return;
    }
    final resolvedTimeDeltaUnits = timeDeltaUnits != 0
        ? timeDeltaUnits
        : frameDelta * engineAnimationTimeUnitsPerFrame;
    final compositionId = state.activeCompositionId;
    if (compositionId == null || compositionId <= 0) {
      return;
    }
    final touchedProperties = {
      for (final selection in state.selectedKeyframes)
        TimelineAnimatedPropertySelection(
          layerId: selection.layerId,
          propertyId: selection.propertyId,
        ),
      for (final address in valueDeltaByChannel.keys)
        TimelineAnimatedPropertySelection(
          layerId: address.layerId,
          propertyId: address.propertyId,
        ),
    };
    if (touchedProperties.isEmpty) {
      return;
    }
    final desired = _cloneChannelSnapshots(
      _captureSnapshotsForProperties(touchedProperties),
    );
    final selectedFramesByProperty = _selectedKeyframesByProperty();
    for (final channel in desired) {
      final propertySelection = TimelineAnimatedPropertySelection(
        layerId: channel.layerId,
        propertyId: channel.propertyId,
      );
      final selectedFrames = selectedFramesByProperty[propertySelection];
      if (selectedFrames == null || selectedFrames.isEmpty) {
        continue;
      }
      final valueDelta = valueDeltaByChannel[channel.graphAddress];
      if ((valueDelta == null || valueDelta == 0.0) &&
          resolvedTimeDeltaUnits == 0) {
        continue;
      }
      final currentKeyframes = List<EngineAnimationKeyframeSnapshot>.from(
        channel.keyframes,
      );
      channel.keyframes
        ..clear()
        ..addAll(
          [
            for (final keyframe in currentKeyframes)
              selectedFrames.contains(keyframe.timeUnits)
                  ? EngineAnimationKeyframeSnapshot(
                      compositionId: keyframe.compositionId,
                      layerId: keyframe.layerId,
                      domain: keyframe.domain,
                      slotIndex: keyframe.slotIndex,
                      componentIndex: keyframe.componentIndex,
                      timeUnits: keyframe.timeUnits + resolvedTimeDeltaUnits,
                      value: keyframe.value + (valueDelta ?? 0.0),
                      interpolation: keyframe.interpolation,
                      inTangentMode: keyframe.inTangentMode,
                      outTangentMode: keyframe.outTangentMode,
                      inTangentSlope: keyframe.inTangentSlope,
                      outTangentSlope: keyframe.outTangentSlope,
                    )
                  : _copyKeyframe(keyframe),
          ]..sort((left, right) => left.timeUnits.compareTo(right.timeUnits)),
        );
      if (!_channelKeyframesValid(
        keyframes: channel.keyframes,
        durationFrames: state.durationFrames,
      )) {
        state = state.copyWith(
          errorMessage: () => 'Graph edit failed: invalid keyframe target.',
        );
        return;
      }
    }

    final nextSelection = {
      for (final selection in state.selectedKeyframes)
        TimelineKeyframeSelection(
          layerId: selection.layerId,
          propertyId: selection.propertyId,
          timeUnits: selection.timeUnits + resolvedTimeDeltaUnits,
        ),
    };
    await _commitChannelSnapshotEdit(
      compositionId: compositionId,
      label: 'Edit Graph Keys',
      touchedProperties: touchedProperties,
      desired: desired,
      nextSelection: nextSelection,
    );
  }

  Future<void> setGraphKeyframeTangents({
    required TimelineGraphChannelAddress channelAddress,
    int? frameIndex,
    int? timeUnits,
    required EngineAnimationTangentMode inTangentMode,
    required EngineAnimationTangentMode outTangentMode,
    required double inTangentSlope,
    required double outTangentSlope,
  }) async {
    final resolvedTimeUnits = timeUnits ?? _frameIndexToTimeUnits(frameIndex!);
    final compositionId = state.activeCompositionId;
    if (compositionId == null || compositionId <= 0) {
      return;
    }
    final touchedProperties = {
      TimelineAnimatedPropertySelection(
        layerId: channelAddress.layerId,
        propertyId: channelAddress.propertyId,
      ),
    };
    final desired = _cloneChannelSnapshots(
      _captureSnapshotsForProperties(touchedProperties),
    );
    var updated = false;
    for (final channel in desired) {
      if (channel.graphAddress != channelAddress) {
        continue;
      }
      final currentKeyframes = List<EngineAnimationKeyframeSnapshot>.from(
        channel.keyframes,
      );
      final nextKeyframes = <EngineAnimationKeyframeSnapshot>[];
      var channelUpdated = false;
      for (final keyframe in currentKeyframes) {
        if (keyframe.timeUnits == resolvedTimeUnits) {
          channelUpdated = true;
          nextKeyframes.add(
            EngineAnimationKeyframeSnapshot(
              compositionId: keyframe.compositionId,
              layerId: keyframe.layerId,
              domain: keyframe.domain,
              slotIndex: keyframe.slotIndex,
              componentIndex: keyframe.componentIndex,
              timeUnits: keyframe.timeUnits,
              value: keyframe.value,
              interpolation: EngineAnimationInterpolationMode.manualBezier,
              inTangentMode: inTangentMode,
              outTangentMode: outTangentMode,
              inTangentSlope: inTangentSlope,
              outTangentSlope: outTangentSlope,
            ),
          );
        } else {
          nextKeyframes.add(_copyKeyframe(keyframe));
        }
      }
      if (channelUpdated) {
        updated = true;
      }
      channel.keyframes
        ..clear()
        ..addAll(nextKeyframes);
    }
    if (!updated) {
      return;
    }
    await _commitChannelSnapshotEdit(
      compositionId: compositionId,
      label: 'Edit Keyframe Tangents',
      touchedProperties: touchedProperties,
      desired: desired,
    );
  }

  Future<void> applyInterpolationPresetToSelectedKeyframes(
    TimelineGraphInterpolationPreset preset,
  ) async {
    if (state.selectedKeyframes.isEmpty) {
      return;
    }
    final compositionId = state.activeCompositionId;
    if (compositionId == null || compositionId <= 0) {
      return;
    }
    final touchedProperties = {
      for (final selection in state.selectedKeyframes)
        TimelineAnimatedPropertySelection(
          layerId: selection.layerId,
          propertyId: selection.propertyId,
        ),
    };
    final desired = _cloneChannelSnapshots(
      _captureSnapshotsForProperties(touchedProperties),
    );
    final selectedFramesByProperty = _selectedKeyframesByProperty();
    for (final channel in desired) {
      final propertySelection = TimelineAnimatedPropertySelection(
        layerId: channel.layerId,
        propertyId: channel.propertyId,
      );
      final selectedFrames = selectedFramesByProperty[propertySelection];
      if (selectedFrames == null || selectedFrames.isEmpty) {
        continue;
      }
      final nextKeyframes = _applyInterpolationPresetToChannel(
        channel.keyframes,
        selectedTimeUnits: selectedFrames,
        preset: preset,
      );
      channel.keyframes
        ..clear()
        ..addAll(nextKeyframes);
    }
    await _commitChannelSnapshotEdit(
      compositionId: compositionId,
      label: 'Graph Interpolation',
      touchedProperties: touchedProperties,
      desired: desired,
    );
  }

  Future<void> setInterpolationModeForSelectedKeyframes(
    EngineAnimationInterpolationMode interpolation,
  ) async {
    if (state.selectedKeyframes.isEmpty) {
      return;
    }
    final compositionId = state.activeCompositionId;
    if (compositionId == null || compositionId <= 0) {
      return;
    }
    final touchedProperties = {
      for (final selection in state.selectedKeyframes)
        TimelineAnimatedPropertySelection(
          layerId: selection.layerId,
          propertyId: selection.propertyId,
        ),
    };
    final desired = _cloneChannelSnapshots(
      _captureSnapshotsForProperties(touchedProperties),
    );
    final selectedFramesByProperty = _selectedKeyframesByProperty();
    for (final channel in desired) {
      final propertySelection = TimelineAnimatedPropertySelection(
        layerId: channel.layerId,
        propertyId: channel.propertyId,
      );
      final selectedFrames = selectedFramesByProperty[propertySelection];
      if (selectedFrames == null || selectedFrames.isEmpty) {
        continue;
      }
      final nextKeyframes = _setInterpolationModeOnChannel(
        channel.keyframes,
        selectedTimeUnits: selectedFrames,
        interpolation: interpolation,
      );
      channel.keyframes
        ..clear()
        ..addAll(nextKeyframes);
    }
    await _commitChannelSnapshotEdit(
      compositionId: compositionId,
      label: 'Set Keyframe Interpolation',
      touchedProperties: touchedProperties,
      desired: desired,
    );
  }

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

  TimelineAnimatedPropertySelection? _retainedSelectedProperty(
    Set<int> availableLayerIds,
  ) {
    final selectedProperty = state.selectedProperty;
    if (selectedProperty == null ||
        !availableLayerIds.contains(selectedProperty.layerId)) {
      return null;
    }
    return selectedProperty;
  }

  Set<TimelineAnimatedPropertySelection> _retainedSelectedGraphProperties(
    Set<int> availableLayerIds,
  ) {
    final retained = {
      for (final selection in state.selectedGraphProperties)
        if (availableLayerIds.contains(selection.layerId)) selection,
    };
    final selectedProperty = _retainedSelectedProperty(availableLayerIds);
    if (selectedProperty != null) {
      retained.add(selectedProperty);
    }
    return retained;
  }

  TimelineGraphChannelAddress? _retainedSelectedGraphChannel(
    Set<int> availableLayerIds,
  ) {
    final selectedGraphChannel = state.selectedGraphChannel;
    if (selectedGraphChannel == null ||
        !availableLayerIds.contains(selectedGraphChannel.layerId) ||
        !_graphChannelExistsInState(selectedGraphChannel)) {
      return _resolveGraphChannelForProperty(
        _retainedSelectedProperty(availableLayerIds),
      );
    }
    return selectedGraphChannel;
  }

  Set<TimelineAnimatedPropertySelection> _nextGraphPropertySelection(
    TimelineAnimatedPropertySelection selection, {
    required bool toggle,
  }) {
    final next = toggle
        ? Set<TimelineAnimatedPropertySelection>.of(
            state.selectedGraphProperties,
          )
        : <TimelineAnimatedPropertySelection>{};
    if (toggle && next.contains(selection)) {
      next.remove(selection);
    } else {
      next.add(selection);
    }
    return next;
  }

  Set<TimelineAnimatedPropertySelection> _graphPropertiesFromKeyframeSelections(
    Set<TimelineKeyframeSelection> selection, {
    TimelineAnimatedPropertySelection? fallback,
  }) {
    final built = {
      for (final keyframe in selection) _propertySelectionFrom(keyframe),
    };
    if (built.isEmpty && fallback != null) {
      built.add(fallback);
    }
    return built;
  }

  Set<TimelineKeyframeSelection> _retainedSelectedKeyframes(
    Set<int> availableLayerIds,
  ) {
    final retained = <TimelineKeyframeSelection>{};
    for (final selection in state.selectedKeyframes) {
      if (!availableLayerIds.contains(selection.layerId)) {
        continue;
      }
      final groups =
          state.animatedPropertyGroupsByLayerId[selection.layerId] ?? const [];
      if (!timelinePropertyHasKeyAtTime(
        groups: groups,
        propertyId: selection.propertyId,
        timeUnits: selection.timeUnits,
      )) {
        continue;
      }
      retained.add(selection);
    }
    return retained;
  }

  TimelineKeyframeSelection? _retainedKeyframeSelectionAnchor(
    Set<int> availableLayerIds,
  ) {
    final anchor = state.keyframeSelectionAnchor;
    if (anchor == null || !availableLayerIds.contains(anchor.layerId)) {
      return _selectionAnchorFrom(
        _retainedSelectedKeyframes(availableLayerIds),
      );
    }
    final groups =
        state.animatedPropertyGroupsByLayerId[anchor.layerId] ?? const [];
    if (!timelinePropertyHasKeyAtTime(
      groups: groups,
      propertyId: anchor.propertyId,
      timeUnits: anchor.timeUnits,
    )) {
      return _selectionAnchorFrom(
        _retainedSelectedKeyframes(availableLayerIds),
      );
    }
    return anchor;
  }

  EngineLayerSnapshot? _layerById(int layerId) {
    for (final layer in state.layers) {
      if (layer.id == layerId) {
        return layer;
      }
    }
    return null;
  }

  Set<TimelineKeyframeSelection> _keyframeSelectionsAtFrame({
    required int layerId,
    required TimelineAnimatedPropertyId propertyId,
    required int frameIndex,
  }) {
    final groups = state.animatedPropertyGroupsByLayerId[layerId] ?? const [];
    return timelineKeyframeSelectionsAtFrame(
      layerId: layerId,
      groups: groups,
      propertyId: propertyId,
      frameIndex: frameIndex,
    );
  }

  TimelineAnimatedPropertySelection _propertySelectionFrom(
    TimelineKeyframeSelection selection,
  ) {
    return TimelineAnimatedPropertySelection(
      layerId: selection.layerId,
      propertyId: selection.propertyId,
    );
  }

  TimelineGraphChannelAddress? _resolveGraphChannelForProperty(
    TimelineAnimatedPropertySelection? selection,
  ) {
    if (selection == null) {
      return null;
    }
    final current = state.selectedGraphChannel;
    if (current != null &&
        current.layerId == selection.layerId &&
        current.propertyId == selection.propertyId &&
        _graphChannelExistsInState(current)) {
      return current;
    }
    final groups =
        state.animatedPropertyGroupsByLayerId[selection.layerId] ?? const [];
    return timelineFirstGraphChannelForProperty(
      layerId: selection.layerId,
      groups: groups,
      propertyId: selection.propertyId,
    );
  }

  bool _graphChannelExistsInState(TimelineGraphChannelAddress address) {
    return timelineGraphChannelExists(
      address: address,
      groupsByLayerId: state.animatedPropertyGroupsByLayerId,
    );
  }

  TimelineKeyframeSelection? _selectionAnchorFrom(
    Set<TimelineKeyframeSelection> selection,
  ) {
    if (selection.isEmpty) {
      return null;
    }
    final list = selection.toList()
      ..sort((left, right) {
        final layerCompare = left.layerId.compareTo(right.layerId);
        if (layerCompare != 0) {
          return layerCompare;
        }
        final propertyCompare = left.propertyId.keyName.compareTo(
          right.propertyId.keyName,
        );
        if (propertyCompare != 0) {
          return propertyCompare;
        }
        return left.timeUnits.compareTo(right.timeUnits);
      });
    return list.first;
  }

  TimelineKeyframeSelection? _shiftRetainedSelectionAnchor({
    required int timeDeltaUnits,
  }) {
    final anchor = state.keyframeSelectionAnchor;
    if (anchor == null) {
      return _selectionAnchorFrom(state.selectedKeyframes);
    }
    return TimelineKeyframeSelection(
      layerId: anchor.layerId,
      propertyId: anchor.propertyId,
      timeUnits: anchor.timeUnits + timeDeltaUnits,
    );
  }

  Set<TimelineKeyframeSelection> _keyframeRangeSelection(
    TimelineKeyframeSelection target,
  ) {
    final anchor = state.keyframeSelectionAnchor;
    if (anchor == null ||
        anchor.layerId != target.layerId ||
        anchor.propertyId != target.propertyId) {
      return {target};
    }
    final groups =
        state.animatedPropertyGroupsByLayerId[target.layerId] ?? const [];
    final byTime = timelineKeyframesByTimeUnits(
      groups: groups,
      propertyId: target.propertyId,
    );
    final start = anchor.timeUnits < target.timeUnits
        ? anchor.timeUnits
        : target.timeUnits;
    final end = anchor.timeUnits > target.timeUnits
        ? anchor.timeUnits
        : target.timeUnits;
    return {
      for (final timeUnits in byTime.keys)
        if (timeUnits >= start && timeUnits <= end)
          TimelineKeyframeSelection(
            layerId: target.layerId,
            propertyId: target.propertyId,
            timeUnits: timeUnits,
          ),
    };
  }

  Map<TimelineAnimatedPropertySelection, Set<int>>
  _selectedKeyframesByProperty() {
    final grouped = <TimelineAnimatedPropertySelection, Set<int>>{};
    for (final selection in state.selectedKeyframes) {
      final propertySelection = TimelineAnimatedPropertySelection(
        layerId: selection.layerId,
        propertyId: selection.propertyId,
      );
      grouped
          .putIfAbsent(propertySelection, () => <int>{})
          .add(selection.timeUnits);
    }
    return grouped;
  }

  List<_TimelineChannelSnapshot> _captureSnapshotsForProperties(
    Iterable<TimelineAnimatedPropertySelection> selections,
  ) {
    final snapshots = <_TimelineChannelSnapshot>[];
    final visited = <TimelineAnimatedPropertySelection>{};
    for (final selection in selections) {
      if (!visited.add(selection)) {
        continue;
      }
      snapshots.addAll(
        _capturePropertyChannelSnapshots(
          selection.layerId,
          selection.propertyId,
        ),
      );
    }
    return snapshots;
  }

  List<_TimelineChannelSnapshot> _capturePropertyChannelSnapshots(
    int layerId,
    TimelineAnimatedPropertyId propertyId,
  ) {
    final groups = state.animatedPropertyGroupsByLayerId[layerId] ?? const [];
    return [
      for (final channel in timelineChannelsForProperty(
        groups: groups,
        propertyId: propertyId,
      ))
        _TimelineChannelSnapshot(
          layerId: layerId,
          propertyId: propertyId,
          componentIndex: channel.componentIndex,
          keyframes: List<EngineAnimationKeyframeSnapshot>.unmodifiable(
            channel.keyframes,
          ),
        ),
    ];
  }

  List<_TimelineChannelSnapshot> _cloneChannelSnapshots(
    List<_TimelineChannelSnapshot> snapshots,
  ) {
    return [
      for (final snapshot in snapshots)
        _TimelineChannelSnapshot(
          layerId: snapshot.layerId,
          propertyId: snapshot.propertyId,
          componentIndex: snapshot.componentIndex,
          keyframes: [
            for (final keyframe in snapshot.keyframes) _copyKeyframe(keyframe),
          ],
        ),
    ];
  }

  EngineAnimationKeyframeSnapshot _copyKeyframe(
    EngineAnimationKeyframeSnapshot keyframe,
  ) {
    return EngineAnimationKeyframeSnapshot(
      compositionId: keyframe.compositionId,
      layerId: keyframe.layerId,
      domain: keyframe.domain,
      slotIndex: keyframe.slotIndex,
      componentIndex: keyframe.componentIndex,
      timeUnits: keyframe.timeUnits,
      value: keyframe.value,
      interpolation: keyframe.interpolation,
      inTangentMode: keyframe.inTangentMode,
      outTangentMode: keyframe.outTangentMode,
      inTangentSlope: keyframe.inTangentSlope,
      outTangentSlope: keyframe.outTangentSlope,
    );
  }

  bool _channelKeyframesValid({
    required List<EngineAnimationKeyframeSnapshot> keyframes,
    required int durationFrames,
  }) {
    if (keyframes.isEmpty) {
      return true;
    }
    var previousTimeUnits = -1;
    final maxTimeUnits = durationFrames * engineAnimationTimeUnitsPerFrame;
    for (final keyframe in keyframes) {
      if (keyframe.timeUnits < 0 ||
          keyframe.timeUnits >= maxTimeUnits ||
          keyframe.timeUnits <= previousTimeUnits ||
          !keyframe.value.isFinite ||
          !keyframe.inTangentSlope.isFinite ||
          !keyframe.outTangentSlope.isFinite) {
        return false;
      }
      previousTimeUnits = keyframe.timeUnits;
    }
    return true;
  }

  Future<void> _commitChannelSnapshotEdit({
    required int compositionId,
    required String label,
    required Set<TimelineAnimatedPropertySelection> touchedProperties,
    required List<_TimelineChannelSnapshot> desired,
    Set<TimelineKeyframeSelection>? nextSelection,
  }) async {
    final before = _captureSnapshotsForProperties(touchedProperties);
    try {
      await _applyChannelSnapshots(
        compositionId,
        desired,
        touchedProperties: touchedProperties,
      );
    } catch (error) {
      state = state.copyWith(errorMessage: () => '$label failed: $error');
      return;
    }
    final after = _captureSnapshotsForProperties(touchedProperties);
    ref
        .read(editorHistoryControllerProvider.notifier)
        .recordApplied(
          CallbackHistoryCommand(
            label: label,
            undo: (ref) => ref
                .read(timelinePanelControllerProvider.notifier)
                ._applyChannelSnapshots(
                  compositionId,
                  before,
                  touchedProperties: touchedProperties,
                ),
            redo: (ref) => ref
                .read(timelinePanelControllerProvider.notifier)
                ._applyChannelSnapshots(
                  compositionId,
                  after,
                  touchedProperties: touchedProperties,
                ),
          ),
        );
    if (nextSelection != null) {
      state = state.copyWith(
        selectedKeyframes: nextSelection,
        keyframeSelectionAnchor: () => _selectionAnchorFrom(nextSelection),
        errorMessage: () => null,
      );
    } else {
      state = state.copyWith(errorMessage: () => null);
    }
  }

  List<EngineAnimationKeyframeSnapshot> _applyInterpolationPresetToChannel(
    List<EngineAnimationKeyframeSnapshot> keyframes, {
    required Set<int> selectedTimeUnits,
    required TimelineGraphInterpolationPreset preset,
  }) {
    if (keyframes.isEmpty) {
      return const <EngineAnimationKeyframeSnapshot>[];
    }
    final working = [for (final keyframe in keyframes) _copyKeyframe(keyframe)];
    for (var index = 0; index < working.length; index += 1) {
      final keyframe = working[index];
      if (!selectedTimeUnits.contains(keyframe.timeUnits)) {
        continue;
      }
      final previous = index > 0 ? working[index - 1] : null;
      final next = index + 1 < working.length ? working[index + 1] : null;
      final incomingSlope = _segmentSlope(previous, keyframe);
      final outgoingSlope = _segmentSlope(keyframe, next);
      final interpolation = switch (preset) {
        TimelineGraphInterpolationPreset.hold =>
          EngineAnimationInterpolationMode.hold,
        TimelineGraphInterpolationPreset.linear =>
          EngineAnimationInterpolationMode.linear,
        TimelineGraphInterpolationPreset.autoBezier =>
          EngineAnimationInterpolationMode.autoBezier,
        TimelineGraphInterpolationPreset.continuousBezier =>
          EngineAnimationInterpolationMode.continuousBezier,
        TimelineGraphInterpolationPreset.easeIn ||
        TimelineGraphInterpolationPreset.easeOut ||
        TimelineGraphInterpolationPreset.easeInOut =>
          EngineAnimationInterpolationMode.manualBezier,
      };
      final tangentMode = switch (preset) {
        TimelineGraphInterpolationPreset.autoBezier =>
          EngineAnimationTangentMode.auto,
        TimelineGraphInterpolationPreset.continuousBezier =>
          EngineAnimationTangentMode.continuous,
        _ => EngineAnimationTangentMode.manual,
      };
      working[index] = EngineAnimationKeyframeSnapshot(
        compositionId: keyframe.compositionId,
        layerId: keyframe.layerId,
        domain: keyframe.domain,
        slotIndex: keyframe.slotIndex,
        componentIndex: keyframe.componentIndex,
        timeUnits: keyframe.timeUnits,
        value: keyframe.value,
        interpolation: interpolation,
        inTangentMode: tangentMode,
        outTangentMode: tangentMode,
        inTangentSlope: switch (preset) {
          TimelineGraphInterpolationPreset.hold ||
          TimelineGraphInterpolationPreset.linear => 0.0,
          TimelineGraphInterpolationPreset.autoBezier ||
          TimelineGraphInterpolationPreset.continuousBezier => _autoKeySlope(
            previous,
            keyframe,
            next,
          ),
          TimelineGraphInterpolationPreset.easeIn => 0.0,
          TimelineGraphInterpolationPreset.easeOut => incomingSlope,
          TimelineGraphInterpolationPreset.easeInOut => 0.0,
        },
        outTangentSlope: switch (preset) {
          TimelineGraphInterpolationPreset.hold ||
          TimelineGraphInterpolationPreset.linear => 0.0,
          TimelineGraphInterpolationPreset.autoBezier ||
          TimelineGraphInterpolationPreset.continuousBezier => _autoKeySlope(
            previous,
            keyframe,
            next,
          ),
          TimelineGraphInterpolationPreset.easeIn => outgoingSlope,
          TimelineGraphInterpolationPreset.easeOut => 0.0,
          TimelineGraphInterpolationPreset.easeInOut => 0.0,
        },
      );
    }
    return working;
  }

  List<EngineAnimationKeyframeSnapshot> _setInterpolationModeOnChannel(
    List<EngineAnimationKeyframeSnapshot> keyframes, {
    required Set<int> selectedTimeUnits,
    required EngineAnimationInterpolationMode interpolation,
  }) {
    if (keyframes.isEmpty) {
      return const <EngineAnimationKeyframeSnapshot>[];
    }
    final working = [for (final keyframe in keyframes) _copyKeyframe(keyframe)];
    for (var index = 0; index < working.length; index += 1) {
      final keyframe = working[index];
      if (!selectedTimeUnits.contains(keyframe.timeUnits)) {
        continue;
      }
      final tangentMode = switch (interpolation) {
        EngineAnimationInterpolationMode.autoBezier =>
          EngineAnimationTangentMode.auto,
        EngineAnimationInterpolationMode.continuousBezier =>
          EngineAnimationTangentMode.continuous,
        EngineAnimationInterpolationMode.manualBezier =>
          EngineAnimationTangentMode.manual,
        _ => keyframe.inTangentMode,
      };
      working[index] = EngineAnimationKeyframeSnapshot(
        compositionId: keyframe.compositionId,
        layerId: keyframe.layerId,
        domain: keyframe.domain,
        slotIndex: keyframe.slotIndex,
        componentIndex: keyframe.componentIndex,
        timeUnits: keyframe.timeUnits,
        value: keyframe.value,
        interpolation: interpolation,
        inTangentMode:
            interpolation == EngineAnimationInterpolationMode.hold ||
                interpolation == EngineAnimationInterpolationMode.linear
            ? keyframe.inTangentMode
            : tangentMode,
        outTangentMode:
            interpolation == EngineAnimationInterpolationMode.hold ||
                interpolation == EngineAnimationInterpolationMode.linear
            ? keyframe.outTangentMode
            : tangentMode,
        inTangentSlope: keyframe.inTangentSlope,
        outTangentSlope: keyframe.outTangentSlope,
      );
    }
    return working;
  }

  double _segmentSlope(
    EngineAnimationKeyframeSnapshot? start,
    EngineAnimationKeyframeSnapshot? end,
  ) {
    if (start == null || end == null) {
      return 0.0;
    }
    final frameDelta = end.frameTime - start.frameTime;
    if (frameDelta <= 0) {
      return 0.0;
    }
    return (end.value - start.value) / frameDelta;
  }

  double _autoKeySlope(
    EngineAnimationKeyframeSnapshot? previous,
    EngineAnimationKeyframeSnapshot current,
    EngineAnimationKeyframeSnapshot? next,
  ) {
    final incoming = _segmentSlope(previous, current);
    final outgoing = _segmentSlope(current, next);
    if (previous == null) {
      return outgoing;
    }
    if (next == null) {
      return incoming;
    }
    if (incoming == 0.0 || outgoing == 0.0 || incoming.sign != outgoing.sign) {
      return 0.0;
    }
    return (incoming + outgoing) / 2;
  }

  List<_TimelineChannelSnapshot> _captureSelectedKeyChannelSnapshots(
    Set<TimelineKeyframeSelection> selection,
  ) {
    final grouped = <TimelineAnimatedPropertySelection, Set<int>>{};
    for (final keyframe in selection) {
      final propertySelection = TimelineAnimatedPropertySelection(
        layerId: keyframe.layerId,
        propertyId: keyframe.propertyId,
      );
      grouped
          .putIfAbsent(propertySelection, () => <int>{})
          .add(keyframe.timeUnits);
    }
    final snapshots = <_TimelineChannelSnapshot>[];
    for (final entry in grouped.entries) {
      for (final channel in _capturePropertyChannelSnapshots(
        entry.key.layerId,
        entry.key.propertyId,
      )) {
        snapshots.add(
          _TimelineChannelSnapshot(
            layerId: channel.layerId,
            propertyId: channel.propertyId,
            componentIndex: channel.componentIndex,
            keyframes: List<EngineAnimationKeyframeSnapshot>.unmodifiable(
              channel.keyframes.where(
                (keyframe) => entry.value.contains(keyframe.timeUnits),
              ),
            ),
          ),
        );
      }
    }
    return snapshots;
  }

  List<TimelineClipboardKeyframe> _clipboardFromSelectedKeyframes(
    Set<TimelineKeyframeSelection> selection,
  ) {
    final clipboard = <TimelineClipboardKeyframe>[];
    for (final channel in _captureSelectedKeyChannelSnapshots(selection)) {
      for (final keyframe in channel.keyframes) {
        clipboard.add(
          TimelineClipboardKeyframe(
            layerId: channel.layerId,
            propertyId: channel.propertyId,
            componentIndex: channel.componentIndex,
            keyframe: keyframe,
          ),
        );
      }
    }
    clipboard.sort(
      (left, right) =>
          left.keyframe.timeUnits.compareTo(right.keyframe.timeUnits),
    );
    return List<TimelineClipboardKeyframe>.unmodifiable(clipboard);
  }

  Future<void> _pasteClipboardKeyframes({
    required List<TimelineClipboardKeyframe> clipboard,
    required int anchorFrame,
    required String label,
  }) async {
    final compositionId = state.activeCompositionId;
    if (compositionId == null || compositionId <= 0 || clipboard.isEmpty) {
      return;
    }
    final beforeSelection = state.selectedKeyframes;
    final beforeAnchor = state.keyframeSelectionAnchor;
    final beforeProperty = state.selectedProperty;
    var sourceAnchor = clipboard.first.keyframe.timeUnits;
    for (final entry in clipboard) {
      if (entry.keyframe.timeUnits < sourceAnchor) {
        sourceAnchor = entry.keyframe.timeUnits;
      }
    }
    final targetProperties = <TimelineAnimatedPropertySelection>{};
    final nextSelection = <TimelineKeyframeSelection>{};
    final translated = <_TimelineClipboardWrite>[];
    for (final entry in clipboard) {
      final layer = _layerById(entry.layerId);
      if (layer == null || layer.locked) {
        state = state.copyWith(
          errorMessage: () => 'Paste keyframes failed: invalid target layer.',
        );
        return;
      }
      final targetTimeUnits =
          _frameIndexToTimeUnits(anchorFrame) +
          (entry.keyframe.timeUnits - sourceAnchor);
      if (targetTimeUnits < 0 ||
          targetTimeUnits >=
              state.durationFrames * engineAnimationTimeUnitsPerFrame) {
        state = state.copyWith(
          errorMessage: () =>
              'Paste keyframes failed: target frame out of range.',
        );
        return;
      }
      translated.add(
        _TimelineClipboardWrite(
          layerId: entry.layerId,
          propertyId: entry.propertyId,
          componentIndex: entry.componentIndex,
          keyframe: entry.keyframe,
          targetTimeUnits: targetTimeUnits,
        ),
      );
      targetProperties.add(
        TimelineAnimatedPropertySelection(
          layerId: entry.layerId,
          propertyId: entry.propertyId,
        ),
      );
      nextSelection.add(
        TimelineKeyframeSelection(
          layerId: entry.layerId,
          propertyId: entry.propertyId,
          timeUnits: targetTimeUnits,
        ),
      );
    }
    final before = _captureSnapshotsForProperties(targetProperties);
    try {
      for (final entry in translated) {
        await ref
            .read(engineServiceProvider.notifier)
            .setPropertyKeyframe(
              compositionId: compositionId,
              layerId: entry.layerId,
              domain: entry.propertyId.domain,
              slotIndex: entry.propertyId.slotIndex,
              componentIndex: entry.componentIndex,
              timeUnits: entry.targetTimeUnits,
              value: entry.keyframe.value,
            );
      }
      final framesByInterpolation =
          <
            _TimelineChannelAddress,
            Map<EngineAnimationInterpolationMode, List<int>>
          >{};
      for (final entry in translated) {
        final address = _TimelineChannelAddress(
          layerId: entry.layerId,
          propertyId: entry.propertyId,
          componentIndex: entry.componentIndex,
        );
        framesByInterpolation
            .putIfAbsent(
              address,
              () => <EngineAnimationInterpolationMode, List<int>>{},
            )
            .putIfAbsent(entry.keyframe.interpolation, () => <int>[])
            .add(entry.targetTimeUnits);
      }
      for (final addressEntry in framesByInterpolation.entries) {
        for (final interpolationEntry in addressEntry.value.entries) {
          await ref
              .read(engineServiceProvider.notifier)
              .setKeyframeInterpolation(
                compositionId: compositionId,
                layerId: addressEntry.key.layerId,
                domain: addressEntry.key.propertyId.domain,
                slotIndex: addressEntry.key.propertyId.slotIndex,
                componentIndex: addressEntry.key.componentIndex,
                timeUnits: interpolationEntry.value,
                interpolation: interpolationEntry.key,
              );
        }
      }
      final framesByTangents =
          <_TimelineChannelAddress, Map<_TimelineTangentWrite, List<int>>>{};
      for (final entry in translated) {
        final address = _TimelineChannelAddress(
          layerId: entry.layerId,
          propertyId: entry.propertyId,
          componentIndex: entry.componentIndex,
        );
        framesByTangents
            .putIfAbsent(address, () => <_TimelineTangentWrite, List<int>>{})
            .putIfAbsent(
              _TimelineTangentWrite(
                inTangentMode: entry.keyframe.inTangentMode,
                outTangentMode: entry.keyframe.outTangentMode,
                inTangentSlope: entry.keyframe.inTangentSlope,
                outTangentSlope: entry.keyframe.outTangentSlope,
              ),
              () => <int>[],
            )
            .add(entry.targetTimeUnits);
      }
      for (final addressEntry in framesByTangents.entries) {
        for (final tangentEntry in addressEntry.value.entries) {
          await ref
              .read(engineServiceProvider.notifier)
              .setKeyframeTangents(
                compositionId: compositionId,
                layerId: addressEntry.key.layerId,
                domain: addressEntry.key.propertyId.domain,
                slotIndex: addressEntry.key.propertyId.slotIndex,
                componentIndex: addressEntry.key.componentIndex,
                timeUnits: tangentEntry.value,
                inTangentMode: tangentEntry.key.inTangentMode,
                outTangentMode: tangentEntry.key.outTangentMode,
                inTangentSlope: tangentEntry.key.inTangentSlope,
                outTangentSlope: tangentEntry.key.outTangentSlope,
              );
        }
      }
    } catch (error) {
      state = state.copyWith(errorMessage: () => '$label failed: $error');
      return;
    }
    await _refreshTimelineOnly(compositionId);
    final after = _captureSnapshotsForProperties(targetProperties);
    final firstSelection = nextSelection.isEmpty ? null : nextSelection.first;
    final afterProperty = firstSelection == null
        ? null
        : TimelineAnimatedPropertySelection(
            layerId: firstSelection.layerId,
            propertyId: firstSelection.propertyId,
          );
    ref
        .read(editorHistoryControllerProvider.notifier)
        .recordApplied(
          CallbackHistoryCommand(
            label: label,
            undo: (ref) async {
              await ref
                  .read(timelinePanelControllerProvider.notifier)
                  ._applyChannelSnapshots(
                    compositionId,
                    before,
                    touchedProperties: targetProperties,
                  );
              ref
                  .read(timelinePanelControllerProvider.notifier)
                  .replaceSelectedKeyframes(
                    beforeSelection,
                    anchor: beforeAnchor,
                    selectedProperty: beforeProperty,
                  );
            },
            redo: (ref) async {
              await ref
                  .read(timelinePanelControllerProvider.notifier)
                  ._applyChannelSnapshots(
                    compositionId,
                    after,
                    touchedProperties: targetProperties,
                  );
              ref
                  .read(timelinePanelControllerProvider.notifier)
                  .replaceSelectedKeyframes(
                    nextSelection,
                    anchor: _selectionAnchorFrom(nextSelection),
                    selectedProperty: afterProperty,
                  );
            },
          ),
        );
    state = state.copyWith(
      selectedProperty: firstSelection == null
          ? () => null
          : () => TimelineAnimatedPropertySelection(
              layerId: firstSelection.layerId,
              propertyId: firstSelection.propertyId,
            ),
      selectedGraphProperties: _graphPropertiesFromKeyframeSelections(
        nextSelection,
        fallback: afterProperty,
      ),
      selectedKeyframes: nextSelection,
      keyframeSelectionAnchor: () => _selectionAnchorFrom(nextSelection),
      keyframeClipboard: clipboard,
      errorMessage: () => null,
    );
  }

  Future<void> _applyChannelSnapshots(
    int compositionId,
    List<_TimelineChannelSnapshot> desired, {
    required Set<TimelineAnimatedPropertySelection> touchedProperties,
  }) async {
    final targetProperties = {
      ...touchedProperties,
      for (final channel in desired)
        TimelineAnimatedPropertySelection(
          layerId: channel.layerId,
          propertyId: channel.propertyId,
        ),
    };
    final current = _captureSnapshotsForProperties(targetProperties);
    final currentByAddress = {
      for (final channel in current) channel.address: channel,
    };
    final desiredByAddress = {
      for (final channel in desired) channel.address: channel,
    };
    final allAddresses = {...currentByAddress.keys, ...desiredByAddress.keys};
    for (final address in allAddresses) {
      final currentFrames = {
        for (final keyframe
            in currentByAddress[address]?.keyframes ??
                const <EngineAnimationKeyframeSnapshot>[])
          keyframe.timeUnits: keyframe,
      };
      final desiredFrames = {
        for (final keyframe
            in desiredByAddress[address]?.keyframes ??
                const <EngineAnimationKeyframeSnapshot>[])
          keyframe.timeUnits: keyframe,
      };
      final deleteFrames = [
        for (final frame in currentFrames.keys)
          if (!desiredFrames.containsKey(frame)) frame,
      ];
      if (deleteFrames.isNotEmpty) {
        await ref
            .read(engineServiceProvider.notifier)
            .deletePropertyKeyframes(
              compositionId: compositionId,
              layerId: address.layerId,
              domain: address.propertyId.domain,
              slotIndex: address.propertyId.slotIndex,
              componentIndex: address.componentIndex,
              timeUnits: deleteFrames,
            );
      }
      for (final keyframe in desiredFrames.values) {
        await ref
            .read(engineServiceProvider.notifier)
            .setPropertyKeyframe(
              compositionId: compositionId,
              layerId: address.layerId,
              domain: address.propertyId.domain,
              slotIndex: address.propertyId.slotIndex,
              componentIndex: address.componentIndex,
              timeUnits: keyframe.timeUnits,
              value: keyframe.value,
            );
      }
      final framesByInterpolation =
          <EngineAnimationInterpolationMode, List<int>>{};
      final framesByTangents = <_TimelineTangentWrite, List<int>>{};
      for (final keyframe in desiredFrames.values) {
        framesByInterpolation
            .putIfAbsent(keyframe.interpolation, () => <int>[])
            .add(keyframe.timeUnits);
        framesByTangents
            .putIfAbsent(
              _TimelineTangentWrite(
                inTangentMode: keyframe.inTangentMode,
                outTangentMode: keyframe.outTangentMode,
                inTangentSlope: keyframe.inTangentSlope,
                outTangentSlope: keyframe.outTangentSlope,
              ),
              () => <int>[],
            )
            .add(keyframe.timeUnits);
      }
      for (final entry in framesByInterpolation.entries) {
        await ref
            .read(engineServiceProvider.notifier)
            .setKeyframeInterpolation(
              compositionId: compositionId,
              layerId: address.layerId,
              domain: address.propertyId.domain,
              slotIndex: address.propertyId.slotIndex,
              componentIndex: address.componentIndex,
              timeUnits: entry.value,
              interpolation: entry.key,
            );
      }
      for (final entry in framesByTangents.entries) {
        await ref
            .read(engineServiceProvider.notifier)
            .setKeyframeTangents(
              compositionId: compositionId,
              layerId: address.layerId,
              domain: address.propertyId.domain,
              slotIndex: address.propertyId.slotIndex,
              componentIndex: address.componentIndex,
              timeUnits: entry.value,
              inTangentMode: entry.key.inTangentMode,
              outTangentMode: entry.key.outTangentMode,
              inTangentSlope: entry.key.inTangentSlope,
              outTangentSlope: entry.key.outTangentSlope,
            );
      }
    }
    await _refreshTimelineOnly(compositionId);
  }

  Future<void> _jumpToAdjacentKeyframe({
    required int direction,
    TimelineAnimatedPropertySelection? propertySelection,
  }) async {
    final targetProperty = propertySelection ?? state.selectedProperty;
    if (targetProperty != null) {
      final groups =
          state.animatedPropertyGroupsByLayerId[targetProperty.layerId] ??
          const [];
      final frames = timelineKeyframesByFrame(
        groups: groups,
        propertyId: targetProperty.propertyId,
      ).keys;
      final targetFrame = _adjacentFrame(frames, state.activeFrame, direction);
      if (targetFrame != null) {
        state = state.copyWith(
          selectedProperty: () => targetProperty,
          selectedKeyframes: _keyframeSelectionsAtFrame(
            layerId: targetProperty.layerId,
            propertyId: targetProperty.propertyId,
            frameIndex: targetFrame,
          ),
          keyframeSelectionAnchor: () => TimelineKeyframeSelection(
            layerId: targetProperty.layerId,
            propertyId: targetProperty.propertyId,
            frameIndex: targetFrame,
          ),
        );
        await setActiveFrame(targetFrame);
      }
      return;
    }
    final activeLayerId = state.activeLayerId;
    if (activeLayerId <= 0) {
      return;
    }
    final groups =
        state.animatedPropertyGroupsByLayerId[activeLayerId] ?? const [];
    final frames = <int>{};
    for (final propertyId in timelineAnimatedPropertiesForGroups(
      groups: groups,
    )) {
      frames.addAll(
        timelineKeyframesByFrame(groups: groups, propertyId: propertyId).keys,
      );
    }
    final targetFrame = _adjacentFrame(frames, state.activeFrame, direction);
    if (targetFrame != null) {
      await setActiveFrame(targetFrame);
    }
  }

  double _propertyComponentValueAtActiveFrame(
    EngineLayerSnapshot layer,
    TimelineAnimatedPropertyId propertyId,
    int componentIndex,
  ) {
    final groups = state.animatedPropertyGroupsByLayerId[layer.id] ?? const [];
    return timelineSamplePropertyComponentValue(
      layer: layer,
      groups: groups,
      propertyId: propertyId,
      componentIndex: componentIndex,
      frameIndex: state.activeFrame,
    );
  }

  void clearLayers() {
    _stopNativePlayback();
    if (state.activeCompositionId == null &&
        state.activeLayerId == 0 &&
        state.selectedLayerIds.isEmpty &&
        state.expandedLayerIds.isEmpty &&
        state.selectedProperty == null &&
        state.selectedKeyframes.isEmpty &&
        state.keyframeSelectionAnchor == null &&
        state.keyframeClipboard.isEmpty &&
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

  int? _activeCompositionIdForLayer(EngineLayerSnapshot layer) {
    final compositionId = state.activeCompositionId;
    if (compositionId != null && compositionId != layer.compositionId) {
      return null;
    }
    return compositionId ?? layer.compositionId;
  }

  List<TimelineCelSelection> _effectiveCelSelection() {
    if (state.selectedCels.isNotEmpty) {
      return _sortCelsForTimeline(state.selectedCels);
    }
    final timeline = state.rasterLayerTimelinesByLayerId[state.activeLayerId];
    if (timeline == null) {
      return const [];
    }
    for (final exposure in timeline.exposures) {
      if (exposure.start <= state.activeFrame &&
          exposure.endExclusive > state.activeFrame) {
        return [TimelineCelSelection.fromExposure(exposure)];
      }
    }
    return const [];
  }

  List<TimelineCelSelection> _sortCelsForTimeline(
    Iterable<TimelineCelSelection> cels,
  ) {
    final layerOrder = {
      for (var index = 0; index < state.layers.length; index += 1)
        state.layers[index].id: index,
    };
    final sorted = cels.toList();
    sorted.sort((left, right) {
      final layerCompare = (layerOrder[left.layerId] ?? 999999).compareTo(
        layerOrder[right.layerId] ?? 999999,
      );
      if (layerCompare != 0) {
        return layerCompare;
      }
      return left.start.compareTo(right.start);
    });
    return List.unmodifiable(sorted);
  }

  int _clipboardAnchorLayerId(Iterable<TimelineCelSelection> cels) {
    if (cels.any((cel) => cel.layerId == state.activeLayerId)) {
      return state.activeLayerId;
    }
    final sorted = _sortCelsForTimeline(cels);
    return sorted.isEmpty ? 0 : sorted.first.layerId;
  }

  List<EngineRasterCelEditSpan> _buildPasteSpans(int targetFrame) {
    final clipboard = state.celClipboard;
    if (clipboard.isEmpty || state.activeLayerId == 0) {
      return const [];
    }
    final minStart = clipboard
        .map((cel) => cel.start)
        .reduce((left, right) => left < right ? left : right);
    final anchorSourceLayerId = state.celClipboardAnchorLayerId == 0
        ? clipboard.first.layerId
        : state.celClipboardAnchorLayerId;
    final activeLayerIndex = _layerIndexOf(state.activeLayerId);
    final anchorLayerIndex = _layerIndexOf(anchorSourceLayerId);
    if (activeLayerIndex < 0 || anchorLayerIndex < 0) {
      return const [];
    }
    final initialFrameDelta = targetFrame - minStart;
    for (final frameDelta in _nearbyFrameDeltas(initialFrameDelta)) {
      final spans = _buildTargetSpans(
        clipboard,
        frameDelta: frameDelta,
        layerDelta: activeLayerIndex - anchorLayerIndex,
        moving: false,
      );
      if (spans.isNotEmpty && _celTargetsFit(spans, const {})) {
        return spans;
      }
    }
    return const [];
  }

  List<EngineRasterCelEditSpan> _buildMoveSpans(
    Iterable<TimelineCelSelection> cels, {
    required int frameDelta,
    required int layerDelta,
  }) {
    final selected = Set<TimelineCelSelection>.of(cels);
    for (final candidateDelta in _moveFrameDeltas(frameDelta)) {
      final spans = _buildTargetSpans(
        selected,
        frameDelta: candidateDelta,
        layerDelta: layerDelta,
        moving: true,
      );
      if (spans.isNotEmpty && _celTargetsFit(spans, selected)) {
        return spans;
      }
    }
    return const [];
  }

  List<EngineRasterCelEditSpan> _deleteSpansForSelections(
    Iterable<TimelineCelSelection> cels,
  ) {
    return [
      for (final cel in cels)
        EngineRasterCelEditSpan(
          sourceLayerId: cel.layerId,
          sourceStartFrame: cel.start,
          sourceLength: cel.length,
          drawingId: cel.payloadId,
          targetLayerId: 0,
          targetStartFrame: 0,
          targetLength: cel.length,
        ),
    ];
  }

  Iterable<int> _moveFrameDeltas(int preferred) sync* {
    yield preferred;
    if (preferred > 0) {
      for (var delta = preferred - 1; delta >= 0; delta -= 1) {
        yield delta;
      }
      return;
    }
    if (preferred < 0) {
      for (var delta = preferred + 1; delta <= 0; delta += 1) {
        yield delta;
      }
    }
  }

  Iterable<int> _nearbyFrameDeltas(int preferred) sync* {
    yield preferred;
    final limit = state.durationFrames + 1;
    for (var distance = 1; distance <= limit; distance += 1) {
      yield preferred - distance;
      yield preferred + distance;
    }
  }

  List<EngineRasterCelEditSpan> _buildTargetSpans(
    Iterable<TimelineCelSelection> cels, {
    required int frameDelta,
    required int layerDelta,
    required bool moving,
  }) {
    final spans = <EngineRasterCelEditSpan>[];
    for (final cel in cels) {
      final sourceLayerIndex = _layerIndexOf(cel.layerId);
      if (sourceLayerIndex < 0) {
        return const [];
      }
      final targetLayer = _layerAtIndex(sourceLayerIndex + layerDelta);
      if (targetLayer == null || targetLayer.kind != EngineLayerKind.raster) {
        return const [];
      }
      final targetStart = cel.start + frameDelta;
      if (targetStart < targetLayer.startFrame ||
          targetStart + cel.length > targetLayer.endFrameExclusive) {
        return const [];
      }
      spans.add(
        EngineRasterCelEditSpan(
          sourceLayerId: cel.layerId,
          sourceStartFrame: cel.start,
          sourceLength: cel.length,
          drawingId: cel.payloadId,
          targetLayerId: moving ? targetLayer.id : targetLayer.id,
          targetStartFrame: targetStart,
          targetLength: cel.length,
        ),
      );
    }
    return spans;
  }

  bool _celTargetsFit(
    List<EngineRasterCelEditSpan> spans,
    Set<TimelineCelSelection> ignoredSources,
  ) {
    for (final span in spans) {
      final timeline = state.rasterLayerTimelinesByLayerId[span.targetLayerId];
      if (timeline == null) {
        return false;
      }
      for (final exposure in timeline.exposures) {
        final ignored = ignoredSources.any(
          (source) =>
              source.layerId == exposure.layerId &&
              source.start == exposure.start &&
              source.length == exposure.length &&
              source.payloadId == exposure.drawingId &&
              source.isBlank == exposure.isBlank,
        );
        if (ignored) {
          continue;
        }
        if (span.targetStartFrame < exposure.endExclusive &&
            span.targetStartFrame + span.targetLength > exposure.start) {
          return false;
        }
      }
    }
    return true;
  }

  int _layerIndexOf(int layerId) =>
      state.layers.indexWhere((layer) => layer.id == layerId);

  EngineLayerSnapshot? _layerAtIndex(int index) {
    if (index < 0 || index >= state.layers.length) {
      return null;
    }
    return state.layers[index];
  }

  int _defaultLabelSlot(String key) {
    return defaultLabelSlotForLayerKind(
      ref.read(editorPreferencesValueProvider),
      key,
    );
  }

  Future<void> _runUndoableActiveRasterFrameCommand({
    required String label,
    required Future<Uint8List> Function(
      EngineService engine,
      int compositionId,
      int layerId,
      int frameIndex,
    )
    command,
  }) async {
    final compositionId = state.activeCompositionId;
    final layerId = state.activeLayerId;
    final frameIndex = state.activeFrame;
    if (compositionId == null || compositionId <= 0 || layerId <= 0) {
      return;
    }
    final activeLayer = state.layers.where((layer) => layer.id == layerId);
    if (activeLayer.isEmpty ||
        activeLayer.first.kind != EngineLayerKind.raster ||
        !activeLayer.first.containsFrame(frameIndex)) {
      return;
    }

    late final Uint8List snapshotPair;
    try {
      snapshotPair = await command(
        ref.read(engineServiceProvider.notifier),
        compositionId,
        layerId,
        frameIndex,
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
      return;
    }

    ref
        .read(editorHistoryControllerProvider.notifier)
        .recordApplied(
          CallbackHistoryCommand(
            label: label,
            undo: (ref) async {
              await ref
                  .read(engineServiceProvider.notifier)
                  .undoFrameCreation(snapshotPair);
              await ref
                  .read(timelinePanelControllerProvider.notifier)
                  ._refreshTimelineOnly(compositionId);
              ref.invalidate(projectFrameLibraryProvider);
            },
            redo: (ref) async {
              await ref
                  .read(engineServiceProvider.notifier)
                  .redoFrameCreation(snapshotPair);
              await ref
                  .read(timelinePanelControllerProvider.notifier)
                  ._refreshTimelineOnly(compositionId);
              ref.invalidate(projectFrameLibraryProvider);
            },
            dispose: (ref) {
              try {
                unawaited(
                  ref
                      .read(engineServiceProvider.notifier)
                      .releaseNativeUndoToken(snapshotPair)
                      .catchError((Object _) {}),
                );
              } catch (_) {}
            },
          ),
        );
  }

  Future<void> _setActiveRasterExposureOptions({
    EngineExposureCreationMode? creationMode,
    int? fixedExposureLength,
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
    final nextCreationMode = creationMode ?? timeline.creationMode;
    final nextFixedExposureLength =
        (fixedExposureLength ?? timeline.fixedExposureLength)
            .clamp(1, 999)
            .toInt();
    final before = (
      creationMode: timeline.creationMode,
      fixedExposureLength: timeline.fixedExposureLength,
      preBehavior: timeline.preBehavior,
      postBehavior: timeline.postBehavior,
    );
    final after = (
      creationMode: nextCreationMode,
      fixedExposureLength: nextFixedExposureLength,
      preBehavior: EnginePrePostBehavior.none,
      postBehavior: EnginePrePostBehavior.none,
    );
    await ref
        .read(editorHistoryControllerProvider.notifier)
        .perform(
          ValueChangeHistoryCommand<
            ({
              EngineExposureCreationMode creationMode,
              int fixedExposureLength,
              EnginePrePostBehavior preBehavior,
              EnginePrePostBehavior postBehavior,
            })
          >(
            label: 'Exposure Options',
            before: before,
            after: after,
            apply: (ref, value) => ref
                .read(timelinePanelControllerProvider.notifier)
                .applyRasterExposureOptions(
                  compositionId: compositionId,
                  layerId: layerId,
                  creationMode: value.creationMode,
                  fixedExposureLength: value.fixedExposureLength,
                  preBehavior: value.preBehavior,
                  postBehavior: value.postBehavior,
                ),
          ),
        );
  }

  Future<void> applyRasterExposureOptions({
    required int compositionId,
    required int layerId,
    required EngineExposureCreationMode creationMode,
    required int fixedExposureLength,
    required EnginePrePostBehavior preBehavior,
    required EnginePrePostBehavior postBehavior,
  }) async {
    try {
      await ref
          .read(engineServiceProvider.notifier)
          .setPaintLayerExposureOptions(
            compositionId: compositionId,
            layerId: layerId,
            creationMode: creationMode,
            fixedExposureLength: fixedExposureLength.clamp(1, 999).toInt(),
            preBehavior: preBehavior,
            postBehavior: postBehavior,
          );
    } catch (error) {
      state = state.copyWith(
        errorMessage: () => 'Exposure option command failed: $error',
      );
      return;
    }

    _applyActiveRasterExposureOptions(
      layerId: layerId,
      creationMode: creationMode,
      fixedExposureLength: fixedExposureLength.clamp(1, 999).toInt(),
      preBehavior: preBehavior,
      postBehavior: postBehavior,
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

  int _resolveActiveDrawingIdFromState() {
    final timeline = state.rasterLayerTimelinesByLayerId[state.activeLayerId];
    if (timeline == null) {
      return 0;
    }
    for (final exposure in timeline.exposures) {
      if (exposure.isBlank) {
        continue;
      }
      if (state.activeFrame >= exposure.start &&
          state.activeFrame < exposure.endExclusive) {
        return exposure.drawingId;
      }
    }
    return 0;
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

  Future<void> _refreshTimelineOnly(int compositionId) async {
    final timeline = await ref
        .read(engineServiceProvider.notifier)
        .getCompositionTimeline(compositionId);
    if (state.activeCompositionId != compositionId) {
      return;
    }
    final retainedCels = {
      for (final selected in state.selectedCels)
        for (final rasterTimeline in timeline.rasterLayersByLayerId.values)
          for (final exposure in rasterTimeline.exposures)
            if (selected.matchesExposure(exposure)) selected,
    };
    state = state.copyWith(
      activeLayerId: timeline.activeLayerId,
      selectedCels: retainedCels,
      selectedProperty: () => _retainedSelectedProperty(
        state.layers.map((layer) => layer.id).toSet(),
      ),
      selectedGraphProperties: _retainedSelectedGraphProperties(
        state.layers.map((layer) => layer.id).toSet(),
      ),
      selectedKeyframes: _retainedSelectedKeyframes(
        state.layers.map((layer) => layer.id).toSet(),
      ),
      keyframeSelectionAnchor: () => _retainedKeyframeSelectionAnchor(
        state.layers.map((layer) => layer.id).toSet(),
      ),
      durationFrames: timeline.durationFrames,
      activeFrame: _clampFrame(timeline.activeFrame, timeline.durationFrames),
      fpsNumerator: timeline.fpsNumerator,
      fpsDenominator: timeline.fpsDenominator,
      onionSkin: timeline.onionSkin,
      rasterLayerTimelinesByLayerId: timeline.rasterLayersByLayerId,
      animatedPropertyGroupsByLayerId: _animatedGroupsByLayerId(
        timeline.animatedPropertyGroups,
      ),
      errorMessage: () => null,
    );
    ref.invalidate(projectFrameLibraryProvider);
    await _syncActiveSourceInstanceTransform();
  }

  void _clearSelectedCels() {
    if (state.selectedCels.isEmpty) {
      return;
    }
    state = state.copyWith(selectedCels: const {});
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
    applyActiveCompositionLayers(
      layerList,
      timeline: timeline,
      scheduleActiveCelSync: false,
    );
    await _syncActiveSourceInstanceTransform();
  }

  Map<int, List<EngineAnimatedPropertyGroupSnapshot>> _animatedGroupsByLayerId(
    List<EngineAnimatedPropertyGroupSnapshot> groups,
  ) {
    final grouped = <int, List<EngineAnimatedPropertyGroupSnapshot>>{};
    for (final group in groups) {
      grouped
          .putIfAbsent(
            group.layerId,
            () => <EngineAnimatedPropertyGroupSnapshot>[],
          )
          .add(group);
    }
    return {
      for (final entry in grouped.entries)
        entry.key: List<EngineAnimatedPropertyGroupSnapshot>.unmodifiable(
          entry.value,
        ),
    };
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
    final next = EngineOnionSkinSettingsSnapshot(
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
    await ref
        .read(editorHistoryControllerProvider.notifier)
        .perform(
          ValueChangeHistoryCommand<EngineOnionSkinSettingsSnapshot>(
            label: 'Onion Skin Settings',
            before: current,
            after: next,
            apply: (ref, value) => ref
                .read(timelinePanelControllerProvider.notifier)
                .applyOnionSkinSettingsSnapshot(
                  compositionId: compositionId,
                  settings: value,
                ),
          ),
        );
  }

  Future<void> applyOnionSkinSettingsSnapshot({
    required int compositionId,
    required EngineOnionSkinSettingsSnapshot settings,
  }) async {
    try {
      await ref
          .read(engineServiceProvider.notifier)
          .setOnionSkinSettings(
            compositionId: compositionId,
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
    } catch (error) {
      state = state.copyWith(
        errorMessage: () => 'Onion skin command failed: $error',
      );
      return;
    }

    state = state.copyWith(onionSkin: settings, errorMessage: () => null);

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

  void _syncNativePlaybackWithState() {
    final compositionId = state.activeCompositionId;
    if (state.playbackActive && compositionId != null && compositionId > 0) {
      unawaited(_startNativePlayback(compositionId));
    } else {
      _stopNativePlayback();
    }
  }

  Future<void> _startNativePlayback(int compositionId) async {
    final engineService =
        (_engineService ?? ref.read(engineServiceProvider.notifier))!;
    _nativePlaybackCompositionId = compositionId;
    try {
      await engineService.setPreviewPlaybackActive(
        compositionId: compositionId,
        playing: true,
      );
    } catch (error) {
      if (state.playbackActive &&
          state.activeCompositionId == compositionId &&
          _nativePlaybackCompositionId == compositionId) {
        _nativePlaybackCompositionId = null;
        state = state.copyWith(
          playbackActive: false,
          activeFrameCommitInFlightForPlayback: false,
          previewBackPressureReason: PreviewBackPressureReason.idle,
          errorMessage: () => error.toString(),
        );
      }
    }
  }

  Future<void> _stopNativePlayback({bool updateState = true}) {
    final compositionId = _nativePlaybackCompositionId;
    _nativePlaybackCompositionId = null;
    Future<void> stopFuture = Future<void>.value();
    if (compositionId != null && compositionId > 0) {
      final engineService =
          (_engineService ?? ref.read(engineServiceProvider.notifier))!;
      stopFuture = engineService
          .setPreviewPlaybackActive(
            compositionId: compositionId,
            playing: false,
          )
          .catchError((Object _) {});
    }
    late final Future<void> trackedStopFuture;
    trackedStopFuture = stopFuture.whenComplete(() {
      if (identical(_nativePlaybackStopFuture, trackedStopFuture)) {
        _nativePlaybackStopFuture = null;
      }
    });
    _nativePlaybackStopFuture = trackedStopFuture;
    if (updateState) {
      state = state.copyWith(
        activeFrameCommitInFlight: false,
        activeFrameCommitInFlightForPlayback: false,
        previewBackPressureReason: PreviewBackPressureReason.idle,
      );
    }
    return trackedStopFuture;
  }

  void _handlePresentationEvent(EnginePresentationEvent event) {
    if (state.activeCompositionId != event.compositionId) {
      return;
    }
    final eventFrame = _clampFrame(event.frameIndex, state.durationFrames);
    var shouldMirrorFrame =
        state.playbackActive && !state.activeFrameCommitInFlight;
    var blockedByPlaybackResumeGate = false;
    final resumeGateFrame = _playbackResumeFrameGate;
    if (shouldMirrorFrame && resumeGateFrame != null) {
      final caughtUpToScrubFrame =
          eventFrame == resumeGateFrame || eventFrame == resumeGateFrame + 1;
      if (caughtUpToScrubFrame) {
        _playbackResumeFrameGate = null;
      } else {
        shouldMirrorFrame = false;
        blockedByPlaybackResumeGate = true;
      }
    }
    final frame = shouldMirrorFrame ? eventFrame : state.activeFrame;
    state = state.copyWith(
      activeFrame: frame,
      activeFrameCommitInFlightForPlayback: shouldMirrorFrame
          ? false
          : state.activeFrameCommitInFlightForPlayback,
      previewBackPressureReason: PreviewBackPressureReason.idle,
      lastPresentedFrame: blockedByPlaybackResumeGate
          ? state.lastPresentedFrame
          : eventFrame,
      previewRenderTimeUs: event.renderTimeUs,
      previewReadbackTimeUs: event.readbackTimeUs,
      previewPublishTimeUs: event.publishTimeUs,
      errorMessage: () => null,
    );
    if (_playbackTraceEnabled) {
      _logPlaybackTrace(
        'playback.publish event composition_id=${event.compositionId} '
        'frame_index=${event.frameIndex} render_us=${event.renderTimeUs} '
        'readback_us=${event.readbackTimeUs} publish_us=${event.publishTimeUs}',
      );
    }
  }
}

class _TimelineChannelSnapshot {
  const _TimelineChannelSnapshot({
    required this.layerId,
    required this.propertyId,
    required this.componentIndex,
    required this.keyframes,
  });

  final int layerId;
  final TimelineAnimatedPropertyId propertyId;
  final int componentIndex;
  final List<EngineAnimationKeyframeSnapshot> keyframes;

  _TimelineChannelAddress get address => _TimelineChannelAddress(
    layerId: layerId,
    propertyId: propertyId,
    componentIndex: componentIndex,
  );

  TimelineGraphChannelAddress get graphAddress => TimelineGraphChannelAddress(
    layerId: layerId,
    propertyId: propertyId,
    componentIndex: componentIndex,
  );
}

class _TimelineChannelAddress {
  const _TimelineChannelAddress({
    required this.layerId,
    required this.propertyId,
    required this.componentIndex,
  });

  final int layerId;
  final TimelineAnimatedPropertyId propertyId;
  final int componentIndex;

  @override
  bool operator ==(Object other) {
    return other is _TimelineChannelAddress &&
        other.layerId == layerId &&
        other.propertyId == propertyId &&
        other.componentIndex == componentIndex;
  }

  @override
  int get hashCode => Object.hash(layerId, propertyId, componentIndex);
}

class _TimelineTangentWrite {
  const _TimelineTangentWrite({
    required this.inTangentMode,
    required this.outTangentMode,
    required this.inTangentSlope,
    required this.outTangentSlope,
  });

  final EngineAnimationTangentMode inTangentMode;
  final EngineAnimationTangentMode outTangentMode;
  final double inTangentSlope;
  final double outTangentSlope;

  @override
  bool operator ==(Object other) {
    return other is _TimelineTangentWrite &&
        other.inTangentMode == inTangentMode &&
        other.outTangentMode == outTangentMode &&
        other.inTangentSlope == inTangentSlope &&
        other.outTangentSlope == outTangentSlope;
  }

  @override
  int get hashCode => Object.hash(
    inTangentMode,
    outTangentMode,
    inTangentSlope,
    outTangentSlope,
  );
}

class _TimelineClipboardWrite {
  const _TimelineClipboardWrite({
    required this.layerId,
    required this.propertyId,
    required this.componentIndex,
    required this.keyframe,
    required this.targetTimeUnits,
  });

  final int layerId;
  final TimelineAnimatedPropertyId propertyId;
  final int componentIndex;
  final EngineAnimationKeyframeSnapshot keyframe;
  final int targetTimeUnits;
}

int? _adjacentFrame(Iterable<int> frames, int activeFrame, int direction) {
  int? candidate;
  for (final frame in frames) {
    if (direction < 0) {
      if (frame >= activeFrame) {
        continue;
      }
      if (candidate == null || frame > candidate) {
        candidate = frame;
      }
      continue;
    }
    if (frame <= activeFrame) {
      continue;
    }
    if (candidate == null || frame < candidate) {
      candidate = frame;
    }
  }
  return candidate;
}

int _frameIndexToTimeUnits(int frameIndex) {
  return frameIndex * engineAnimationTimeUnitsPerFrame;
}

void _releaseNativeUndoTokenBestEffort(Ref ref, Uint8List? token) {
  if (token == null || token.isEmpty) {
    return;
  }
  try {
    unawaited(
      ref
          .read(engineServiceProvider.notifier)
          .releaseNativeUndoToken(token)
          .catchError((Object _) {}),
    );
  } catch (_) {}
}
