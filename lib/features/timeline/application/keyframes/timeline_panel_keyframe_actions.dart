part of '../timeline_panel_controller.dart';

// Extension methods on a Riverpod Notifier subclass are semantically the same
// as instance methods, but the analyzer still treats them as external and
// reports the protected/visibleForTesting members. The warnings are noise
// here; the extension can only be applied to TimelinePanelController.
// ignore_for_file: invalid_use_of_protected_member, invalid_use_of_visible_for_testing_member

extension TimelinePanelKeyframeActions on TimelinePanelController {
  // Called by editor hotkeys, graph toolbar, track names panel. Keep provider facade stable.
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
      errorMessage: () => null,
    );
    ref
        .read(timelineSelectionControllerProvider.notifier)
        .replaceSelectedKeyframes(
          _keyframeSelectionsAtFrame(
            layerId: layerId,
            propertyId: firstAnimatedProperty,
            frameIndex: state.activeFrame,
          ),
          anchor: TimelineKeyframeSelection(
            layerId: layerId,
            propertyId: firstAnimatedProperty,
            frameIndex: state.activeFrame,
          ),
          primaryProperty: TimelineAnimatedPropertySelection(
            layerId: layerId,
            propertyId: firstAnimatedProperty,
          ),
        );
    ref
        .read(timelineGraphControllerProvider.notifier)
        .setFocusedCurve(firstGraphChannel);
  }

  // Called by right fx panel. Keep provider facade stable.
  Future<void> togglePropertyAnimationForLayer({
    required EngineLayerSnapshot layer,
    required TimelineTransformPropertyId propertyId,
  }) async {
    await toggleAnimatedPropertyForLayer(
      layer: layer,
      propertyId: propertyId.animatedProperty,
    );
  }

  // Called by right fx panel. Keep provider facade stable.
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
    final nextProperty = after.isEmpty
        ? null
        : TimelineAnimatedPropertySelection(
            layerId: layer.id,
            propertyId: propertyId,
          );
    final nextSelection = after.isEmpty
        ? const <TimelineKeyframeSelection>{}
        : _keyframeSelectionsAtFrame(
            layerId: layer.id,
            propertyId: propertyId,
            frameIndex: state.activeFrame,
          );
    ref
        .read(timelineSelectionControllerProvider.notifier)
        .replaceSelectedKeyframes(
          nextSelection,
          anchor: after.isEmpty
              ? null
              : TimelineKeyframeSelection(
                  layerId: layer.id,
                  propertyId: propertyId,
                  frameIndex: state.activeFrame,
                ),
          primaryProperty: nextProperty,
        );
    ref
        .read(timelineGraphControllerProvider.notifier)
        .setFocusedCurve(
          nextProperty == null
              ? null
              : _resolveGraphChannelForProperty(nextProperty),
        );
    state = state.copyWith(errorMessage: () => null);
  }

  // Called by right fx panel key toggle. Keep provider facade stable.
  Future<void> toggleSelectedPropertyKeyAtCurrentFrame() async {
    final selection = _selectionState.primaryProperty;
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

  // Called by right fx panel. Keep provider facade stable.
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
    final beforeSelection = _selectionState.selectedKeyframes;
    final beforeAnchor = _selectionState.keyframeAnchor;
    final beforeProperty = _selectionState.primaryProperty;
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
                    .read(timelineSelectionControllerProvider.notifier)
                    .replaceSelectedKeyframes(
                      operationSelection,
                      anchor: operationSelection.isEmpty
                          ? null
                          : TimelineKeyframeSelection(
                              layerId: layer.id,
                              propertyId: propertyId,
                              frameIndex: operationFrame,
                            ),
                      primaryProperty: operationSelection.isEmpty
                          ? null
                          : TimelineAnimatedPropertySelection(
                              layerId: layer.id,
                              propertyId: propertyId,
                            ),
                    );
                return;
              }
              ref
                  .read(timelineSelectionControllerProvider.notifier)
                  .replaceSelectedKeyframes(
                    beforeSelection,
                    anchor: beforeAnchor,
                    primaryProperty: beforeProperty,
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
                    .read(timelineSelectionControllerProvider.notifier)
                    .replaceSelectedKeyframes(
                      const {},
                      anchor: null,
                      primaryProperty: null,
                    );
                return;
              }
              ref
                  .read(timelineSelectionControllerProvider.notifier)
                  .replaceSelectedKeyframes(
                    afterSelection,
                    anchor: afterAnchor,
                    primaryProperty: afterProperty,
                  );
            },
          ),
        );
    ref
        .read(timelineSelectionControllerProvider.notifier)
        .replaceSelectedKeyframes(
          _keyframeSelectionsAtFrame(
            layerId: layer.id,
            propertyId: propertyId,
            frameIndex: state.activeFrame,
          ),
          anchor: TimelineKeyframeSelection(
            layerId: layer.id,
            propertyId: propertyId,
            frameIndex: state.activeFrame,
          ),
          primaryProperty: TimelineAnimatedPropertySelection(
            layerId: layer.id,
            propertyId: propertyId,
          ),
        );
    state = state.copyWith(errorMessage: () => null);
  }

  // Called by editor hotkeys. Keep provider facade stable.
  Future<void> jumpToPreviousKeyframe() async {
    await _jumpToAdjacentKeyframe(direction: -1);
  }

  // Called by editor hotkeys. Keep provider facade stable.
  Future<void> jumpToNextKeyframe() async {
    await _jumpToAdjacentKeyframe(direction: 1);
  }

  // Called by right fx panel and graph toolbar/popovers. Keep provider facade stable.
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

  TimelineGraphChannelAddress? _resolveGraphChannelForProperty(
    TimelineAnimatedPropertySelection? selection,
  ) {
    if (selection == null) {
      return null;
    }
    final current = ref
        .read(timelineGraphControllerProvider)
        .focus
        .focusedCurve;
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
    final targetProperty = propertySelection ?? _selectionState.primaryProperty;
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
        ref
            .read(timelineSelectionControllerProvider.notifier)
            .replaceSelectedKeyframes(
              _keyframeSelectionsAtFrame(
                layerId: targetProperty.layerId,
                propertyId: targetProperty.propertyId,
                frameIndex: targetFrame,
              ),
              anchor: TimelineKeyframeSelection(
                layerId: targetProperty.layerId,
                propertyId: targetProperty.propertyId,
                frameIndex: targetFrame,
              ),
              primaryProperty: targetProperty,
            );
        state = state.copyWith(errorMessage: () => null);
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
