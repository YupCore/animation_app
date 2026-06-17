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
    final expandedTransformLayerIds = Set<int>.from(
      state.expandedTransformLayerIds,
    )..add(layerId);
    state = state.copyWith(
      expandedLayerIds: expandedLayerIds,
      expandedTransformLayerIds: expandedTransformLayerIds,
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
    if (compositionId == null || isLayerEditLocked(layer)) {
      return;
    }
    final before = captureTimelinePropertyChannelSnapshots(
      layerId: layer.id,
      propertyId: propertyId,
      readGroupsByLayerId: () => state.animatedPropertyGroupsByLayerId,
    );
    final transformProperty = propertyId.transformProperty;
    final autoCreateAudioChannels =
        propertyId.domain == EngineAnimatedPropertyDomain.layerAudio;
    final autoCreateMaskChannels =
        propertyId.domain == EngineAnimatedPropertyDomain.layerMask;
    final effectAddress = _effectCommandAddressForLayerProperty(
      layerId: layer.id,
      propertyId: propertyId,
    );
    final autoCreateEffectChannels = effectAddress != null;
    if (before.isEmpty &&
        transformProperty == null &&
        !autoCreateAudioChannels &&
        !autoCreateMaskChannels &&
        !autoCreateEffectChannels) {
      state = state.copyWith(
        errorMessage: () => 'Effect animation metadata is unavailable.',
      );
      return;
    }
    if (state.activeLayerId != layer.id) {
      await selectLayer(layer);
    }
    try {
      if (before.isEmpty &&
          (transformProperty != null ||
              autoCreateAudioChannels ||
              autoCreateMaskChannels ||
              autoCreateEffectChannels)) {
        final componentIndexes = propertyId.componentIndexFilter != null
            ? [propertyId.componentIndexFilter!]
            : [
                for (
                  var componentIndex = 0;
                  componentIndex <
                      (transformProperty?.componentCount ??
                          propertyId.componentCount);
                  componentIndex += 1
                )
                  componentIndex,
              ];
        for (final componentIndex in componentIndexes) {
          await ref
              .read(engineServiceProvider.notifier)
              .togglePropertyAnimation(
                compositionId: compositionId,
                layerId: layer.id,
                domain: propertyId.domain,
                slotIndex: propertyId.slotIndex,
                componentIndex: componentIndex,
                effectInstanceId: effectAddress?.effectInstanceId,
                effectParameterId: effectAddress?.effectParameterId ?? '',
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
                effectInstanceId: effectAddress?.effectInstanceId,
                effectParameterId: effectAddress?.effectParameterId ?? '',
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
    final after = captureTimelinePropertyChannelSnapshots(
      layerId: layer.id,
      propertyId: propertyId,
      readGroupsByLayerId: () => state.animatedPropertyGroupsByLayerId,
    );
    ref
        .read(editorHistoryControllerProvider.notifier)
        .recordApplied(
          CallbackHistoryCommand(
            label: before.isEmpty ? 'Enable Animation' : 'Disable Animation',
            undo: (ref) async {
              await applyTimelineChannelSnapshots(
                ref.read(engineServiceProvider.notifier),
                compositionId,
                before,
                touchedProperties: {
                  TimelineAnimatedPropertySelection(
                    layerId: layer.id,
                    propertyId: propertyId,
                  ),
                },
                readGroupsByLayerId: () => ref
                    .read(timelinePanelControllerProvider)
                    .animatedPropertyGroupsByLayerId,
              );
              await ref
                  .read(timelinePanelControllerProvider.notifier)
                  ._refreshTimelineOnly(compositionId);
            },
            redo: (ref) async {
              await applyTimelineChannelSnapshots(
                ref.read(engineServiceProvider.notifier),
                compositionId,
                after,
                touchedProperties: {
                  TimelineAnimatedPropertySelection(
                    layerId: layer.id,
                    propertyId: propertyId,
                  ),
                },
                readGroupsByLayerId: () => ref
                    .read(timelinePanelControllerProvider)
                    .animatedPropertyGroupsByLayerId,
              );
              await ref
                  .read(timelinePanelControllerProvider.notifier)
                  ._refreshTimelineOnly(compositionId);
            },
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
    if (compositionId == null || isLayerEditLocked(layer)) {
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
      if (transformProperty == null &&
          propertyId.domain != EngineAnimatedPropertyDomain.layerAudio &&
          _effectCommandAddressForLayerProperty(
                layerId: layer.id,
                propertyId: propertyId,
              ) ==
              null) {
        state = state.copyWith(
          errorMessage: () => 'Effect animation metadata is unavailable.',
        );
        return;
      }
      if (transformProperty != null) {
        await togglePropertyAnimationForLayer(
          layer: layer,
          propertyId: transformProperty,
        );
      } else {
        await toggleAnimatedPropertyForLayer(
          layer: layer,
          propertyId: propertyId,
        );
      }
      return;
    }
    final before = captureTimelinePropertyChannelSnapshots(
      layerId: layer.id,
      propertyId: propertyId,
      readGroupsByLayerId: () => state.animatedPropertyGroupsByLayerId,
    );
    final effectAddress = _effectCommandAddressForLayerProperty(
      layerId: layer.id,
      propertyId: propertyId,
    );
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
                effectInstanceId: effectAddress?.effectInstanceId,
                effectParameterId: effectAddress?.effectParameterId ?? '',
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
                effectInstanceId: effectAddress?.effectInstanceId,
                effectParameterId: effectAddress?.effectParameterId ?? '',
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
    final after = captureTimelinePropertyChannelSnapshots(
      layerId: layer.id,
      propertyId: propertyId,
      readGroupsByLayerId: () => state.animatedPropertyGroupsByLayerId,
    );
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
              await applyTimelineChannelSnapshots(
                ref.read(engineServiceProvider.notifier),
                compositionId,
                before,
                touchedProperties: {
                  TimelineAnimatedPropertySelection(
                    layerId: layer.id,
                    propertyId: propertyId,
                  ),
                },
                readGroupsByLayerId: () => ref
                    .read(timelinePanelControllerProvider)
                    .animatedPropertyGroupsByLayerId,
              );
              await ref
                  .read(timelinePanelControllerProvider.notifier)
                  ._refreshTimelineOnly(compositionId);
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
              await applyTimelineChannelSnapshots(
                ref.read(engineServiceProvider.notifier),
                compositionId,
                after,
                touchedProperties: {
                  TimelineAnimatedPropertySelection(
                    layerId: layer.id,
                    propertyId: propertyId,
                  ),
                },
                readGroupsByLayerId: () => ref
                    .read(timelinePanelControllerProvider)
                    .animatedPropertyGroupsByLayerId,
              );
              await ref
                  .read(timelinePanelControllerProvider.notifier)
                  ._refreshTimelineOnly(compositionId);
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
    final effectAddress = _effectCommandAddressForLayerProperty(
      layerId: layer.id,
      propertyId: propertyId,
    );
    if (effectAddress != null) {
      final descriptor = findEffectAnimatedPropertyDescriptor(
        stack: state.effectStacksByLayerId[layer.id],
        packagesById: state.effectPackagesById,
        propertyId: propertyId,
      );
      final effect = state.effectStacksByLayerId[layer.id]?.effects
          .where(
            (candidate) =>
                candidate.effectInstanceId == effectAddress.effectInstanceId,
          )
          .firstOrNull;
      final value = effect?.parameters[effectAddress.effectParameterId];
      if (value is num) {
        return value.toDouble();
      }
      if (value is bool) {
        return value ? 1.0 : 0.0;
      }
      if (value is List<Object?> &&
          componentIndex >= 0 &&
          componentIndex < value.length) {
        final componentValue = value[componentIndex];
        if (componentValue is num) {
          return componentValue.toDouble();
        }
      }
      if (descriptor != null &&
          componentIndex >= 0 &&
          componentIndex < descriptor.componentLabels.length) {
        return 0;
      }
    }
    if (propertyId.domain == EngineAnimatedPropertyDomain.layerMask) {
      final slots = state.maskStacksByTargetLayerId[layer.id]?.slots;
      final slot =
          slots != null &&
              propertyId.slotIndex >= 0 &&
              propertyId.slotIndex < slots.length
          ? slots[propertyId.slotIndex]
          : null;
      if (slot == null) {
        return 0;
      }
      return switch (componentIndex) {
        0 => slot.opacity,
        1 => slot.featherRadius,
        _ => 0,
      };
    }
    final groups = state.animatedPropertyGroupsByLayerId[layer.id] ?? const [];
    return timelineSamplePropertyComponentValue(
      layer: layer,
      groups: groups,
      propertyId: propertyId,
      componentIndex: componentIndex,
      frameIndex: state.activeFrame,
    );
  }

  ({int effectInstanceId, String effectParameterId})?
  _effectCommandAddressForLayerProperty({
    required int layerId,
    required TimelineAnimatedPropertyId propertyId,
  }) {
    if (propertyId.domain != EngineAnimatedPropertyDomain.layerEffect) {
      return null;
    }
    final effectInstanceId = propertyId.effectInstanceId;
    final effectParameterId = propertyId.effectParameterId;
    if (effectInstanceId != null &&
        effectInstanceId > 0 &&
        effectParameterId != null &&
        effectParameterId.isNotEmpty) {
      return (
        effectInstanceId: effectInstanceId,
        effectParameterId: effectParameterId,
      );
    }
    final descriptor = findEffectAnimatedPropertyDescriptor(
      stack: state.effectStacksByLayerId[layerId],
      packagesById: state.effectPackagesById,
      propertyId: propertyId,
    );
    if (descriptor == null) {
      return null;
    }
    return (
      effectInstanceId: descriptor.effectInstanceId,
      effectParameterId: descriptor.parameterId,
    );
  }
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
