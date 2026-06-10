import 'package:animation_app/features/timeline/application/timeline_graph_controller.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_selection_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_virtualization.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';

part 'timeline_selection_controller.g.dart';

@Riverpod(keepAlive: true)
class TimelineSelectionController extends _$TimelineSelectionController {
  @override
  TimelineSelectionState build() => TimelineSelectionState.initial();

  void clear({bool clearClipboard = false}) {
    state = TimelineSelectionState.initial().copyWith(
      keyframeClipboard: clearClipboard ? const [] : state.keyframeClipboard,
    );
    ref.read(timelineGraphControllerProvider.notifier).reconcileState();
  }

  void restoreState(TimelineSelectionState nextState) {
    state = nextState;
    ref.read(timelineGraphControllerProvider.notifier).reconcileState();
  }

  void setKeyframeClipboard(List<TimelineClipboardKeyframe> clipboard) {
    state = state.copyWith(keyframeClipboard: clipboard);
  }

  void selectProperty({
    required int layerId,
    required TimelineAnimatedPropertyId propertyId,
    bool toggle = false,
  }) {
    final document = ref.read(timelinePanelControllerProvider);
    if (!document.layers.any((layer) => layer.id == layerId)) {
      return;
    }
    final selection = TimelineAnimatedPropertySelection(
      layerId: layerId,
      propertyId: propertyId,
    );
    final nextProperties = toggle
        ? Set<TimelineAnimatedPropertySelection>.of(state.selectedProperties)
        : <TimelineAnimatedPropertySelection>{};
    if (toggle && nextProperties.contains(selection)) {
      nextProperties.remove(selection);
    } else {
      nextProperties.add(selection);
    }
    final nextPrimary = nextProperties.isEmpty
        ? null
        : nextProperties.contains(selection)
        ? selection
        : state.primaryProperty != null &&
              nextProperties.contains(state.primaryProperty)
        ? state.primaryProperty
        : nextProperties.last;
    state = state.copyWith(
      primaryProperty: () => nextPrimary,
      selectedProperties: nextProperties,
      selectedKeyframes: const {},
      keyframeAnchor: () => null,
    );
    ref
        .read(timelinePanelControllerProvider.notifier)
        .clearSelectedCelsAndError();
    ref.read(timelineGraphControllerProvider.notifier).reconcileState();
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
    final documentController = ref.read(
      timelinePanelControllerProvider.notifier,
    );
    if (ref.read(timelinePanelControllerProvider).activeLayerId != layer.id) {
      await documentController.selectLayer(layer);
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
    final propertySelection = TimelineAnimatedPropertySelection(
      layerId: layer.id,
      propertyId: propertyId,
    );
    state = state.copyWith(
      primaryProperty: () => propertySelection,
      selectedProperties: _graphPropertiesFromKeyframeSelections(
        nextSelection,
        fallback: propertySelection,
      ),
      selectedKeyframes: nextSelection,
      keyframeAnchor: () =>
          toggle && nextSelection.isEmpty ? null : selectedKey,
    );
    documentController.clearSelectedCelsAndError();
    if (channelAddress != null) {
      ref
          .read(timelineGraphControllerProvider.notifier)
          .setFocusedCurve(channelAddress);
    } else {
      ref.read(timelineGraphControllerProvider.notifier).reconcileState();
    }
    if (ref.read(timelinePanelControllerProvider).activeFrame !=
        selectedKey.frameIndex) {
      await documentController.setActiveFrame(selectedKey.frameIndex);
    }
  }

  void replaceSelectedKeyframes(
    Set<TimelineKeyframeSelection> selection, {
    TimelineKeyframeSelection? anchor,
    TimelineAnimatedPropertySelection? primaryProperty,
  }) {
    final nextPrimary =
        primaryProperty ??
        (selection.isEmpty ? null : _propertySelectionFrom(selection.first));
    state = state.copyWith(
      primaryProperty: () => nextPrimary,
      selectedProperties: _graphPropertiesFromKeyframeSelections(
        selection,
        fallback: nextPrimary,
      ),
      selectedKeyframes: selection,
      keyframeAnchor: () => anchor ?? _selectionAnchorFrom(selection),
    );
    ref
        .read(timelinePanelControllerProvider.notifier)
        .clearSelectedCelsAndError();
    ref.read(timelineGraphControllerProvider.notifier).reconcileState();
  }

  void reconcileDocumentState([TimelinePanelState? document]) {
    _reconcileWithDocument(
      document ?? ref.read(timelinePanelControllerProvider),
    );
  }

  Set<TimelineKeyframeSelection> keyframeSelectionsAtFrame({
    required int layerId,
    required TimelineAnimatedPropertyId propertyId,
    required int frameIndex,
  }) {
    final groups = _groupsForLayer(layerId);
    return timelineKeyframeSelectionsAtFrame(
      layerId: layerId,
      groups: groups,
      propertyId: propertyId,
      frameIndex: frameIndex,
    );
  }

  TimelineKeyframeSelection? selectionAnchorFrom(
    Set<TimelineKeyframeSelection> selection,
  ) {
    return _selectionAnchorFrom(selection);
  }

  TimelineAnimatedPropertySelection propertySelectionFrom(
    TimelineKeyframeSelection selection,
  ) {
    return _propertySelectionFrom(selection);
  }

  void _reconcileWithDocument(TimelinePanelState document) {
    if (document.activeCompositionId == null ||
        document.layers.isEmpty ||
        document.selectedCels.isNotEmpty) {
      if (state.isEmpty) {
        return;
      }
      state = TimelineSelectionState.initial().copyWith(
        keyframeClipboard: state.keyframeClipboard,
      );
      return;
    }
    final availableLayerIds = {for (final layer in document.layers) layer.id};
    final retainedPrimary = _retainedPrimaryProperty(
      current: state.primaryProperty,
      availableLayerIds: availableLayerIds,
    );
    final retainedProperties = _retainedSelectedProperties(
      current: state.selectedProperties,
      availableLayerIds: availableLayerIds,
      retainedPrimary: retainedPrimary,
    );
    final retainedKeys = _retainedSelectedKeyframes(
      current: state.selectedKeyframes,
      availableLayerIds: availableLayerIds,
    );
    final retainedAnchor = _retainedKeyframeAnchor(
      current: state.keyframeAnchor,
      availableLayerIds: availableLayerIds,
      retainedKeys: retainedKeys,
    );
    final nextState = state.copyWith(
      primaryProperty: () => retainedPrimary,
      selectedProperties: retainedProperties,
      selectedKeyframes: retainedKeys,
      keyframeAnchor: () => retainedAnchor,
    );
    if (nextState == state) {
      return;
    }
    state = nextState;
  }

  TimelineAnimatedPropertySelection? _retainedPrimaryProperty({
    required TimelineAnimatedPropertySelection? current,
    required Set<int> availableLayerIds,
  }) {
    if (current == null || !availableLayerIds.contains(current.layerId)) {
      return null;
    }
    return current;
  }

  Set<TimelineAnimatedPropertySelection> _retainedSelectedProperties({
    required Set<TimelineAnimatedPropertySelection> current,
    required Set<int> availableLayerIds,
    required TimelineAnimatedPropertySelection? retainedPrimary,
  }) {
    final retained = {
      for (final selection in current)
        if (availableLayerIds.contains(selection.layerId)) selection,
    };
    if (retainedPrimary != null) {
      retained.add(retainedPrimary);
    }
    return retained;
  }

  Set<TimelineKeyframeSelection> _retainedSelectedKeyframes({
    required Set<TimelineKeyframeSelection> current,
    required Set<int> availableLayerIds,
  }) {
    final retained = <TimelineKeyframeSelection>{};
    for (final selection in current) {
      if (!availableLayerIds.contains(selection.layerId)) {
        continue;
      }
      if (!timelinePropertyHasKeyAtTime(
        groups: _groupsForLayer(selection.layerId),
        propertyId: selection.propertyId,
        timeUnits: selection.timeUnits,
      )) {
        continue;
      }
      retained.add(selection);
    }
    return retained;
  }

  TimelineKeyframeSelection? _retainedKeyframeAnchor({
    required TimelineKeyframeSelection? current,
    required Set<int> availableLayerIds,
    required Set<TimelineKeyframeSelection> retainedKeys,
  }) {
    if (current == null || !availableLayerIds.contains(current.layerId)) {
      return _selectionAnchorFrom(retainedKeys);
    }
    if (!timelinePropertyHasKeyAtTime(
      groups: _groupsForLayer(current.layerId),
      propertyId: current.propertyId,
      timeUnits: current.timeUnits,
    )) {
      return _selectionAnchorFrom(retainedKeys);
    }
    return current;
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

  TimelineAnimatedPropertySelection _propertySelectionFrom(
    TimelineKeyframeSelection selection,
  ) {
    return TimelineAnimatedPropertySelection(
      layerId: selection.layerId,
      propertyId: selection.propertyId,
    );
  }

  TimelineKeyframeSelection? _selectionAnchorFrom(
    Set<TimelineKeyframeSelection> selection,
  ) {
    if (selection.isEmpty) {
      return null;
    }
    final ordered = selection.toList()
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
    return ordered.first;
  }

  Set<TimelineKeyframeSelection> _keyframeRangeSelection(
    TimelineKeyframeSelection target,
  ) {
    final anchor = state.keyframeAnchor;
    if (anchor == null ||
        anchor.layerId != target.layerId ||
        anchor.propertyId != target.propertyId) {
      return {target};
    }
    final byTime = timelineKeyframesByTimeUnits(
      groups: _groupsForLayer(target.layerId),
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

  List<EngineAnimatedPropertyGroupSnapshot> _groupsForLayer(int layerId) {
    return ref
            .read(timelinePanelControllerProvider)
            .animatedPropertyGroupsByLayerId[layerId] ??
        const [];
  }

  int _frameIndexToTimeUnits(int frameIndex) {
    return (frameIndex * engineAnimationTimeUnitsPerFrame).round();
  }
}
