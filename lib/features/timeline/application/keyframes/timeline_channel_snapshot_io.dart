// Shared graph channel snapshot IO used by both the timeline panel keyframe
// actions and the graph controller. The previous design had parallel private
// implementations in each controller (panel `_TimelineChannelSnapshot` /
// `_TimelineChannelAddress` / `_TimelineTangentWrite` and graph
// `_TimelineTangentWrite`); they are now unified on the public
// `TimelineGraphChannelSnapshot` from `timeline_graph_edit.dart` and the
// public `TimelineGraphChannelAddress` from `timeline_virtualization.dart`.
//
// The functions take an explicit `readGroupsByLayerId` callback so the file
// does not import the controller state directly; both controllers already
// own a `ref` and can pass `() => state.animatedPropertyGroupsByLayerId`.
import 'package:animation_app/features/timeline/domain/timeline_graph_edit.dart';
import 'package:animation_app/features/timeline/domain/timeline_virtualization.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';

/// Tangent write key used to coalesce same-tangent keyframes in a single
/// native `setKeyframeTangents` call. Structurally equal records group
/// cleanly via the default record equality and hashCode.
typedef TimelineTangentWrite = ({
  EngineAnimationTangentMode inTangentMode,
  EngineAnimationTangentMode outTangentMode,
  double inTangentSlope,
  double outTangentSlope,
  double inTangentFrameDelta,
  double outTangentFrameDelta,
});

/// Capture one snapshot per component channel of every property in
/// [selections]. Duplicate selections are deduped.
List<TimelineGraphChannelSnapshot> captureTimelineChannelSnapshots(
  Iterable<TimelineAnimatedPropertySelection> selections, {
  required Map<int, List<EngineAnimatedPropertyGroupSnapshot>> Function()
  readGroupsByLayerId,
}) {
  final snapshots = <TimelineGraphChannelSnapshot>[];
  final visited = <TimelineAnimatedPropertySelection>{};
  for (final selection in selections) {
    if (!visited.add(selection)) {
      continue;
    }
    snapshots.addAll(
      captureTimelinePropertyChannelSnapshots(
        layerId: selection.layerId,
        propertyId: selection.propertyId,
        readGroupsByLayerId: readGroupsByLayerId,
      ),
    );
  }
  return snapshots;
}

/// Capture one snapshot per component channel of a single property.
List<TimelineGraphChannelSnapshot> captureTimelinePropertyChannelSnapshots({
  required int layerId,
  required TimelineAnimatedPropertyId propertyId,
  required Map<int, List<EngineAnimatedPropertyGroupSnapshot>> Function()
  readGroupsByLayerId,
}) {
  final groups = readGroupsByLayerId()[layerId] ?? const [];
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

/// Diff the current state against [desired] and issue native commands to
/// make the engine match. Coalesces delete / set / interpolation / tangent
/// operations by address and by tangent signature to keep the round-trip
/// count low.
///
/// Returns when all native commands have resolved. Caller is responsible
/// for refreshing the timeline afterwards.
Future<void> applyTimelineChannelSnapshots(
  EngineService engine,
  int compositionId,
  List<TimelineGraphChannelSnapshot> desired, {
  required Set<TimelineAnimatedPropertySelection> touchedProperties,
  required Map<int, List<EngineAnimatedPropertyGroupSnapshot>> Function()
  readGroupsByLayerId,
}) async {
  final targetProperties = {
    ...touchedProperties,
    for (final channel in desired)
      TimelineAnimatedPropertySelection(
        layerId: channel.layerId,
        propertyId: channel.propertyId,
      ),
  };
  final current = captureTimelineChannelSnapshots(
    targetProperties,
    readGroupsByLayerId: readGroupsByLayerId,
  );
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
      await engine.deletePropertyKeyframes(
        compositionId: compositionId,
        layerId: address.layerId,
        domain: address.propertyId.domain,
        slotIndex: address.propertyId.slotIndex,
        componentIndex: address.componentIndex,
        timeUnits: deleteFrames,
        effectInstanceId: address.propertyId.effectInstanceId,
        effectParameterId: address.propertyId.effectParameterId ?? '',
      );
    }
    for (final keyframe in desiredFrames.values) {
      await engine.setPropertyKeyframe(
        compositionId: compositionId,
        layerId: address.layerId,
        domain: address.propertyId.domain,
        slotIndex: address.propertyId.slotIndex,
        componentIndex: address.componentIndex,
        timeUnits: keyframe.timeUnits,
        value: keyframe.value,
        effectInstanceId: address.propertyId.effectInstanceId,
        effectParameterId: address.propertyId.effectParameterId ?? '',
      );
    }
    final framesByInterpolation =
        <EngineAnimationInterpolationMode, List<int>>{};
    final framesByTangents = <TimelineTangentWrite, List<int>>{};
    for (final keyframe in desiredFrames.values) {
      framesByInterpolation
          .putIfAbsent(keyframe.interpolation, () => <int>[])
          .add(keyframe.timeUnits);
      framesByTangents
          .putIfAbsent((
            inTangentMode: keyframe.inTangentMode,
            outTangentMode: keyframe.outTangentMode,
            inTangentSlope: keyframe.inTangentSlope,
            outTangentSlope: keyframe.outTangentSlope,
            inTangentFrameDelta: keyframe.inTangentFrameDelta,
            outTangentFrameDelta: keyframe.outTangentFrameDelta,
          ), () => <int>[])
          .add(keyframe.timeUnits);
    }
    for (final entry in framesByInterpolation.entries) {
      await engine.setKeyframeInterpolation(
        compositionId: compositionId,
        layerId: address.layerId,
        domain: address.propertyId.domain,
        slotIndex: address.propertyId.slotIndex,
        componentIndex: address.componentIndex,
        timeUnits: entry.value,
        interpolation: entry.key,
        effectInstanceId: address.propertyId.effectInstanceId,
        effectParameterId: address.propertyId.effectParameterId ?? '',
      );
    }
    for (final entry in framesByTangents.entries) {
      await engine.setKeyframeTangents(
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
        inTangentFrameDelta: entry.key.inTangentFrameDelta,
        outTangentFrameDelta: entry.key.outTangentFrameDelta,
        effectInstanceId: address.propertyId.effectInstanceId,
        effectParameterId: address.propertyId.effectParameterId ?? '',
      );
    }
  }
}
