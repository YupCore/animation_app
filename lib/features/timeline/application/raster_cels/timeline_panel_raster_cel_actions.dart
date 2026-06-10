part of '../timeline_panel_controller.dart';

// Extension methods on a Riverpod Notifier subclass are semantically the same
// as instance methods, but the analyzer still treats them as external and
// reports the protected/visibleForTesting members. The warnings are noise
// here; the extension can only be applied to TimelinePanelController.
// ignore_for_file: invalid_use_of_protected_member, invalid_use_of_visible_for_testing_member

extension TimelinePanelRasterCelActions on TimelinePanelController {
  // Called by editor hotkeys. Keep provider facade stable.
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

  // Called by tracks view and range blocks context menu. Keep provider facade stable.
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

  // Called by media panel controller. Keep provider facade stable.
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

  // Called by media panel controller. Keep provider facade stable.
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

  // Called by tracks view and range blocks context menu. Keep provider facade stable.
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

  // Called by tracks view and range blocks context menu. Keep provider facade stable.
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

  // Called by editor hotkeys and timeline panel chrome. Keep provider facade stable.
  Future<void> deleteSelection() async {
    if (_selectionState.selectedKeyframes.isNotEmpty) {
      await ref
          .read(timelineGraphControllerProvider.notifier)
          .applyGraphEdit(
            TimelineGraphEditTransaction(
              selection: _selectionState,
              operation: const TimelineGraphDeleteOperation(),
            ),
          );
      return;
    }
    if (state.selectedCels.isNotEmpty) {
      await deleteSelectedCels();
      return;
    }
    await deleteActiveLayer();
  }

  // Called by tracks view and tracks view expose span. Keep provider facade stable.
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
        errorMessage: () => null,
      );
      ref.read(timelineSelectionControllerProvider.notifier).clear();
    }
  }

  // Called by editor hotkeys and timeline panel chrome. Keep provider facade stable.
  Future<void> copySelectedCels() async {
    if (_selectionState.selectedKeyframes.isNotEmpty) {
      await ref
          .read(timelineGraphControllerProvider.notifier)
          .copySelectedKeyframesToClipboard();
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

  // Called by editor hotkeys and timeline panel chrome. Keep provider facade stable.
  Future<void> pasteCelsAtActiveFrame() async {
    if (_selectionState.keyframeClipboard.isNotEmpty) {
      await ref
          .read(timelineGraphControllerProvider.notifier)
          .applyGraphEdit(
            TimelineGraphEditTransaction(
              selection: _selectionState,
              operation: TimelineGraphPasteOperation(
                clipboard: _selectionState.keyframeClipboard,
                anchorFrame: state.activeFrame,
                label: 'Paste Keyframes',
              ),
            ),
          );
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

  // Called by deleteSelection and range blocks context menu. Keep provider facade stable.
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

  // Called by tracks view cel drag. Keep provider facade stable.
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

  // Called by tracks view exposure options. Keep provider facade stable.
  Future<void> setExposureCreationMode(
    EngineExposureCreationMode creationMode,
  ) {
    return _setActiveRasterExposureOptions(creationMode: creationMode);
  }

  // Called by tracks view exposure options. Keep provider facade stable.
  Future<void> setFixedExposureLength(int fixedExposureLength) {
    return _setActiveRasterExposureOptions(
      fixedExposureLength: fixedExposureLength,
    );
  }

  // Called by range blocks edge drag. Keep provider facade stable.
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

  // Called by setExposureCreationMode / setFixedExposureLength history apply. Keep provider facade stable.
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
          targetLayerId: targetLayer.id,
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
}
