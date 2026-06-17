part of 'timeline_panel_controller.dart';

// MASK SYSTEM SEAM — Flutter timeline refresh path.
// Phase 3 consumes mask summary fields on `EngineLayerSnapshot` here.
// Phase 5 integrates mask mutations into existing controller action
// patterns. Mask UI lives in timeline actions and `track_names_panel.dart`,
// not in right-panel tool properties. No ad hoc widget-to-channel calls.
// See docs/mask_system_phase1_seams.md.

// Extension methods on a Riverpod Notifier subclass are semantically the same
// as instance methods, but the analyzer still treats them as external and
// reports the protected/visibleForTesting members. The warnings are noise
// here; the extension can only be applied to TimelinePanelController.
// ignore_for_file: invalid_use_of_protected_member, invalid_use_of_visible_for_testing_member

extension TimelinePanelRefreshActions on TimelinePanelController {
  // Called by top menu, right fx panel, media panel controller. Keep provider facade stable.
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
      expandedTransformLayerIds: keepCurrentRows
          ? state.expandedTransformLayerIds
          : const {},
      expandedEffectLayerIds: keepCurrentRows
          ? state.expandedEffectLayerIds
          : const {},
      expandedEffectInstanceKeys: keepCurrentRows
          ? state.expandedEffectInstanceKeys
          : const {},
      expandedMaskLayerIds: keepCurrentRows
          ? state.expandedMaskLayerIds
          : const {},
      selectedCels: keepCurrentRows ? state.selectedCels : const {},
      layers: keepCurrentRows ? state.layers : const <EngineLayerSnapshot>[],
      maskStacksByTargetLayerId: keepCurrentRows
          ? state.maskStacksByTargetLayerId
          : const <int, EngineLayerMaskStackSnapshot>{},
      effectStacksByLayerId: keepCurrentRows
          ? state.effectStacksByLayerId
          : const <int, EngineLayerEffectStackSnapshot>{},
      effectPackagesById: keepCurrentRows
          ? state.effectPackagesById
          : const <String, EngineEffectPackageInfo>{},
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
      _playback.stopNativePlayback();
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

  // Called by graph controller, media panel, timeline state sync. Keep provider facade stable.
  void applyActiveCompositionLayers(
    EngineCompositionLayerList layerList, {
    EngineCompositionTimelineSnapshot? timeline,
    Map<int, EngineLayerMaskStackSnapshot>? maskStacksByTargetLayerId,
    Map<int, EngineLayerEffectStackSnapshot>? effectStacksByLayerId,
    Map<String, EngineEffectPackageInfo>? effectPackagesById,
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
        () {
          var frames = state.durationFrames <= 0 ? 1 : state.durationFrames;
          for (final layer in layerList.layers) {
            if (layer.endFrameExclusive > frames) {
              frames = layer.endFrameExclusive;
            }
          }
          return frames;
        }();
    state = state.copyWith(
      activeCompositionId: () => layerList.compositionId,
      activeLayerId: activeLayerId,
      selectedLayerIds: retainedCels.isEmpty ? selectedLayerIds : const {},
      expandedLayerIds: retainedExpanded,
      expandedTransformLayerIds: sameComposition
          ? {
              for (final layerId in state.expandedTransformLayerIds)
                if (availableLayerIds.contains(layerId)) layerId,
            }
          : <int>{},
      expandedEffectLayerIds: sameComposition
          ? {
              for (final layerId in state.expandedEffectLayerIds)
                if (availableLayerIds.contains(layerId)) layerId,
            }
          : <int>{},
      expandedEffectInstanceKeys: sameComposition
          ? {
              for (final key in state.expandedEffectInstanceKeys)
                if (_timelineTreeKeyLayerStillAvailable(
                  availableLayerIds,
                  key,
                ))
                  key,
            }
          : <String>{},
      expandedMaskLayerIds: sameComposition
          ? {
              for (final layerId in state.expandedMaskLayerIds)
                if (availableLayerIds.contains(layerId)) layerId,
            }
          : <int>{},
      selectedCels: retainedCels,
      durationFrames: durationFrames,
      activeFrame: clampTimelineFrame(
        timeline?.activeFrame ?? (sameComposition ? state.activeFrame : 0),
        durationFrames,
      ),
      activeFrameCommitInFlight: false,
      fpsNumerator: timeline?.fpsNumerator ?? state.fpsNumerator,
      fpsDenominator: timeline?.fpsDenominator ?? state.fpsDenominator,
      onionSkin: timeline?.onionSkin ?? state.onionSkin,
      layers: layerList.layers,
      maskStacksByTargetLayerId: maskStacksByTargetLayerId ?? const {},
      effectStacksByLayerId: effectStacksByLayerId ?? const {},
      effectPackagesById: effectPackagesById ?? state.effectPackagesById,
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
    _reconcileTimelineSubcontrollers();
    _playback.syncNativePlaybackWithState();
    if (scheduleActiveCelSync) {
      unawaited(_syncActiveSourceInstanceTransform());
    }
  }

  // Called by zoom navigator and footer bar. Keep provider facade stable.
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

  // Called by scroller Ctrl+wheel. Keep provider facade stable.
  void zoomTimelineBy(double factor) {
    if (factor <= 0) {
      return;
    }
    setPixelsPerFrame(state.pixelsPerFrame * factor);
  }

  // Called by zoom navigator fit action. Keep provider facade stable.
  void fitTimelineToWidth(double visibleWidth) {
    if (visibleWidth <= 0 || state.durationFrames <= 0) {
      return;
    }
    final leadingInset = timelineLeadingInsetForViewMode(state.viewMode);
    final fitWidth = leadingInset > 0
        ? visibleWidth - leadingInset - AppDims.timelineFrameStartGutter
        : visibleWidth;
    setPixelsPerFrame(
      fitWidth / state.durationFrames,
      minPixelsPerFrame: timelineMinPixelsPerFrameForViewport(
        durationFrames: state.durationFrames,
        viewportWidth: visibleWidth,
        leadingInset: leadingInset,
      ),
    );
  }

  // Called by graph controller. Keep provider facade stable.
  Future<void> refreshTimelineSnapshot(int compositionId) {
    return _refreshTimelineOnly(compositionId);
  }

  // Called by graph controller. Keep provider facade stable.
  void setErrorMessage(String? errorMessage) {
    state = state.copyWith(errorMessage: () => errorMessage);
  }

  // Called by timeline selection controller. Keep provider facade stable.
  void clearSelectedCelsAndError() {
    if (state.selectedCels.isEmpty && state.errorMessage == null) {
      return;
    }
    state = state.copyWith(selectedCels: const {}, errorMessage: () => null);
  }

  void _reconcileTimelineSubcontrollers() {
    ref
        .read(timelineSelectionControllerProvider.notifier)
        .reconcileDocumentState(state);
    ref.read(timelineGraphControllerProvider.notifier).reconcileState();
  }

  // Called by timeline panel chrome and project session. Keep provider facade stable.
  void clearLayers() {
    _playback.stopNativePlayback();
    if (state.activeCompositionId == null &&
        state.activeLayerId == 0 &&
        state.selectedLayerIds.isEmpty &&
        state.expandedLayerIds.isEmpty &&
        state.expandedTransformLayerIds.isEmpty &&
        state.expandedEffectLayerIds.isEmpty &&
        state.expandedMaskLayerIds.isEmpty &&
        _selectionState.primaryProperty == null &&
        _selectionState.selectedKeyframes.isEmpty &&
        _selectionState.keyframeAnchor == null &&
        _selectionState.keyframeClipboard.isEmpty &&
        state.layers.isEmpty &&
        state.maskStacksByTargetLayerId.isEmpty &&
        state.effectStacksByLayerId.isEmpty &&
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
    ref
        .read(timelineSelectionControllerProvider.notifier)
        .clear(clearClipboard: true);
    state = TimelinePanelState.initial();
    ref.read(timelineGraphControllerProvider.notifier).reconcileState();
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
      durationFrames: timeline.durationFrames,
      activeFrame: clampTimelineFrame(
        timeline.activeFrame,
        timeline.durationFrames,
      ),
      fpsNumerator: timeline.fpsNumerator,
      fpsDenominator: timeline.fpsDenominator,
      onionSkin: timeline.onionSkin,
      maskStacksByTargetLayerId: await _readMaskStacksForLayers(
        state.layers,
        compositionId,
      ),
      effectStacksByLayerId: await _readEffectStacksForLayers(
        state.layers,
        compositionId,
      ),
      rasterLayerTimelinesByLayerId: timeline.rasterLayersByLayerId,
      animatedPropertyGroupsByLayerId: _animatedGroupsByLayerId(
        timeline.animatedPropertyGroups,
      ),
      errorMessage: () => null,
    );
    ref.invalidate(projectFrameLibraryProvider);
    await _syncActiveSourceInstanceTransform();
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
    final maskStacksByTargetLayerId = await _readMaskStacksForLayers(
      layerList.layers,
      compositionId,
    );
    final effectStacksByLayerId = await _readEffectStacksForLayers(
      layerList.layers,
      compositionId,
    );
    final effectPackages = await ref
        .read(engineServiceProvider.notifier)
        .getEffectPackageList();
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
      maskStacksByTargetLayerId: maskStacksByTargetLayerId,
      effectStacksByLayerId: effectStacksByLayerId,
      effectPackagesById: {
        for (final package in effectPackages) package.id: package,
      },
      scheduleActiveCelSync: false,
    );
    await _syncActiveSourceInstanceTransform();
  }

  Future<Map<int, EngineLayerMaskStackSnapshot>> _readMaskStacksForLayers(
    List<EngineLayerSnapshot> layers,
    int compositionId,
  ) async {
    final targetLayerIds = [
      for (final layer in layers)
        if (layer.compositionId == compositionId && layer.maskCount > 0)
          layer.id,
    ];
    if (targetLayerIds.isEmpty) {
      return const <int, EngineLayerMaskStackSnapshot>{};
    }
    final engine = ref.read(engineServiceProvider.notifier);
    final entries = <int, EngineLayerMaskStackSnapshot>{};
    for (final layerId in targetLayerIds) {
      entries[layerId] = await engine.getLayerMaskStack(compositionId, layerId);
    }
    return entries;
  }

  Future<Map<int, EngineLayerEffectStackSnapshot>> _readEffectStacksForLayers(
    List<EngineLayerSnapshot> layers,
    int compositionId,
  ) async {
    final targetLayerIds = [
      for (final layer in layers)
        if (layer.compositionId == compositionId && layer.fxCount > 0) layer.id,
    ];
    if (targetLayerIds.isEmpty) {
      return const <int, EngineLayerEffectStackSnapshot>{};
    }
    final engine = ref.read(engineServiceProvider.notifier);
    final entries = <int, EngineLayerEffectStackSnapshot>{};
    for (final layerId in targetLayerIds) {
      entries[layerId] = await engine.getLayerEffectStack(
        compositionId: compositionId,
        layerId: layerId,
      );
    }
    return entries;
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
}

bool _timelineTreeKeyLayerStillAvailable(
  Set<int> availableLayerIds,
  String key,
) {
  final separator = key.indexOf(':');
  if (separator <= 0) {
    return false;
  }
  final layerId = int.tryParse(key.substring(0, separator));
  return layerId != null && availableLayerIds.contains(layerId);
}
