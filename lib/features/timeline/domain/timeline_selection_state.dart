import 'package:animation_app/features/timeline/domain/timeline_virtualization.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';

class TimelineClipboardKeyframe {
  const TimelineClipboardKeyframe({
    required this.layerId,
    required this.propertyId,
    required this.componentIndex,
    required this.keyframe,
  });

  final int layerId;
  final TimelineAnimatedPropertyId propertyId;
  final int componentIndex;
  final EngineAnimationKeyframeSnapshot keyframe;

  @override
  bool operator ==(Object other) {
    return other is TimelineClipboardKeyframe &&
        other.layerId == layerId &&
        other.propertyId == propertyId &&
        other.componentIndex == componentIndex &&
        other.keyframe == keyframe;
  }

  @override
  int get hashCode =>
      Object.hash(layerId, propertyId, componentIndex, keyframe);
}

class TimelineSelectionState {
  const TimelineSelectionState({
    required this.primaryProperty,
    required this.selectedProperties,
    required this.selectedKeyframes,
    required this.keyframeAnchor,
    required this.keyframeClipboard,
  });

  factory TimelineSelectionState.initial() => const TimelineSelectionState(
    primaryProperty: null,
    selectedProperties: {},
    selectedKeyframes: {},
    keyframeAnchor: null,
    keyframeClipboard: [],
  );

  final TimelineAnimatedPropertySelection? primaryProperty;
  final Set<TimelineAnimatedPropertySelection> selectedProperties;
  final Set<TimelineKeyframeSelection> selectedKeyframes;
  final TimelineKeyframeSelection? keyframeAnchor;
  final List<TimelineClipboardKeyframe> keyframeClipboard;

  bool get isEmpty =>
      primaryProperty == null &&
      selectedProperties.isEmpty &&
      selectedKeyframes.isEmpty &&
      keyframeAnchor == null;

  TimelineSelectionState copyWith({
    TimelineAnimatedPropertySelection? Function()? primaryProperty,
    Set<TimelineAnimatedPropertySelection>? selectedProperties,
    Set<TimelineKeyframeSelection>? selectedKeyframes,
    TimelineKeyframeSelection? Function()? keyframeAnchor,
    List<TimelineClipboardKeyframe>? keyframeClipboard,
  }) {
    return TimelineSelectionState(
      primaryProperty: primaryProperty != null
          ? primaryProperty()
          : this.primaryProperty,
      selectedProperties: selectedProperties ?? this.selectedProperties,
      selectedKeyframes: selectedKeyframes ?? this.selectedKeyframes,
      keyframeAnchor: keyframeAnchor != null
          ? keyframeAnchor()
          : this.keyframeAnchor,
      keyframeClipboard: keyframeClipboard ?? this.keyframeClipboard,
    );
  }
}
