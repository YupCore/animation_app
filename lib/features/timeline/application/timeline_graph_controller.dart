import 'package:animation_app/features/editor_shell/application/editor_history_controller.dart';
import 'package:animation_app/features/editor_shell/domain/editor_history_models.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/application/timeline_selection_controller.dart';
import 'package:animation_app/features/timeline/domain/timeline_curve_style.dart';
import 'package:animation_app/features/timeline/domain/timeline_graph_edit.dart';
import 'package:animation_app/features/timeline/domain/timeline_graph_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_selection_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_virtualization.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';

part 'timeline_graph_controller.g.dart';

@Riverpod(keepAlive: true)
TimelineGraphCurveStyleResolver timelineGraphCurveStyleResolver(Ref ref) {
  return const DefaultTimelineGraphCurveStyleResolver();
}

@Riverpod(keepAlive: true)
TimelineGraphChannelAddress? timelineActiveGraphCurve(Ref ref) {
  final document = ref.watch(timelinePanelControllerProvider);
  final selection = ref.watch(timelineSelectionControllerProvider);
  final graph = ref.watch(timelineGraphControllerProvider);
  return resolveTimelineActiveGraphCurve(
    groupsByLayerId: document.animatedPropertyGroupsByLayerId,
    selection: selection,
    graphState: graph,
  );
}

TimelineGraphChannelAddress? resolveTimelineActiveGraphCurve({
  required Map<int, List<EngineAnimatedPropertyGroupSnapshot>> groupsByLayerId,
  required TimelineSelectionState selection,
  required TimelineGraphState graphState,
}) {
  final focusedCurve = graphState.focus.focusedCurve;
  if (focusedCurve != null &&
      timelineGraphChannelExists(
        address: focusedCurve,
        groupsByLayerId: groupsByLayerId,
      )) {
    return focusedCurve;
  }
  final primaryProperty = selection.primaryProperty;
  if (primaryProperty != null) {
    final fromPrimary = timelineFirstGraphChannelForProperty(
      layerId: primaryProperty.layerId,
      groups: groupsByLayerId[primaryProperty.layerId] ?? const [],
      propertyId: primaryProperty.propertyId,
    );
    if (fromPrimary != null) {
      return fromPrimary;
    }
  }
  if (selection.selectedKeyframes.isNotEmpty) {
    final firstSelection = selection.selectedKeyframes.toList()
      ..sort((left, right) => left.timeUnits.compareTo(right.timeUnits));
    final key = firstSelection.first;
    return timelineFirstGraphChannelForProperty(
      layerId: key.layerId,
      groups: groupsByLayerId[key.layerId] ?? const [],
      propertyId: key.propertyId,
    );
  }
  return null;
}

@Riverpod(keepAlive: true)
class TimelineGraphController extends _$TimelineGraphController {
  @override
  TimelineGraphState build() => TimelineGraphState.initial();

  void setGraphViewState({
    TimelineGraphView? view,
    bool? selectedOnly,
    bool? snapToFrames,
  }) {
    final nextState = state.copyWith(
      view: view ?? state.view,
      snapToFrames: snapToFrames ?? state.snapToFrames,
      visibility: state.visibility.copyWith(
        selectedOnly: selectedOnly ?? state.visibility.selectedOnly,
      ),
    );
    if (nextState == state) {
      return;
    }
    state = nextState;
  }

  void setFocusedCurve(TimelineGraphChannelAddress? address) {
    if (address != null &&
        !timelineGraphChannelExists(
          address: address,
          groupsByLayerId: _document.animatedPropertyGroupsByLayerId,
        )) {
      address = resolveTimelineActiveGraphCurve(
        groupsByLayerId: _document.animatedPropertyGroupsByLayerId,
        selection: _selection,
        graphState: state,
      );
    }
    if (state.focus.focusedCurve == address) {
      return;
    }
    state = state.copyWith(focus: state.focus.copyWith(focusedCurve: () => address));
  }

  void setCurveVisibility(
    TimelineGraphChannelAddress address, {
    required bool hidden,
  }) {
    final nextHidden = Set<TimelineGraphChannelAddress>.from(
      state.visibility.hiddenChannels,
    );
    if (hidden) {
      nextHidden.add(address);
    } else {
      nextHidden.remove(address);
    }
    state = state.copyWith(
      visibility: state.visibility.copyWith(hiddenChannels: nextHidden),
    );
    _reconcileGraphState();
  }

  void revealAllCurves() {
    if (state.visibility.hiddenChannels.isEmpty) {
      return;
    }
    state = state.copyWith(
      visibility: state.visibility.copyWith(hiddenChannels: const {}),
    );
  }

  void reconcileState() {
    _reconcileGraphState();
  }

  Future<void> applyGraphPreset(TimelineGraphPreset preset) {
    return applyGraphEdit(
      TimelineGraphEditTransaction(
        selection: _selection,
        operation: TimelineGraphInterpolationPresetOperation(preset: preset),
      ),
    );
  }

  /// Insert (or overwrite) a keyframe on the active curve at the playhead.
  ///
  /// The new keyframe's value is the channel's evaluated value at the playhead
  /// (so adding a key while scrubbed mid-segment does not visually jump the
  /// curve). The interpolation mode inherits the channel's existing mode, or
  /// `linear` if the channel was empty.
  ///
  /// Note: the active curve is resolved directly from the document and
  /// selection instead of via `timelineActiveGraphCurveProvider`, because
  /// that provider watches this controller and would form a circular
  /// dependency when read from inside a controller method.
  Future<void> addKeyframeAtPlayhead() async {
    final address = resolveTimelineActiveGraphCurve(
      groupsByLayerId: _document.animatedPropertyGroupsByLayerId,
      selection: _selection,
      graphState: state,
    );
    if (address == null) {
      return;
    }
    final compositionId = _document.activeCompositionId;
    if (compositionId == null || compositionId <= 0) {
      return;
    }
    final frameIndex = _document.activeFrame;
    final timeUnits = frameIndex * engineAnimationTimeUnitsPerFrame;
    final touchedProperties = {
      TimelineAnimatedPropertySelection(
        layerId: address.layerId,
        propertyId: address.propertyId,
      ),
    };
    final desired = _cloneChannelSnapshots(
      _captureSnapshotsForProperties(touchedProperties),
    );
    var touched = false;
    for (final channel in desired) {
      if (channel.graphAddress != address) {
        continue;
      }
      touched = true;
      final current = List<EngineAnimationKeyframeSnapshot>.from(channel.keyframes);
      final existingIndex = current.indexWhere((k) => k.timeUnits == timeUnits);
      final newValue = timelineEvaluateChannelValueAtFrame(current, frameIndex);
      final newInterpolation = current.isEmpty
          ? EngineAnimationInterpolationMode.linear
          : current.first.interpolation;
      final newKeyframe = existingIndex >= 0
          ? EngineAnimationKeyframeSnapshot(
              compositionId: current[existingIndex].compositionId,
              layerId: current[existingIndex].layerId,
              domain: current[existingIndex].domain,
              slotIndex: current[existingIndex].slotIndex,
              componentIndex: current[existingIndex].componentIndex,
              timeUnits: timeUnits,
              value: newValue,
              interpolation: newInterpolation,
              inTangentMode: current[existingIndex].inTangentMode,
              outTangentMode: current[existingIndex].outTangentMode,
              inTangentSlope: current[existingIndex].inTangentSlope,
              outTangentSlope: current[existingIndex].outTangentSlope,
            )
          : EngineAnimationKeyframeSnapshot(
              compositionId: 0,
              layerId: address.layerId,
              domain: address.propertyId.domain,
              slotIndex: address.propertyId.slotIndex,
              componentIndex: address.componentIndex,
              timeUnits: timeUnits,
              value: newValue,
              interpolation: newInterpolation,
              inTangentMode: EngineAnimationTangentMode.manual,
              outTangentMode: EngineAnimationTangentMode.manual,
              inTangentSlope: 0.0,
              outTangentSlope: 0.0,
            );
      if (existingIndex >= 0) {
        current[existingIndex] = newKeyframe;
      } else {
        current.add(newKeyframe);
        current.sort(
          (left, right) => left.timeUnits.compareTo(right.timeUnits),
        );
      }
      channel.keyframes
        ..clear()
        ..addAll(current);
    }
    if (!touched) {
      return;
    }
    final newSelection = TimelineKeyframeSelection(
      layerId: address.layerId,
      propertyId: address.propertyId,
      timeUnits: timeUnits,
    );
    final nextSelection = _selection.copyWith(
      selectedKeyframes: {newSelection},
      keyframeAnchor: () => newSelection,
    );
    final batch = TimelineGraphWriteBatch(
      label: 'Add Keyframe',
      touchedProperties: touchedProperties,
      desired: desired,
      nextSelection: nextSelection,
    );
    await _commitWriteBatch(
      compositionId: compositionId,
      beforeSelection: _selection,
      batch: batch,
    );
  }

  Future<void> copySelectedKeyframesToClipboard() async {
    if (_selection.selectedKeyframes.isEmpty) {
      return;
    }
    ref
        .read(timelineSelectionControllerProvider.notifier)
        .setKeyframeClipboard(
          _clipboardFromSelectedKeyframes(_selection.selectedKeyframes),
        );
  }

  List<TimelineClipboardKeyframe> buildClipboardFromSelection(
    Set<TimelineKeyframeSelection> selection,
  ) {
    return _clipboardFromSelectedKeyframes(selection);
  }

  Future<void> applyGraphEdit(TimelineGraphEditTransaction transaction) async {
    final compositionId = _document.activeCompositionId;
    if (compositionId == null || compositionId <= 0) {
      return;
    }
    final batch = switch (transaction.operation) {
      TimelineGraphMoveOperation operation => _buildMoveBatch(
        selection: transaction.selection,
        operation: operation,
      ),
      TimelineGraphInterpolationPresetOperation operation =>
        _buildInterpolationPresetBatch(
          selection: transaction.selection,
          operation: operation,
        ),
      TimelineGraphInterpolationModeOperation operation =>
        _buildInterpolationModeBatch(
          selection: transaction.selection,
          operation: operation,
        ),
      TimelineGraphTangentWriteOperation operation => _buildTangentWriteBatch(
        selection: transaction.selection,
        operation: operation,
      ),
      TimelineGraphDeleteOperation() => _buildDeleteBatch(
        selection: transaction.selection,
      ),
      TimelineGraphPasteOperation operation => _buildPasteBatch(
        selection: transaction.selection,
        operation: operation,
      ),
    };
    if (batch == null) {
      return;
    }
    await _commitWriteBatch(
      compositionId: compositionId,
      beforeSelection: transaction.selection,
      batch: batch,
    );
  }

  TimelineGraphWriteBatch? _buildMoveBatch({
    required TimelineSelectionState selection,
    required TimelineGraphMoveOperation operation,
  }) {
    if (selection.selectedKeyframes.isEmpty) {
      return null;
    }
    if (operation.timeDeltaUnits == 0 &&
        operation.valueDeltaByChannel.values.every((value) => value == 0.0)) {
      return null;
    }
    final touchedProperties = {
      for (final keyframe in selection.selectedKeyframes)
        TimelineAnimatedPropertySelection(
          layerId: keyframe.layerId,
          propertyId: keyframe.propertyId,
        ),
      for (final address in operation.valueDeltaByChannel.keys)
        TimelineAnimatedPropertySelection(
          layerId: address.layerId,
          propertyId: address.propertyId,
        ),
    };
    final desired = _cloneChannelSnapshots(
      _captureSnapshotsForProperties(touchedProperties),
    );
    final selectedFramesByProperty = _selectedKeyframesByProperty(
      selection.selectedKeyframes,
    );
    for (final channel in desired) {
      final propertySelection = TimelineAnimatedPropertySelection(
        layerId: channel.layerId,
        propertyId: channel.propertyId,
      );
      final selectedFrames = selectedFramesByProperty[propertySelection];
      if (selectedFrames == null || selectedFrames.isEmpty) {
        continue;
      }
      final valueDelta = operation.valueDeltaByChannel[channel.graphAddress];
      if ((valueDelta == null || valueDelta == 0.0) &&
          operation.timeDeltaUnits == 0) {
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
                      timeUnits: keyframe.timeUnits + operation.timeDeltaUnits,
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
        durationFrames: _document.durationFrames,
      )) {
        ref
            .read(timelinePanelControllerProvider.notifier)
            .setErrorMessage('Graph edit failed: invalid keyframe target.');
        return null;
      }
    }
    final nextSelectionSet = {
      for (final keyframe in selection.selectedKeyframes)
        TimelineKeyframeSelection(
          layerId: keyframe.layerId,
          propertyId: keyframe.propertyId,
          timeUnits: keyframe.timeUnits + operation.timeDeltaUnits,
        ),
    };
    return TimelineGraphWriteBatch(
      label: operation.historyLabel,
      touchedProperties: touchedProperties,
      desired: desired,
      nextSelection: selection.copyWith(
        selectedKeyframes: nextSelectionSet,
        keyframeAnchor: () => _shiftSelectionAnchor(
          selection.keyframeAnchor,
          operation.timeDeltaUnits,
          nextSelectionSet,
        ),
      ),
    );
  }

  TimelineGraphWriteBatch? _buildInterpolationPresetBatch({
    required TimelineSelectionState selection,
    required TimelineGraphInterpolationPresetOperation operation,
  }) {
    if (selection.selectedKeyframes.isEmpty) {
      return null;
    }
    final touchedProperties = {
      for (final keyframe in selection.selectedKeyframes)
        TimelineAnimatedPropertySelection(
          layerId: keyframe.layerId,
          propertyId: keyframe.propertyId,
        ),
    };
    final desired = _cloneChannelSnapshots(
      _captureSnapshotsForProperties(touchedProperties),
    );
    final selectedFramesByProperty = _selectedKeyframesByProperty(
      selection.selectedKeyframes,
    );
    for (final channel in desired) {
      final propertySelection = TimelineAnimatedPropertySelection(
        layerId: channel.layerId,
        propertyId: channel.propertyId,
      );
      final selectedFrames = selectedFramesByProperty[propertySelection];
      if (selectedFrames == null || selectedFrames.isEmpty) {
        continue;
      }
      final currentKeyframes = List<EngineAnimationKeyframeSnapshot>.from(
        channel.keyframes,
      );
      channel.keyframes
        ..clear()
        ..addAll(
          _applyInterpolationPresetToChannel(
            currentKeyframes,
            selectedTimeUnits: selectedFrames,
            preset: operation.preset,
          ),
        );
    }
    return TimelineGraphWriteBatch(
      label: operation.historyLabel,
      touchedProperties: touchedProperties,
      desired: desired,
      nextSelection: selection,
    );
  }

  TimelineGraphWriteBatch? _buildInterpolationModeBatch({
    required TimelineSelectionState selection,
    required TimelineGraphInterpolationModeOperation operation,
  }) {
    if (selection.selectedKeyframes.isEmpty) {
      return null;
    }
    final touchedProperties = {
      for (final keyframe in selection.selectedKeyframes)
        TimelineAnimatedPropertySelection(
          layerId: keyframe.layerId,
          propertyId: keyframe.propertyId,
        ),
    };
    final desired = _cloneChannelSnapshots(
      _captureSnapshotsForProperties(touchedProperties),
    );
    final selectedFramesByProperty = _selectedKeyframesByProperty(
      selection.selectedKeyframes,
    );
    for (final channel in desired) {
      final propertySelection = TimelineAnimatedPropertySelection(
        layerId: channel.layerId,
        propertyId: channel.propertyId,
      );
      final selectedFrames = selectedFramesByProperty[propertySelection];
      if (selectedFrames == null || selectedFrames.isEmpty) {
        continue;
      }
      final currentKeyframes = List<EngineAnimationKeyframeSnapshot>.from(
        channel.keyframes,
      );
      channel.keyframes
        ..clear()
        ..addAll(
          _setInterpolationModeOnChannel(
            currentKeyframes,
            selectedTimeUnits: selectedFrames,
            interpolation: operation.interpolation,
          ),
        );
    }
    return TimelineGraphWriteBatch(
      label: operation.historyLabel,
      touchedProperties: touchedProperties,
      desired: desired,
      nextSelection: selection,
    );
  }

  TimelineGraphWriteBatch? _buildTangentWriteBatch({
    required TimelineSelectionState selection,
    required TimelineGraphTangentWriteOperation operation,
  }) {
    final touchedProperties = {
      TimelineAnimatedPropertySelection(
        layerId: operation.channelAddress.layerId,
        propertyId: operation.channelAddress.propertyId,
      ),
    };
    final desired = _cloneChannelSnapshots(
      _captureSnapshotsForProperties(touchedProperties),
    );
    var updated = false;
    for (final channel in desired) {
      if (channel.graphAddress != operation.channelAddress) {
        continue;
      }
      final nextKeyframes = <EngineAnimationKeyframeSnapshot>[];
      var channelUpdated = false;
      for (final keyframe in channel.keyframes) {
        if (keyframe.timeUnits == operation.timeUnits) {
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
              inTangentMode: operation.inTangentMode,
              outTangentMode: operation.outTangentMode,
              inTangentSlope: operation.inTangentSlope,
              outTangentSlope: operation.outTangentSlope,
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
      return null;
    }
    return TimelineGraphWriteBatch(
      label: operation.historyLabel,
      touchedProperties: touchedProperties,
      desired: desired,
      nextSelection: selection,
    );
  }

  TimelineGraphWriteBatch? _buildDeleteBatch({
    required TimelineSelectionState selection,
  }) {
    if (selection.selectedKeyframes.isEmpty) {
      return null;
    }
    final touchedProperties = {
      for (final keyframe in selection.selectedKeyframes)
        TimelineAnimatedPropertySelection(
          layerId: keyframe.layerId,
          propertyId: keyframe.propertyId,
        ),
    };
    final desired = _cloneChannelSnapshots(
      _captureSnapshotsForProperties(touchedProperties),
    );
    final selectedFramesByProperty = _selectedKeyframesByProperty(
      selection.selectedKeyframes,
    );
    for (final channel in desired) {
      final propertySelection = TimelineAnimatedPropertySelection(
        layerId: channel.layerId,
        propertyId: channel.propertyId,
      );
      final selectedFrames = selectedFramesByProperty[propertySelection];
      if (selectedFrames == null || selectedFrames.isEmpty) {
        continue;
      }
      channel.keyframes.removeWhere(
        (keyframe) => selectedFrames.contains(keyframe.timeUnits),
      );
    }
    return TimelineGraphWriteBatch(
      label: 'Delete Keyframes',
      touchedProperties: touchedProperties,
      desired: desired,
      nextSelection: selection.copyWith(
        selectedKeyframes: const {},
        keyframeAnchor: () => null,
      ),
    );
  }

  TimelineGraphWriteBatch? _buildPasteBatch({
    required TimelineSelectionState selection,
    required TimelineGraphPasteOperation operation,
  }) {
    if (operation.clipboard.isEmpty) {
      return null;
    }
    var sourceAnchor = operation.clipboard.first.keyframe.timeUnits;
    final targetProperties = <TimelineAnimatedPropertySelection>{};
    final nextSelection = <TimelineKeyframeSelection>{};
    final translated = <_TimelineClipboardWrite>[];
    for (final entry in operation.clipboard) {
      final layer = _layerById(entry.layerId);
      if (layer == null || layer.locked) {
        ref
            .read(timelinePanelControllerProvider.notifier)
            .setErrorMessage('${operation.label} failed: invalid target layer.');
        return null;
      }
      if (entry.keyframe.timeUnits < sourceAnchor) {
        sourceAnchor = entry.keyframe.timeUnits;
      }
    }
    for (final entry in operation.clipboard) {
      final targetTimeUnits =
          (operation.anchorFrame * engineAnimationTimeUnitsPerFrame) +
          (entry.keyframe.timeUnits - sourceAnchor);
      if (targetTimeUnits < 0 ||
          targetTimeUnits >=
              _document.durationFrames * engineAnimationTimeUnitsPerFrame) {
        ref
            .read(timelinePanelControllerProvider.notifier)
            .setErrorMessage(
              '${operation.label} failed: target frame out of range.',
            );
        return null;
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
    final desired = _cloneChannelSnapshots(
      _captureSnapshotsForProperties(targetProperties),
    );
    final desiredByAddress = {
      for (final snapshot in desired) snapshot.graphAddress: snapshot,
    };
    for (final entry in translated) {
      final address = TimelineGraphChannelAddress(
        layerId: entry.layerId,
        propertyId: entry.propertyId,
        componentIndex: entry.componentIndex,
      );
      final channel = desiredByAddress[address];
      if (channel == null) {
        continue;
      }
      channel.keyframes.add(
        EngineAnimationKeyframeSnapshot(
          compositionId: entry.keyframe.compositionId,
          layerId: entry.keyframe.layerId,
          domain: entry.keyframe.domain,
          slotIndex: entry.keyframe.slotIndex,
          componentIndex: entry.keyframe.componentIndex,
          timeUnits: entry.targetTimeUnits,
          value: entry.keyframe.value,
          interpolation: entry.keyframe.interpolation,
          inTangentMode: entry.keyframe.inTangentMode,
          outTangentMode: entry.keyframe.outTangentMode,
          inTangentSlope: entry.keyframe.inTangentSlope,
          outTangentSlope: entry.keyframe.outTangentSlope,
        ),
      );
      channel.keyframes.sort(
        (left, right) => left.timeUnits.compareTo(right.timeUnits),
      );
      if (!_channelKeyframesValid(
        keyframes: channel.keyframes,
        durationFrames: _document.durationFrames,
      )) {
        ref
            .read(timelinePanelControllerProvider.notifier)
            .setErrorMessage(
              '${operation.label} failed: invalid keyframe target.',
            );
        return null;
      }
    }
    final firstSelection = nextSelection.isEmpty ? null : _selectionAnchorFrom(nextSelection);
    final nextPrimary = firstSelection == null
        ? null
        : TimelineAnimatedPropertySelection(
            layerId: firstSelection.layerId,
            propertyId: firstSelection.propertyId,
          );
    return TimelineGraphWriteBatch(
      label: operation.label,
      touchedProperties: targetProperties,
      desired: desired,
      nextSelection: selection.copyWith(
        primaryProperty: () => nextPrimary,
        selectedProperties: _graphPropertiesFromKeyframeSelections(
          nextSelection,
          fallback: nextPrimary,
        ),
        selectedKeyframes: nextSelection,
        keyframeAnchor: () => firstSelection,
        keyframeClipboard: operation.clipboard,
      ),
    );
  }

  Future<void> _commitWriteBatch({
    required int compositionId,
    required TimelineSelectionState beforeSelection,
    required TimelineGraphWriteBatch batch,
  }) async {
    final beforeFocus = state.focus.focusedCurve;
    final before = _captureSnapshotsForProperties(batch.touchedProperties);
    try {
      await _applyChannelSnapshots(
        compositionId,
        batch.desired,
        touchedProperties: batch.touchedProperties,
      );
    } catch (error) {
      ref
          .read(timelinePanelControllerProvider.notifier)
          .setErrorMessage('${batch.label} failed: $error');
      return;
    }
    final after = _captureSnapshotsForProperties(batch.touchedProperties);
    final afterFocus = _resolveFocusAfterEdit(
      selection: batch.nextSelection,
      preferred: beforeFocus,
    );
    ref
        .read(editorHistoryControllerProvider.notifier)
        .recordApplied(
          CallbackHistoryCommand(
            label: batch.label,
            undo: (ref) async {
              await ref
                  .read(timelineGraphControllerProvider.notifier)
                  ._applyChannelSnapshots(
                    compositionId,
                    before,
                    touchedProperties: batch.touchedProperties,
                  );
              ref
                  .read(timelineSelectionControllerProvider.notifier)
                  .restoreState(beforeSelection);
              ref
                  .read(timelineGraphControllerProvider.notifier)
                  .setFocusedCurve(beforeFocus);
            },
            redo: (ref) async {
              await ref
                  .read(timelineGraphControllerProvider.notifier)
                  ._applyChannelSnapshots(
                    compositionId,
                    after,
                    touchedProperties: batch.touchedProperties,
                  );
              ref
                  .read(timelineSelectionControllerProvider.notifier)
                  .restoreState(batch.nextSelection);
              ref
                  .read(timelineGraphControllerProvider.notifier)
                  .setFocusedCurve(afterFocus);
            },
          ),
        );
    ref
        .read(timelineSelectionControllerProvider.notifier)
        .restoreState(batch.nextSelection);
    setFocusedCurve(afterFocus);
    ref.read(timelinePanelControllerProvider.notifier).setErrorMessage(null);
  }

  Future<void> _applyChannelSnapshots(
    int compositionId,
    List<TimelineGraphChannelSnapshot> desired, {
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
      for (final channel in current) channel.graphAddress: channel,
    };
    final desiredByAddress = {
      for (final channel in desired) channel.graphAddress: channel,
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
    await ref
        .read(timelinePanelControllerProvider.notifier)
        .refreshTimelineSnapshot(compositionId);
  }

  void _reconcileGraphState() {
    final availableHidden = {
      for (final address in state.visibility.hiddenChannels)
        if (timelineGraphChannelExists(
          address: address,
          groupsByLayerId: _document.animatedPropertyGroupsByLayerId,
        ))
          address,
    };
    final resolvedFocus = resolveTimelineActiveGraphCurve(
      groupsByLayerId: _document.animatedPropertyGroupsByLayerId,
      selection: _selection,
      graphState: state.copyWith(
        visibility: state.visibility.copyWith(hiddenChannels: availableHidden),
      ),
    );
    final nextState = state.copyWith(
      visibility: state.visibility.copyWith(hiddenChannels: availableHidden),
      focus: state.focus.copyWith(focusedCurve: () => resolvedFocus),
    );
    if (nextState == state) {
      return;
    }
    state = nextState;
  }

  TimelineGraphChannelAddress? _resolveFocusAfterEdit({
    required TimelineSelectionState selection,
    required TimelineGraphChannelAddress? preferred,
  }) {
    if (preferred != null &&
        timelineGraphChannelExists(
          address: preferred,
          groupsByLayerId: _document.animatedPropertyGroupsByLayerId,
        )) {
      return preferred;
    }
    return resolveTimelineActiveGraphCurve(
      groupsByLayerId: _document.animatedPropertyGroupsByLayerId,
      selection: selection,
      graphState: state,
    );
  }

  Map<TimelineAnimatedPropertySelection, Set<int>> _selectedKeyframesByProperty(
    Set<TimelineKeyframeSelection> selection,
  ) {
    final grouped = <TimelineAnimatedPropertySelection, Set<int>>{};
    for (final keyframe in selection) {
      final propertySelection = TimelineAnimatedPropertySelection(
        layerId: keyframe.layerId,
        propertyId: keyframe.propertyId,
      );
      grouped.putIfAbsent(propertySelection, () => <int>{}).add(
        keyframe.timeUnits,
      );
    }
    return grouped;
  }

  List<TimelineGraphChannelSnapshot> _captureSnapshotsForProperties(
    Iterable<TimelineAnimatedPropertySelection> selections,
  ) {
    final snapshots = <TimelineGraphChannelSnapshot>[];
    final visited = <TimelineAnimatedPropertySelection>{};
    for (final selection in selections) {
      if (!visited.add(selection)) {
        continue;
      }
      snapshots.addAll(
        _capturePropertyChannelSnapshots(selection.layerId, selection.propertyId),
      );
    }
    return snapshots;
  }

  List<TimelineGraphChannelSnapshot> _capturePropertyChannelSnapshots(
    int layerId,
    TimelineAnimatedPropertyId propertyId,
  ) {
    final groups = _document.animatedPropertyGroupsByLayerId[layerId] ?? const [];
    return [
      for (final channel in timelineChannelsForProperty(
        groups: groups,
        propertyId: propertyId,
      ))
        TimelineGraphChannelSnapshot(
          layerId: layerId,
          propertyId: propertyId,
          componentIndex: channel.componentIndex,
          keyframes: List<EngineAnimationKeyframeSnapshot>.unmodifiable(
            channel.keyframes,
          ),
        ),
    ];
  }

  List<TimelineGraphChannelSnapshot> _cloneChannelSnapshots(
    List<TimelineGraphChannelSnapshot> snapshots,
  ) {
    return [
      for (final snapshot in snapshots)
        TimelineGraphChannelSnapshot(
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

  List<EngineAnimationKeyframeSnapshot> _applyInterpolationPresetToChannel(
    List<EngineAnimationKeyframeSnapshot> keyframes, {
    required Set<int> selectedTimeUnits,
    required TimelineGraphPreset preset,
  }) {
    if (keyframes.isEmpty) {
      return const [];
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
        TimelineGraphPreset.hold => EngineAnimationInterpolationMode.hold,
        TimelineGraphPreset.linear => EngineAnimationInterpolationMode.linear,
        TimelineGraphPreset.autoBezier =>
          EngineAnimationInterpolationMode.autoBezier,
        TimelineGraphPreset.continuousBezier =>
          EngineAnimationInterpolationMode.continuousBezier,
        TimelineGraphPreset.easeIn ||
        TimelineGraphPreset.easeOut ||
        TimelineGraphPreset.easeInOut =>
          EngineAnimationInterpolationMode.manualBezier,
      };
      final tangentMode = switch (preset) {
        TimelineGraphPreset.autoBezier => EngineAnimationTangentMode.auto,
        TimelineGraphPreset.continuousBezier =>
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
          TimelineGraphPreset.hold || TimelineGraphPreset.linear => 0.0,
          TimelineGraphPreset.autoBezier ||
          TimelineGraphPreset.continuousBezier => _autoKeySlope(
            previous,
            keyframe,
            next,
          ),
          TimelineGraphPreset.easeIn => 0.0,
          TimelineGraphPreset.easeOut => incomingSlope,
          TimelineGraphPreset.easeInOut => 0.0,
        },
        outTangentSlope: switch (preset) {
          TimelineGraphPreset.hold || TimelineGraphPreset.linear => 0.0,
          TimelineGraphPreset.autoBezier ||
          TimelineGraphPreset.continuousBezier => _autoKeySlope(
            previous,
            keyframe,
            next,
          ),
          TimelineGraphPreset.easeIn => outgoingSlope,
          TimelineGraphPreset.easeOut => 0.0,
          TimelineGraphPreset.easeInOut => 0.0,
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
      return const [];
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

  List<TimelineGraphChannelSnapshot> _captureSelectedKeyChannelSnapshots(
    Set<TimelineKeyframeSelection> selection,
  ) {
    final grouped = _selectedKeyframesByProperty(selection);
    final snapshots = <TimelineGraphChannelSnapshot>[];
    for (final entry in grouped.entries) {
      for (final channel in _capturePropertyChannelSnapshots(
        entry.key.layerId,
        entry.key.propertyId,
      )) {
        snapshots.add(
          TimelineGraphChannelSnapshot(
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

  TimelineKeyframeSelection? _selectionAnchorFrom(
    Set<TimelineKeyframeSelection> selection,
  ) {
    return ref
        .read(timelineSelectionControllerProvider.notifier)
        .selectionAnchorFrom(selection);
  }

  Set<TimelineAnimatedPropertySelection> _graphPropertiesFromKeyframeSelections(
    Set<TimelineKeyframeSelection> selection, {
    TimelineAnimatedPropertySelection? fallback,
  }) {
    final built = {
      for (final keyframe in selection)
        TimelineAnimatedPropertySelection(
          layerId: keyframe.layerId,
          propertyId: keyframe.propertyId,
        ),
    };
    if (built.isEmpty && fallback != null) {
      built.add(fallback);
    }
    return built;
  }

  TimelineKeyframeSelection? _shiftSelectionAnchor(
    TimelineKeyframeSelection? anchor,
    int timeDeltaUnits,
    Set<TimelineKeyframeSelection> nextSelection,
  ) {
    if (anchor == null) {
      return _selectionAnchorFrom(nextSelection);
    }
    return TimelineKeyframeSelection(
      layerId: anchor.layerId,
      propertyId: anchor.propertyId,
      timeUnits: anchor.timeUnits + timeDeltaUnits,
    );
  }

  EngineLayerSnapshot? _layerById(int layerId) {
    for (final layer in _document.layers) {
      if (layer.id == layerId) {
        return layer;
      }
    }
    return null;
  }

  TimelinePanelState get _document => ref.read(timelinePanelControllerProvider);

  TimelineSelectionState get _selection =>
      ref.read(timelineSelectionControllerProvider);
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
