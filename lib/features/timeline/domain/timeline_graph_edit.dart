import 'package:animation_app/features/timeline/domain/timeline_graph_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_selection_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_virtualization.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';

class TimelineGraphEditTransaction {
  const TimelineGraphEditTransaction({
    required this.selection,
    required this.operation,
  });

  final TimelineSelectionState selection;
  final TimelineGraphEditOperation operation;
}

sealed class TimelineGraphEditOperation {
  const TimelineGraphEditOperation();

  String get historyLabel;
}

final class TimelineGraphMoveOperation extends TimelineGraphEditOperation {
  const TimelineGraphMoveOperation({
    this.valueDeltaByChannel = const {},
    this.timeDeltaUnits = 0,
  });

  final Map<TimelineGraphChannelAddress, double> valueDeltaByChannel;
  final int timeDeltaUnits;

  @override
  String get historyLabel => 'Edit Graph Keys';
}

final class TimelineGraphInterpolationPresetOperation
    extends TimelineGraphEditOperation {
  const TimelineGraphInterpolationPresetOperation({required this.preset});

  final TimelineGraphPreset preset;

  @override
  String get historyLabel => 'Graph Interpolation';
}

final class TimelineGraphInterpolationModeOperation
    extends TimelineGraphEditOperation {
  const TimelineGraphInterpolationModeOperation({required this.interpolation});

  final EngineAnimationInterpolationMode interpolation;

  @override
  String get historyLabel => 'Set Keyframe Interpolation';
}

final class TimelineGraphTangentWriteOperation
    extends TimelineGraphEditOperation {
  const TimelineGraphTangentWriteOperation({
    required this.channelAddress,
    required this.timeUnits,
    required this.inTangentMode,
    required this.outTangentMode,
    required this.inTangentSlope,
    required this.outTangentSlope,
    required this.inTangentFrameDelta,
    required this.outTangentFrameDelta,
  });

  final TimelineGraphChannelAddress channelAddress;
  final int timeUnits;
  final EngineAnimationTangentMode inTangentMode;
  final EngineAnimationTangentMode outTangentMode;
  final double inTangentSlope;
  final double outTangentSlope;
  final double inTangentFrameDelta;
  final double outTangentFrameDelta;

  @override
  String get historyLabel => 'Edit Keyframe Tangents';
}

final class TimelineGraphDeleteOperation extends TimelineGraphEditOperation {
  const TimelineGraphDeleteOperation();

  @override
  String get historyLabel => 'Delete Keyframes';
}

final class TimelineGraphPasteOperation extends TimelineGraphEditOperation {
  const TimelineGraphPasteOperation({
    required this.clipboard,
    required this.anchorFrame,
    required this.label,
  });

  final List<TimelineClipboardKeyframe> clipboard;
  final int anchorFrame;
  final String label;

  @override
  String get historyLabel => label;
}

class TimelineGraphWriteBatch {
  const TimelineGraphWriteBatch({
    required this.label,
    required this.touchedProperties,
    required this.desired,
    required this.nextSelection,
  });

  final String label;
  final Set<TimelineAnimatedPropertySelection> touchedProperties;
  final List<TimelineGraphChannelSnapshot> desired;
  final TimelineSelectionState nextSelection;
}

class TimelineGraphChannelSnapshot {
  const TimelineGraphChannelSnapshot({
    required this.layerId,
    required this.propertyId,
    required this.componentIndex,
    required this.keyframes,
  });

  final int layerId;
  final TimelineAnimatedPropertyId propertyId;
  final int componentIndex;
  final List<EngineAnimationKeyframeSnapshot> keyframes;

  TimelineGraphChannelAddress get graphAddress => TimelineGraphChannelAddress(
    layerId: layerId,
    propertyId: propertyId,
    componentIndex: componentIndex,
  );
}
