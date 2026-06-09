import 'package:animation_app/features/timeline/domain/timeline_virtualization.dart';

enum TimelineGraphView { value, speed }

enum TimelineGraphPreset {
  hold,
  linear,
  autoBezier,
  continuousBezier,
  easeIn,
  easeOut,
  easeInOut,
}

class TimelineGraphFocus {
  const TimelineGraphFocus({required this.focusedCurve});

  factory TimelineGraphFocus.initial() =>
      const TimelineGraphFocus(focusedCurve: null);

  final TimelineGraphChannelAddress? focusedCurve;

  TimelineGraphFocus copyWith({
    TimelineGraphChannelAddress? Function()? focusedCurve,
  }) {
    return TimelineGraphFocus(
      focusedCurve: focusedCurve != null ? focusedCurve() : this.focusedCurve,
    );
  }
}

class TimelineGraphVisibility {
  const TimelineGraphVisibility({
    required this.selectedOnly,
    required this.hiddenChannels,
  });

  factory TimelineGraphVisibility.initial() => const TimelineGraphVisibility(
    selectedOnly: true,
    hiddenChannels: {},
  );

  final bool selectedOnly;
  final Set<TimelineGraphChannelAddress> hiddenChannels;

  TimelineGraphVisibility copyWith({
    bool? selectedOnly,
    Set<TimelineGraphChannelAddress>? hiddenChannels,
  }) {
    return TimelineGraphVisibility(
      selectedOnly: selectedOnly ?? this.selectedOnly,
      hiddenChannels: hiddenChannels ?? this.hiddenChannels,
    );
  }
}

class TimelineGraphState {
  const TimelineGraphState({
    required this.view,
    required this.snapToFrames,
    required this.focus,
    required this.visibility,
  });

  factory TimelineGraphState.initial() => TimelineGraphState(
    view: TimelineGraphView.value,
    snapToFrames: true,
    focus: TimelineGraphFocus.initial(),
    visibility: TimelineGraphVisibility.initial(),
  );

  final TimelineGraphView view;
  final bool snapToFrames;
  final TimelineGraphFocus focus;
  final TimelineGraphVisibility visibility;

  TimelineGraphState copyWith({
    TimelineGraphView? view,
    bool? snapToFrames,
    TimelineGraphFocus? focus,
    TimelineGraphVisibility? visibility,
  }) {
    return TimelineGraphState(
      view: view ?? this.view,
      snapToFrames: snapToFrames ?? this.snapToFrames,
      focus: focus ?? this.focus,
      visibility: visibility ?? this.visibility,
    );
  }
}
