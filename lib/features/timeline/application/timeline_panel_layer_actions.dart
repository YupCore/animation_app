part of 'timeline_panel_controller.dart';

// Extension methods on a Riverpod Notifier subclass are semantically the same
// as instance methods, but the analyzer still treats them as external and
// reports the protected/visibleForTesting members. The warnings are noise
// here; the extension can only be applied to TimelinePanelController.
// ignore_for_file: invalid_use_of_protected_member, invalid_use_of_visible_for_testing_member

extension TimelinePanelLayerActions on TimelinePanelController {
  // Called by right media panel. Keep provider facade stable.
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
    await _createLayerWithUndo(
      compositionId: compositionId,
      errorPrefix: 'Create raster layer',
      refreshAction: 'create raster layer',
      historyLabel: 'Create Layer',
      requestInlineRename: true,
      createLayer: (engine, compositionId) => engine.createRasterLayer(
        compositionId: compositionId,
        labelSlot: defaultLabelSlotForLayerKind(
          ref.read(editorPreferencesValueProvider),
          'paint',
        ),
      ),
    );
  }

  Future<void> createAdjustmentLayerAndEditName() async {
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
    await _createLayerWithUndo(
      compositionId: compositionId,
      errorPrefix: 'Create adjustment layer',
      refreshAction: 'create adjustment layer',
      historyLabel: 'Create Adjustment Layer',
      requestInlineRename: true,
      createLayer: (engine, compositionId) => engine.createAdjustmentLayer(
        compositionId: compositionId,
        labelSlot: defaultLabelSlotForLayerKind(
          ref.read(editorPreferencesValueProvider),
          'adjustment',
        ),
      ),
    );
  }

  Future<void> createSolidLayerAndOpenSettings() async {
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
    await _createLayerWithUndo(
      compositionId: compositionId,
      errorPrefix: 'Create solid layer',
      refreshAction: 'create solid layer',
      historyLabel: 'Create Solid Layer',
      onLayerCreated: (layerId) {
        openSolidLayerSettings(layerId);
      },
      createLayer: (engine, compositionId) => engine.createSolidLayer(
        compositionId: compositionId,
        rgba: const [1.0, 1.0, 1.0, 1.0],
        labelSlot: defaultLabelSlotForLayerKind(
          ref.read(editorPreferencesValueProvider),
          'solid',
        ),
      ),
    );
  }

  // Called by media panel controller. Keep provider facade stable.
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

  // Called by media panel controller. Keep provider facade stable.
  Future<void> createCompositionLayerFromMedia(int sourceCompositionId) async {
    if (!canCreateCompositionLayerFromMedia(sourceCompositionId)) {
      return;
    }
    final compositionId = ref
        .read(viewportPanelControllerProvider)
        .activeCompositionId;

    await _createLayerWithUndo(
      compositionId: compositionId,
      errorPrefix: 'Create composition layer',
      refreshAction: 'create composition layer',
      historyLabel: 'Create Layer',
      createLayer: (engine, compositionId) => engine.createCompositionLayer(
        compositionId: compositionId,
        sourceCompositionId: sourceCompositionId,
        labelSlot: defaultLabelSlotForLayerKind(
          ref.read(editorPreferencesValueProvider),
          'composition',
        ),
      ),
    );
  }

  /// Shared flow for [createRasterLayerAndEditName] and
  /// [createCompositionLayerFromMedia]: validate, create the layer,
  /// activate it, refresh, optionally queue an inline rename, and
  /// record a single history command. Refresh failures abort without
  /// recording history, matching the previous behavior.
  Future<void> _createLayerWithUndo({
    required int compositionId,
    required String errorPrefix,
    required String refreshAction,
    required String historyLabel,
    required Future<int> Function(EngineService engine, int compositionId)
    createLayer,
    bool requestInlineRename = false,
    void Function(int layerId)? onLayerCreated,
  }) async {
    state = state.copyWith(loading: true);
    late final int layerId;
    try {
      final engine = ref.read(engineServiceProvider.notifier);
      layerId = await createLayer(engine, compositionId);
      await engine.setActiveLayer(
        compositionId: compositionId,
        layerId: layerId,
      );
    } catch (error) {
      state = state.copyWith(
        loading: false,
        errorMessage: () => '$errorPrefix failed: $error',
      );
      return;
    }

    final refreshed = await _refreshLayersAndTimelineAfter(
      refreshAction,
      compositionId,
    );
    if (!refreshed) {
      return;
    }
    if (state.activeCompositionId == compositionId &&
        state.layers.any((layer) => layer.id == layerId)) {
      state = state.copyWith(
        activeLayerId: layerId,
        errorMessage: () => null,
        inlineRenameLayerId: requestInlineRename ? layerId : null,
        inlineRenameRequestId: requestInlineRename
            ? state.inlineRenameRequestId + 1
            : null,
      );
      if (!requestInlineRename && onLayerCreated != null) {
        onLayerCreated(layerId);
      }
    }
    Uint8List? redoSnapshot;
    ref
        .read(editorHistoryControllerProvider.notifier)
        .recordApplied(
          CallbackHistoryCommand(
            label: historyLabel,
            undo: (ref) async {
              releaseNativeUndoTokenBestEffort(
                ref.read(engineServiceProvider.notifier),
                redoSnapshot,
              );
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
                throw StateError('$historyLabel redo snapshot is missing.');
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
            dispose: (ref) => releaseNativeUndoTokenBestEffort(
              ref.read(engineServiceProvider.notifier),
              redoSnapshot,
            ),
          ),
        );
  }

  // Called by track names panel. Keep provider facade stable.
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

  // Called by track names panel via renameLayer history apply. Keep provider facade stable.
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

  // Called by track names panel. Keep provider facade stable.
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

  // Called by track names panel via setLayerLabelSlot history apply. Keep provider facade stable.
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

  // Called by track names panel and editor hotkeys. Keep provider facade stable.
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
              releaseNativeUndoTokenBestEffort(
                ref.read(engineServiceProvider.notifier),
                undoSnapshot,
              );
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
            dispose: (ref) => releaseNativeUndoTokenBestEffort(
              ref.read(engineServiceProvider.notifier),
              undoSnapshot,
            ),
          ),
        );
  }

  // Called by track names panel and deleteSelection. Keep provider facade stable.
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

  // Called by track names panel. Keep provider facade stable.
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
          errorMessage: () => null,
        );
        ref.read(timelineSelectionControllerProvider.notifier).clear();
      }
    } catch (error) {
      state = state.copyWith(errorMessage: () => 'Clear layer failed: $error');
    }
  }

  // Called by editor hotkeys. Keep provider facade stable.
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

  // Called by track names panel drag reorder. Keep provider facade stable.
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
    if (isLayerEditLocked(movingLayer)) {
      return;
    }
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

  // Called by track names panel via moveLayerToIndex history apply. Keep provider facade stable.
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
    if (isLayerEditLocked(movingLayer)) {
      return;
    }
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

  // Called by track names panel. Keep provider facade stable.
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

  // Called by tracks view and track names panel. Keep provider facade stable.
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
          errorMessage: () => null,
        );
        ref.read(timelineSelectionControllerProvider.notifier).clear();
      }
    } catch (error) {
      state = state.copyWith(errorMessage: () => 'Select layer failed: $error');
    }
  }

  // Called by tracks view and track names panel. Keep provider facade stable.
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
        errorMessage: () => null,
      );
      ref.read(timelineSelectionControllerProvider.notifier).clear();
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
          errorMessage: () => null,
        );
        ref.read(timelineSelectionControllerProvider.notifier).clear();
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

  // Called by tracks view and track names panel. Keep provider facade stable.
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
        errorMessage: () => null,
      );
      ref.read(timelineSelectionControllerProvider.notifier).clear();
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
          errorMessage: () => null,
        );
        ref.read(timelineSelectionControllerProvider.notifier).clear();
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

  // Called by editor hotkeys and timeline panel chrome. Keep provider facade stable.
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

  // Called by precompose dialog. Keep provider facade stable.
  void closePrecomposeDialog() {
    if (!state.precomposeDialogOpen) {
      return;
    }
    state = state.copyWith(precomposeDialogOpen: false);
  }

  // Called by the solid layer settings dialog host. Keep provider facade stable.
  void openSolidLayerSettings(int layerId) {
    if (layerId <= 0) {
      return;
    }
    state = state.copyWith(
      solidLayerSettingsOpen: true,
      solidLayerSettingsRequestId: state.solidLayerSettingsRequestId + 1,
      solidLayerSettingsLayerId: layerId,
      errorMessage: () => null,
    );
  }

  // Called by the solid layer settings dialog host. Keep provider facade stable.
  void openSolidLayerSettingsForExisting(int layerId) {
    if (layerId <= 0) {
      return;
    }
    final layer = _layerById(layerId);
    if (layer == null || layer.kind != EngineLayerKind.solid) {
      return;
    }
    openSolidLayerSettings(layerId);
  }

  // Called by the solid layer settings dialog host. Keep provider facade stable.
  void closeSolidLayerSettings() {
    if (!state.solidLayerSettingsOpen) {
      return;
    }
    state = state.copyWith(
      solidLayerSettingsOpen: false,
      solidLayerSettingsLayerId: 0,
    );
  }

  // Called by the solid layer settings dialog body. Keep provider facade stable.
  Future<void> commitSolidLayerColor({
    required int layerId,
    required List<double> rgba,
  }) async {
    if (layerId <= 0 || rgba.length != 4) {
      return;
    }
    final layer = _layerById(layerId);
    if (layer == null || layer.kind != EngineLayerKind.solid) {
      return;
    }
    final compositionId = _activeCompositionIdForLayer(layer);
    if (compositionId == null) {
      return;
    }
    final before = <double>[layer.solidR, layer.solidG, layer.solidB, layer.solidA];
    if (before[0] == rgba[0] &&
        before[1] == rgba[1] &&
        before[2] == rgba[2] &&
        before[3] == rgba[3]) {
      return;
    }
    await ref
        .read(editorHistoryControllerProvider.notifier)
        .perform(
          ValueChangeHistoryCommand<List<double>>(
            label: 'Solid Color',
            before: before,
            after: rgba,
            apply: (ref, value) => ref
                .read(timelinePanelControllerProvider.notifier)
                .applySolidLayerColor(
                  compositionId: compositionId,
                  layerId: layerId,
                  rgba: value,
                ),
          ),
        );
  }

  // Called by timeline panel controller via commitSolidLayerColor history apply.
  // Keep provider facade stable.
  Future<void> applySolidLayerColor({
    required int compositionId,
    required int layerId,
    required List<double> rgba,
  }) async {
    try {
      await ref
          .read(engineServiceProvider.notifier)
          .setLayerSolidColor(
            compositionId: compositionId,
            layerId: layerId,
            rgba: rgba,
          );
    } catch (error) {
      state = state.copyWith(
        loading: false,
        errorMessage: () => 'Solid color command failed: $error',
      );
      return;
    }
    await _refreshLayersAndTimelineAfter(
      'solid color command',
      compositionId,
    );
  }

  // Called by the solid layer settings dialog body. Keep provider facade
  // stable.
  Future<void> commitSolidLayerOpacity({
    required int layerId,
    required double opacity,
  }) async {
    if (layerId <= 0 || !opacity.isFinite) {
      return;
    }
    final clamped = opacity.clamp(0.0, 1.0).toDouble();
    final layer = _layerById(layerId);
    if (layer == null || layer.kind != EngineLayerKind.solid) {
      return;
    }
    final compositionId = _activeCompositionIdForLayer(layer);
    if (compositionId == null) {
      return;
    }
    final before = layer.opacity;
    if (before == clamped) {
      return;
    }
    await ref
        .read(editorHistoryControllerProvider.notifier)
        .perform(
          ValueChangeHistoryCommand<double>(
            label: 'Solid Opacity',
            before: before,
            after: clamped,
            apply: (ref, value) => ref
                .read(timelinePanelControllerProvider.notifier)
                .applySolidLayerOpacity(
                  compositionId: compositionId,
                  layerId: layerId,
                  opacity: value,
                ),
          ),
        );
  }

  // Called by timeline panel controller via commitSolidLayerOpacity
  // history apply. Keep provider facade stable.
  Future<void> applySolidLayerOpacity({
    required int compositionId,
    required int layerId,
    required double opacity,
  }) async {
    final clamped = opacity.clamp(0.0, 1.0).toDouble();
    final layer = _layerById(layerId);
    if (layer == null) {
      return;
    }
    try {
      await ref
          .read(engineServiceProvider.notifier)
          .setLayerProperties(
            compositionId: compositionId,
            layerId: layerId,
            positionX: layer.positionX,
            positionY: layer.positionY,
            scaleX: layer.scaleX,
            scaleY: layer.scaleY,
            rotationDegrees: layer.rotationDegrees,
            anchorX: layer.anchorX,
            anchorY: layer.anchorY,
            opacity: clamped,
          );
    } catch (error) {
      state = state.copyWith(
        loading: false,
        errorMessage: () => 'Solid opacity command failed: $error',
      );
      return;
    }
    await _refreshLayersAndTimelineAfter(
      'solid opacity command',
      compositionId,
    );
  }

  // Called by precompose dialog. Keep provider facade stable.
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
      final defaultLabelSlot = defaultLabelSlotForLayerKind(
        ref.read(editorPreferencesValueProvider),
        'composition',
      );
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
    } else {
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
    }
    closePrecomposeDialog();
    return true;
  }

  // Called by track names panel. Keep provider facade stable.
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

  // Called by track names panel. Keep provider facade stable.
  Future<void> toggleLayerAudioEnabled(EngineLayerSnapshot layer) async {
    final compositionId = _activeCompositionIdForLayer(layer);
    if (compositionId == null) {
      return;
    }
    await ref
        .read(editorHistoryControllerProvider.notifier)
        .perform(
          ValueChangeHistoryCommand<bool>(
            label: 'Layer Audio Enabled',
            before: layer.audioEnabled,
            after: !layer.audioEnabled,
            apply: (ref, value) => ref
                .read(timelinePanelControllerProvider.notifier)
                .applyLayerAudioEnabled(
                  compositionId: compositionId,
                  layerId: layer.id,
                  audioEnabled: value,
                ),
          ),
        );
  }

  // Called by track names panel. Keep provider facade stable.
  Future<void> setLayerBlendMode(
    EngineLayerSnapshot layer, {
    required EngineLayerBlendMode blendMode,
  }) async {
    if (layer.kind == EngineLayerKind.audio ||
        layer.blendMode == blendMode ||
        isLayerEditLocked(layer)) {
      return;
    }
    final compositionId = _activeCompositionIdForLayer(layer);
    if (compositionId == null) {
      return;
    }
    await ref
        .read(editorHistoryControllerProvider.notifier)
        .perform(
          ValueChangeHistoryCommand<EngineLayerBlendMode>(
            label: 'Layer Blend Mode',
            before: layer.blendMode,
            after: blendMode,
            apply: (ref, value) => ref
                .read(timelinePanelControllerProvider.notifier)
                .applyLayerBlendMode(
                  compositionId: compositionId,
                  layerId: layer.id,
                  blendMode: value,
                ),
          ),
        );
  }

  Future<void> assignLayerMask({
    required EngineLayerSnapshot targetLayer,
    required EngineLayerSnapshot sourceLayer,
  }) async {
    final compositionId = _activeCompositionIdForLayer(targetLayer);
    if (compositionId == null ||
        targetLayer.id <= 0 ||
        sourceLayer.id <= 0 ||
        targetLayer.id == sourceLayer.id ||
        targetLayer.compositionId != sourceLayer.compositionId ||
        sourceLayer.kind != EngineLayerKind.raster ||
        isLayerEditLocked(targetLayer) ||
        isLayerEditLocked(sourceLayer)) {
      return;
    }
    await _commitLayerMaskMutation(
      label: 'Assign Layer Mask',
      compositionId: compositionId,
      layerId: targetLayer.id,
      mutate: (engine) => engine.assignLayerMask(
        compositionId: compositionId,
        targetLayerId: targetLayer.id,
        sourceLayerId: sourceLayer.id,
      ),
    );
  }

  Future<void> removeLayerMask(
    EngineLayerSnapshot targetLayer, {
    int? slotId,
  }) async {
    final compositionId = _activeCompositionIdForLayer(targetLayer);
    if (compositionId == null ||
        targetLayer.id <= 0 ||
        isLayerEditLocked(targetLayer)) {
      return;
    }
    final before = await _readLayerMaskStack(
      compositionId: compositionId,
      layerId: targetLayer.id,
    );
    if (before == null) {
      return;
    }
    final resolvedSlotId = slotId ?? _firstMaskSlotId(before);
    if (resolvedSlotId == null) {
      return;
    }
    await _commitLayerMaskMutation(
      label: 'Remove Layer Mask',
      compositionId: compositionId,
      layerId: targetLayer.id,
      before: before,
      mutate: (engine) => engine.removeLayerMask(
        compositionId: compositionId,
        targetLayerId: targetLayer.id,
        slotId: resolvedSlotId,
      ),
    );
  }

  Future<void> toggleLayerMaskEnabled(
    EngineLayerSnapshot targetLayer, {
    int? slotId,
  }) async {
    final compositionId = _activeCompositionIdForLayer(targetLayer);
    if (compositionId == null ||
        targetLayer.id <= 0 ||
        isLayerEditLocked(targetLayer)) {
      return;
    }
    final before = await _readLayerMaskStack(
      compositionId: compositionId,
      layerId: targetLayer.id,
    );
    if (before == null) {
      return;
    }
    final slot = _maskSlotById(before, slotId) ?? _firstMaskSlot(before);
    if (slot == null) {
      return;
    }
    await _commitLayerMaskMutation(
      label: 'Layer Mask Enabled',
      compositionId: compositionId,
      layerId: targetLayer.id,
      before: before,
      mutate: (engine) => engine.setLayerMaskEnabled(
        compositionId: compositionId,
        targetLayerId: targetLayer.id,
        slotId: slot.slotId,
        enabled: !slot.enabled,
      ),
    );
  }

  Future<void> toggleLayerMaskInverted(
    EngineLayerSnapshot targetLayer, {
    int? slotId,
  }) async {
    final compositionId = _activeCompositionIdForLayer(targetLayer);
    if (compositionId == null ||
        targetLayer.id <= 0 ||
        isLayerEditLocked(targetLayer)) {
      return;
    }
    final before = await _readLayerMaskStack(
      compositionId: compositionId,
      layerId: targetLayer.id,
    );
    if (before == null) {
      return;
    }
    final slot = _maskSlotById(before, slotId) ?? _firstMaskSlot(before);
    if (slot == null) {
      return;
    }
    await _commitLayerMaskMutation(
      label: 'Layer Mask Inverted',
      compositionId: compositionId,
      layerId: targetLayer.id,
      before: before,
      mutate: (engine) => engine.setLayerMaskInverted(
        compositionId: compositionId,
        targetLayerId: targetLayer.id,
        slotId: slot.slotId,
        inverted: !slot.inverted,
      ),
    );
  }

  Future<void> setLayerMaskMode({
    required EngineLayerSnapshot targetLayer,
    int? slotId,
    required EngineLayerMaskMode mode,
  }) async {
    final compositionId = _activeCompositionIdForLayer(targetLayer);
    if (compositionId == null ||
        targetLayer.id <= 0 ||
        isLayerEditLocked(targetLayer)) {
      return;
    }
    final before = await _readLayerMaskStack(
      compositionId: compositionId,
      layerId: targetLayer.id,
    );
    if (before == null) {
      return;
    }
    final slot = _maskSlotById(before, slotId) ?? _firstMaskSlot(before);
    if (slot == null || slot.effectiveMode == mode) {
      return;
    }
    await _commitLayerMaskMutation(
      label: 'Layer Mask Mode',
      compositionId: compositionId,
      layerId: targetLayer.id,
      before: before,
      mutate: (engine) => engine.setLayerMaskMode(
        compositionId: compositionId,
        targetLayerId: targetLayer.id,
        slotId: slot.slotId,
        mode: mode,
      ),
    );
  }

  Future<void> setLayerMaskOpacity({
    required EngineLayerSnapshot targetLayer,
    int? slotId,
    required double opacity,
  }) async {
    final compositionId = _activeCompositionIdForLayer(targetLayer);
    if (compositionId == null ||
        targetLayer.id <= 0 ||
        isLayerEditLocked(targetLayer) ||
        !opacity.isFinite) {
      return;
    }
    final before = await _readLayerMaskStack(
      compositionId: compositionId,
      layerId: targetLayer.id,
    );
    if (before == null) {
      return;
    }
    final slot = _maskSlotById(before, slotId) ?? _firstMaskSlot(before);
    if (slot == null) {
      return;
    }
    await _commitLayerMaskMutation(
      label: 'Layer Mask Opacity',
      compositionId: compositionId,
      layerId: targetLayer.id,
      before: before,
      mutate: (engine) => engine.setLayerMaskOpacity(
        compositionId: compositionId,
        targetLayerId: targetLayer.id,
        slotId: slot.slotId,
        opacity: opacity.clamp(0.0, 1.0).toDouble(),
      ),
    );
  }

  Future<void> setLayerMaskFeather({
    required EngineLayerSnapshot targetLayer,
    int? slotId,
    required double featherRadius,
  }) async {
    final compositionId = _activeCompositionIdForLayer(targetLayer);
    if (compositionId == null ||
        targetLayer.id <= 0 ||
        isLayerEditLocked(targetLayer) ||
        !featherRadius.isFinite) {
      return;
    }
    final before = await _readLayerMaskStack(
      compositionId: compositionId,
      layerId: targetLayer.id,
    );
    if (before == null) {
      return;
    }
    final slot = _maskSlotById(before, slotId) ?? _firstMaskSlot(before);
    if (slot == null) {
      return;
    }
    await _commitLayerMaskMutation(
      label: 'Layer Mask Feather',
      compositionId: compositionId,
      layerId: targetLayer.id,
      before: before,
      mutate: (engine) => engine.setLayerMaskFeather(
        compositionId: compositionId,
        targetLayerId: targetLayer.id,
        slotId: slot.slotId,
        featherRadius: featherRadius < 0 ? 0 : featherRadius,
      ),
    );
  }

  // Called by track names panel via toggleLayerVisibility history apply. Keep provider facade stable.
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

  // Called by track names panel via toggleLayerAudioEnabled history apply. Keep provider facade stable.
  Future<void> applyLayerAudioEnabled({
    required int compositionId,
    required int layerId,
    required bool audioEnabled,
  }) async {
    try {
      await ref
          .read(engineServiceProvider.notifier)
          .setLayerAudioEnabled(
            compositionId: compositionId,
            layerId: layerId,
            audioEnabled: audioEnabled,
          );
    } catch (error) {
      state = state.copyWith(
        loading: false,
        errorMessage: () => 'Layer audio enabled command failed: $error',
      );
      return;
    }
    await _refreshLayersAndTimelineAfter(
      'layer audio enabled command',
      compositionId,
    );
  }

  // Called by track names panel via setLayerBlendMode history apply. Keep provider facade stable.
  Future<void> applyLayerBlendMode({
    required int compositionId,
    required int layerId,
    required EngineLayerBlendMode blendMode,
  }) async {
    try {
      await ref
          .read(engineServiceProvider.notifier)
          .setLayerBlendMode(
            compositionId: compositionId,
            layerId: layerId,
            blendMode: blendMode,
          );
    } catch (error) {
      state = state.copyWith(
        loading: false,
        errorMessage: () => 'Layer blend mode command failed: $error',
      );
      return;
    }
    await _refreshLayersAndTimelineAfter(
      'layer blend mode command',
      compositionId,
    );
  }

  Future<void> reorderLayerMask({
    required EngineLayerSnapshot targetLayer,
    required int slotId,
    required int beforeSlotId,
  }) async {
    final compositionId = _activeCompositionIdForLayer(targetLayer);
    if (compositionId == null ||
        targetLayer.id <= 0 ||
        isLayerEditLocked(targetLayer)) {
      return;
    }
    await _commitLayerMaskMutation(
      label: 'Reorder Layer Mask',
      compositionId: compositionId,
      layerId: targetLayer.id,
      mutate: (engine) => engine.reorderLayerMask(
        compositionId: compositionId,
        targetLayerId: targetLayer.id,
        slotId: slotId,
        beforeSlotId: beforeSlotId,
      ),
    );
  }

  Future<void> applyLayerMaskStack(EngineLayerMaskStackSnapshot stack) async {
    final compositionId = stack.compositionId;
    final layerId = stack.targetLayerId;
    try {
      final engine = ref.read(engineServiceProvider.notifier);
      var current = await engine.getLayerMaskStack(compositionId, layerId);
      for (final currentSlot in current.slots) {
        final stillWanted = stack.slots.any(
          (slot) => slot.slotId == currentSlot.slotId,
        );
        if (!stillWanted) {
          await engine.removeLayerMask(
            compositionId: compositionId,
            targetLayerId: layerId,
            slotId: currentSlot.slotId,
          );
        }
      }

      current = await engine.getLayerMaskStack(compositionId, layerId);
      for (final desiredSlot in stack.slots) {
        final alreadyPresent = current.slots.any(
          (slot) => slot.slotId == desiredSlot.slotId,
        );
        if (!alreadyPresent) {
          await engine.assignLayerMask(
            compositionId: compositionId,
            targetLayerId: layerId,
            sourceLayerId: desiredSlot.sourceLayerId,
            slotId: desiredSlot.slotId,
          );
        }
      }

      for (var index = 0; index < stack.slots.length; index += 1) {
        current = await engine.getLayerMaskStack(compositionId, layerId);
        final desiredSlot = stack.slots[index];
        final currentIndex = current.slots.indexWhere(
          (slot) => slot.slotId == desiredSlot.slotId,
        );
        if (currentIndex >= 0 && currentIndex != index) {
          final beforeSlotId = index + 1 < stack.slots.length
              ? stack.slots[index + 1].slotId
              : 0;
          await engine.reorderLayerMask(
            compositionId: compositionId,
            targetLayerId: layerId,
            slotId: desiredSlot.slotId,
            beforeSlotId: beforeSlotId,
          );
        }
      }

      current = await engine.getLayerMaskStack(compositionId, layerId);
      for (final desiredSlot in stack.slots) {
        final currentSlot = current.slots.firstWhere(
          (slot) => slot.slotId == desiredSlot.slotId,
        );
        if (currentSlot.mode != desiredSlot.mode) {
          await engine.setLayerMaskMode(
            compositionId: compositionId,
            targetLayerId: layerId,
            slotId: desiredSlot.slotId,
            mode: desiredSlot.mode,
          );
        }
        if (currentSlot.enabled != desiredSlot.enabled) {
          await engine.setLayerMaskEnabled(
            compositionId: compositionId,
            targetLayerId: layerId,
            slotId: desiredSlot.slotId,
            enabled: desiredSlot.enabled,
          );
        }
        if (currentSlot.inverted != desiredSlot.inverted) {
          await engine.setLayerMaskInverted(
            compositionId: compositionId,
            targetLayerId: layerId,
            slotId: desiredSlot.slotId,
            inverted: desiredSlot.inverted,
          );
        }
        if (currentSlot.opacity != desiredSlot.opacity) {
          await engine.setLayerMaskOpacity(
            compositionId: compositionId,
            targetLayerId: layerId,
            slotId: desiredSlot.slotId,
            opacity: desiredSlot.opacity,
          );
        }
        if (currentSlot.featherRadius != desiredSlot.featherRadius) {
          await engine.setLayerMaskFeather(
            compositionId: compositionId,
            targetLayerId: layerId,
            slotId: desiredSlot.slotId,
            featherRadius: desiredSlot.featherRadius,
          );
        }
      }
    } catch (error) {
      state = state.copyWith(
        loading: false,
        errorMessage: () => 'Layer mask command failed: $error',
      );
      return;
    }
    await _refreshLayersAndTimelineAfter('layer mask command', compositionId);
  }

  // Called by editor hotkeys. Keep provider facade stable.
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

  // Called by track names panel. Keep provider facade stable.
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

  // Called by track names panel and transform editor. Keep provider facade stable.
  void toggleLayerTransformExpanded(int layerId) {
    if (layerId <= 0) {
      return;
    }
    final next = Set<int>.from(state.expandedTransformLayerIds);
    if (!next.remove(layerId)) {
      next.add(layerId);
    }
    state = state.copyWith(expandedTransformLayerIds: next);
  }

  Future<void> setLayerEffectParameters({
    required EngineLayerSnapshot layer,
    required int effectInstanceId,
    required Map<String, Object?> parameters,
  }) async {
    final compositionId = _activeCompositionIdForLayer(layer);
    if (compositionId == null || isLayerEditLocked(layer)) {
      return;
    }
    final stack = state.effectStacksByLayerId[layer.id];
    EngineLayerEffectSnapshot? effect;
    for (final candidate in stack?.effects ?? const <EngineLayerEffectSnapshot>[]) {
      if (candidate.effectInstanceId == effectInstanceId) {
        effect = candidate;
        break;
      }
    }
    if (effect == null ||
        effectParameterMapsEqual(effect.parameters, parameters)) {
      return;
    }
    final engine = ref.read(engineServiceProvider.notifier);
    final beforeToken = await engine.captureStructuralUndoToken();
    try {
      await engine.updateLayerEffect(
        compositionId: compositionId,
        layerId: layer.id,
        effectInstanceId: effectInstanceId,
        parameters: parameters,
      );
      final afterToken = await engine.captureStructuralUndoToken();
      await _refreshTimelineOnly(compositionId);
      ref
          .read(editorHistoryControllerProvider.notifier)
          .recordApplied(
            CallbackHistoryCommand(
              label: 'Effect Parameter',
              undo: (ref) async {
                await ref
                    .read(engineServiceProvider.notifier)
                    .restoreNativeUndoToken(beforeToken);
                await ref
                    .read(timelinePanelControllerProvider.notifier)
                    ._refreshTimelineOnly(compositionId);
              },
              redo: (ref) async {
                await ref
                    .read(engineServiceProvider.notifier)
                    .restoreNativeUndoToken(afterToken);
                await ref
                    .read(timelinePanelControllerProvider.notifier)
                    ._refreshTimelineOnly(compositionId);
              },
              dispose: (ref) {
                final engine = ref.read(engineServiceProvider.notifier);
                releaseNativeUndoTokenBestEffort(engine, beforeToken);
                releaseNativeUndoTokenBestEffort(engine, afterToken);
              },
            ),
          );
      state = state.copyWith(errorMessage: () => null);
    } catch (error) {
      releaseNativeUndoTokenBestEffort(engine, beforeToken);
      state = state.copyWith(
        errorMessage: () => 'Effect parameter command failed: $error',
      );
    }
  }

  void toggleLayerEffectExpanded(int layerId) {
    if (layerId <= 0) {
      return;
    }
    final next = Set<int>.from(state.expandedEffectLayerIds);
    if (!next.remove(layerId)) {
      next.add(layerId);
    }
    state = state.copyWith(expandedEffectLayerIds: next);
  }

  void toggleLayerEffectInstanceExpanded({
    required int layerId,
    required int effectInstanceId,
  }) {
    if (layerId <= 0 || effectInstanceId <= 0) {
      return;
    }
    final key = '$layerId:$effectInstanceId';
    final next = Set<String>.from(state.expandedEffectInstanceKeys);
    if (!next.add(key)) {
      next.remove(key);
    }
    state = state.copyWith(expandedEffectInstanceKeys: next);
  }

  void toggleLayerMaskExpanded(int layerId) {
    if (layerId <= 0) {
      return;
    }
    final next = Set<int>.from(state.expandedMaskLayerIds);
    if (!next.remove(layerId)) {
      next.add(layerId);
    }
    state = state.copyWith(expandedMaskLayerIds: next);
  }

  void toggleLayerMaskSlotExpanded({
    required int layerId,
    required int slotId,
  }) {
    if (layerId <= 0 || slotId <= 0) {
      return;
    }
    final key = '$layerId:$slotId';
    final next = Set<String>.from(state.collapsedMaskSlotKeys);
    if (!next.remove(key)) {
      next.add(key);
    }
    state = state.copyWith(collapsedMaskSlotKeys: next);
  }

  // Called by timeline panel chrome and track names panel. Keep provider facade stable.
  void setViewMode(TimelineViewMode viewMode) {
    if (state.viewMode == viewMode) {
      return;
    }
    state = state.copyWith(viewMode: viewMode, errorMessage: () => null);
  }

  int? _activeCompositionIdForLayer(EngineLayerSnapshot layer) {
    final compositionId = state.activeCompositionId;
    if (compositionId != null && compositionId != layer.compositionId) {
      return null;
    }
    return compositionId ?? layer.compositionId;
  }

  // Called by keyframe actions part. Keep provider facade stable.
  EngineLayerSnapshot? _layerById(int layerId) {
    for (final layer in state.layers) {
      if (layer.id == layerId) {
        return layer;
      }
    }
    return null;
  }

  Future<EngineLayerMaskStackSnapshot?> _readLayerMaskStack({
    required int compositionId,
    required int layerId,
  }) async {
    try {
      return await ref
          .read(engineServiceProvider.notifier)
          .getLayerMaskStack(compositionId, layerId);
    } catch (error) {
      state = state.copyWith(
        loading: false,
        errorMessage: () => 'Read layer mask failed: $error',
      );
      return null;
    }
  }

  EngineLayerMaskSlotSnapshot? _firstMaskSlot(
    EngineLayerMaskStackSnapshot stack,
  ) {
    if (stack.slots.isEmpty) {
      return null;
    }
    return stack.slots.first;
  }

  int? _firstMaskSlotId(EngineLayerMaskStackSnapshot stack) {
    return _firstMaskSlot(stack)?.slotId;
  }

  EngineLayerMaskSlotSnapshot? _maskSlotById(
    EngineLayerMaskStackSnapshot stack,
    int? slotId,
  ) {
    if (slotId == null) {
      return null;
    }
    for (final slot in stack.slots) {
      if (slot.slotId == slotId) {
        return slot;
      }
    }
    return null;
  }

  Future<void> _commitLayerMaskMutation({
    required String label,
    required int compositionId,
    required int layerId,
    required Future<void> Function(EngineService engine) mutate,
    EngineLayerMaskStackSnapshot? before,
  }) async {
    final resolvedBefore =
        before ??
        await _readLayerMaskStack(
          compositionId: compositionId,
          layerId: layerId,
        );
    if (resolvedBefore == null) {
      return;
    }
    try {
      await mutate(ref.read(engineServiceProvider.notifier));
    } catch (error) {
      state = state.copyWith(
        loading: false,
        errorMessage: () => 'Layer mask command failed: $error',
      );
      return;
    }
    final after = await _readLayerMaskStack(
      compositionId: compositionId,
      layerId: layerId,
    );
    if (after == null) {
      return;
    }
    await _refreshLayersAndTimelineAfter('layer mask command', compositionId);
    if (resolvedBefore == after) {
      return;
    }
    ref
        .read(editorHistoryControllerProvider.notifier)
        .recordApplied(
          CallbackHistoryCommand(
            label: label,
            undo: (ref) => ref
                .read(timelinePanelControllerProvider.notifier)
                .applyLayerMaskStack(resolvedBefore),
            redo: (ref) => ref
                .read(timelinePanelControllerProvider.notifier)
                .applyLayerMaskStack(after),
          ),
        );
  }
}
