import 'package:animation_app/features/timeline/domain/timeline_graph_state.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:flutter/material.dart' show IconData, Icons;

/// Icon + tooltip constants for graph-mode interpolation buttons.
///
/// The toolbar renders 4 inline icons (Hold / Linear / Auto / Easy) and
/// a fifth overflow button that opens a popover with the remaining
/// interpolation presets.
class TimelineGraphInterpIcons {
  const TimelineGraphInterpIcons._();

  // Inline (visible in the toolbar row).
  static const IconData holdIcon = Icons.rectangle;
  static const String holdTooltip = 'Hold keyframe';

  static const IconData linearIcon = Icons.linear_scale;
  static const String linearTooltip = 'Linear keyframe';

  static const IconData autoIcon = Icons.auto_awesome;
  static const String autoTooltip = 'Auto Bezier';

  static const IconData easyIcon = Icons.gesture;
  static const String easyTooltip = 'Easy Ease';

  // Overflow (popover rows).
  static const IconData continuousIcon = Icons.show_chart;
  static const String continuousTooltip = 'Continuous Bezier';

  static const IconData easeInIcon = Icons.trending_up;
  static const String easeInTooltip = 'Ease In';

  static const IconData easeOutIcon = Icons.trending_down;
  static const String easeOutTooltip = 'Ease Out';

  static const IconData easeInOutIcon = Icons.swap_horiz;
  static const String easeInOutTooltip = 'Ease In/Out';

  static const IconData manualIcon = Icons.tune;
  static const String manualTooltip = 'Manual Bezier';
}

/// Map a [TimelineGraphPreset] to the engine [EngineAnimationInterpolationMode]
/// it ultimately writes. Mirrors `_applyInterpolationPresetToChannel` in
/// `timeline_graph_controller.dart` so the active-state tint can be computed
/// without re-running the full preset pipeline.
EngineAnimationInterpolationMode? timelineGraphPresetToEngineMode(
  TimelineGraphPreset preset,
) {
  return switch (preset) {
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
}

/// Inline toolbar presets, in left-to-right display order.
const List<TimelineGraphPreset> timelineGraphInlinePresets = [
  TimelineGraphPreset.hold,
  TimelineGraphPreset.linear,
  TimelineGraphPreset.autoBezier,
  // "Easy" maps to easeInOut per the AE metaphor.
  TimelineGraphPreset.easeInOut,
];

/// Overflow popover presets, in top-to-bottom display order.
///
/// Note: `easeInOut` is the inline "Easy" button, so it is intentionally
/// excluded here to avoid duplicate widget keys with the inline row.
const List<TimelineGraphPreset> timelineGraphOverflowPresets = [
  TimelineGraphPreset.continuousBezier,
  TimelineGraphPreset.easeIn,
  TimelineGraphPreset.easeOut,
];

/// Tooltip for an inline preset.
String timelineGraphInlineTooltip(TimelineGraphPreset preset) {
  return switch (preset) {
    TimelineGraphPreset.hold => TimelineGraphInterpIcons.holdTooltip,
    TimelineGraphPreset.linear => TimelineGraphInterpIcons.linearTooltip,
    TimelineGraphPreset.autoBezier => TimelineGraphInterpIcons.autoTooltip,
    TimelineGraphPreset.easeInOut => TimelineGraphInterpIcons.easyTooltip,
    _ => '',
  };
}

/// Tooltip for an overflow preset.
String timelineGraphOverflowTooltip(TimelineGraphPreset preset) {
  return switch (preset) {
    TimelineGraphPreset.continuousBezier =>
      TimelineGraphInterpIcons.continuousTooltip,
    TimelineGraphPreset.easeIn => TimelineGraphInterpIcons.easeInTooltip,
    TimelineGraphPreset.easeOut => TimelineGraphInterpIcons.easeOutTooltip,
    TimelineGraphPreset.easeInOut => TimelineGraphInterpIcons.easeInOutTooltip,
    _ => '',
  };
}
