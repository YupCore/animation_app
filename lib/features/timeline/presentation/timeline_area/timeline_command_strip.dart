import 'dart:async';

import 'package:animation_app/features/timeline/application/timeline_graph_controller.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/application/timeline_selection_controller.dart';
import 'package:animation_app/features/timeline/domain/timeline_graph_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_virtualization.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_command_controls.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_command_popovers.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_graph_viewport_controller.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' hide IconButton;

class TimelineCommandStrip extends ConsumerWidget {
  const TimelineCommandStrip({
    required this.graphViewportController,
    super.key,
  });

  final TimelineGraphViewportController graphViewportController;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final timeline = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => (
          state.viewMode,
          state.activeLayerId,
          state.layers,
          state.rasterLayerTimelinesByLayerId,
          state.playbackActive,
          state.onionSkin,
          state.activeFrame,
          state.fpsNumerator,
          state.fpsDenominator,
          state.durationFrames,
          state.animatedPropertyGroupsByLayerId,
        ),
      ),
    );
    final selection = ref.watch(
      timelineSelectionControllerProvider.select(
        (state) => (
          state.primaryProperty,
          state.selectedProperties,
          state.selectedKeyframes,
        ),
      ),
    );
    final graph = ref.watch(
      timelineGraphControllerProvider.select(
        (state) => (
          state.view,
          state.visibility.selectedOnly,
          state.snapToFrames,
          state.visibility.hiddenChannels,
        ),
      ),
    );
    final activeCurve = ref.watch(timelineActiveGraphCurveProvider);
    final activeLayer = timeline.$3.where((layer) => layer.id == timeline.$2);
    final rasterTimeline = timeline.$4[timeline.$2];
    final layer = activeLayer.isEmpty ? null : activeLayer.first;
    final frameInLayer = layer?.containsFrame(timeline.$7) ?? false;
    final paintLayerSelected = layer?.kind == EngineLayerKind.raster;
    final enabled = paintLayerSelected && rasterTimeline != null;
    final celEnabled = enabled && frameInLayer;
    final graphMode = timeline.$1 == TimelineViewMode.graphEditor;
    final controller = ref.read(timelinePanelControllerProvider.notifier);
    final graphController = ref.read(timelineGraphControllerProvider.notifier);
    final graphSeries = graphMode
        ? timelineGraphSeriesForLayers(
            layers: timeline.$3,
            groupsByLayerId: timeline.$11,
            selectedProperty: selection.$1,
            selectedProperties: selection.$2,
            selectedKeyframes: selection.$3,
            selectedOnly: graph.$2,
            hiddenChannels: graph.$4,
          )
        : const <TimelineGraphSeriesEntry>[];

    return DecoratedBox(
      key: const ValueKey('timeline-command-strip'),
      decoration: BoxDecoration(
        color: ColorScheme.of(context).panel.withValues(alpha: 0.92),
        border: Border.all(color: ColorScheme.of(context).border),
        borderRadius: BorderRadius.circular(AppDims.radius),
      ),
      child: Padding(
        padding: const EdgeInsets.all(3),
        child: SizedBox(
          height: 24,
          child: Row(
            children: [
              Expanded(
                child: SingleChildScrollView(
                  scrollDirection: Axis.horizontal,
                  child: Row(
                    mainAxisSize: MainAxisSize.min,
                    children: [
                      TimelineCommandGroup(
                        label: 'View',
                        children: [
                          TimelineModeButton(
                            key: const ValueKey('timeline-view-dope'),
                            label: 'Dope',
                            selected: timeline.$1 == TimelineViewMode.dopeSheet,
                            enabled: true,
                            onTap: () async => controller.setViewMode(
                              TimelineViewMode.dopeSheet,
                            ),
                          ),
                          TimelineModeButton(
                            key: const ValueKey('timeline-view-graph'),
                            label: 'Graph',
                            selected: graphMode,
                            enabled: true,
                            onTap: () async => controller.setViewMode(
                              TimelineViewMode.graphEditor,
                            ),
                          ),
                        ],
                      ),
                      TimelineCommandGroup(
                        label: 'Transport',
                        children: [
                          TimelinePlaybackButton(
                            key: const ValueKey('timeline-playback-toggle'),
                            active: timeline.$5,
                            onTap: () => controller.togglePlayback(),
                          ),
                          TimelineFrameReadout(
                            frameIndex: timeline.$7,
                            fpsNumerator: timeline.$8,
                            fpsDenominator: timeline.$9,
                          ),
                        ],
                      ),
                      if (graphMode) ...[
                        TimelineCommandGroup(
                          label: 'Graph',
                          children: [
                            TimelineModeButton(
                              label: 'Value',
                              selected: graph.$1 == TimelineGraphView.value,
                              enabled: true,
                              onTap: () async =>
                                  graphController.setGraphViewState(
                                    view: TimelineGraphView.value,
                                  ),
                            ),
                            TimelineModeButton(
                              label: 'Speed',
                              selected: graph.$1 == TimelineGraphView.speed,
                              enabled: true,
                              onTap: () async =>
                                  graphController.setGraphViewState(
                                    view: TimelineGraphView.speed,
                                  ),
                            ),
                            TimelineModeButton(
                              key: const ValueKey(
                                'timeline-graph-selected-toggle',
                              ),
                              label: graph.$2 ? 'Selected' : 'All',
                              selected: graph.$2,
                              enabled: true,
                              onTap: () async => graphController
                                  .setGraphViewState(selectedOnly: !graph.$2),
                            ),
                            TimelineModeButton(
                              key: const ValueKey('timeline-graph-snap-toggle'),
                              label: graph.$3 ? 'Snap' : 'Free',
                              selected: graph.$3,
                              enabled: true,
                              onTap: () async => graphController
                                  .setGraphViewState(snapToFrames: !graph.$3),
                            ),
                          ],
                        ),
                        TimelineCommandGroup(
                          label: 'Fit',
                          children: [
                            TimelineTinyButton(
                              key: const ValueKey('timeline-graph-fit-all'),
                              label: 'All',
                              enabled: graphSeries.isNotEmpty,
                              selected: false,
                              onTap: graphViewportController.requestFitAll,
                            ),
                            TimelineTinyButton(
                              key: const ValueKey(
                                'timeline-graph-fit-selection',
                              ),
                              label: 'Sel',
                              enabled: selection.$3.isNotEmpty,
                              selected: false,
                              onTap:
                                  graphViewportController.requestFitSelection,
                            ),
                          ],
                        ),
                        TimelineCommandGroup(
                          label: 'Interp',
                          children: [
                            for (final preset in TimelineGraphPreset.values)
                              TimelineTinyButton(
                                key: ValueKey(
                                  'timeline-graph-preset-${preset.name}',
                                ),
                                label: _presetLabel(preset),
                                enabled: selection.$3.isNotEmpty,
                                selected: false,
                                onTap: () {
                                  unawaited(
                                    graphController.applyGraphPreset(preset),
                                  );
                                },
                              ),
                          ],
                        ),
                      ] else ...[
                        if (paintLayerSelected)
                          TimelineCommandGroup(
                            label: 'Cel',
                            children: [
                              TimelineCommandButton(
                                key: const ValueKey(
                                  'timeline-command-create-blank',
                                ),
                                label: 'Blank Cel',
                                icon: Icons.add_rounded,
                                enabled: celEnabled,
                                onTap: () =>
                                    controller.createBlankFrameAtActiveFrame(),
                              ),
                              TimelineCommandButton(
                                key: const ValueKey(
                                  'timeline-command-duplicate',
                                ),
                                label: 'Copy Cel',
                                icon: Icons.content_copy_rounded,
                                enabled: celEnabled,
                                onTap: () =>
                                    controller.duplicateDrawingAtActiveFrame(),
                              ),
                              TimelineCommandButton(
                                key: const ValueKey('timeline-command-hold'),
                                label: 'Extend Hold',
                                icon: Icons.keyboard_tab_rounded,
                                enabled: celEnabled,
                                onTap: () =>
                                    controller.insertHoldFrameAtActiveFrame(),
                              ),
                              TimelineCommandButton(
                                key: const ValueKey('timeline-command-clear'),
                                label: 'Clear',
                                icon: Icons.delete_outline,
                                enabled: celEnabled,
                                onTap: () =>
                                    controller.clearExposureAtActiveFrame(),
                              ),
                            ],
                          ),
                        if (layer != null)
                          TimelineLayerRangePopoverButton(
                            layer: layer,
                            durationFrames: timeline.$10,
                          ),
                        if (paintLayerSelected && rasterTimeline != null)
                          TimelineExposurePopoverButton(
                            enabled: enabled,
                            rasterTimeline: rasterTimeline,
                          ),
                      ],
                    ],
                  ),
                ),
              ),
              if (!graphMode && paintLayerSelected)
                SizedBox(
                  width: 166,
                  child: TimelineOnionSkinHeaderControls(
                    onionSkin: timeline.$6,
                  ),
                )
              else if (graphMode)
                Padding(
                  padding: const EdgeInsets.only(left: 8, right: 4),
                  child: Text(
                    _selectedReadout(graphSeries, activeCurve, selection.$3) ??
                        '',
                  ).xSmall.muted,
                ),
            ],
          ),
        ),
      ),
    );
  }
}

String? _selectedReadout(
  List<TimelineGraphSeriesEntry> series,
  TimelineGraphChannelAddress? selectedGraphChannel,
  Set<TimelineKeyframeSelection> selectedKeyframes,
) {
  for (final entry in series) {
    if (selectedGraphChannel != null && entry.address != selectedGraphChannel) {
      continue;
    }
    for (final keyframe in entry.keyframes) {
      if (selectedKeyframes.contains(
        TimelineKeyframeSelection(
          layerId: entry.address.layerId,
          propertyId: entry.address.propertyId,
          timeUnits: keyframe.timeUnits,
        ),
      )) {
        return '${entry.label}  ${_formatGraphFrameLabel(keyframe)}  ${keyframe.value.toStringAsFixed(2)}';
      }
    }
  }
  return null;
}

String _formatGraphFrameLabel(EngineAnimationKeyframeSnapshot keyframe) {
  if (keyframe.timeUnits % engineAnimationTimeUnitsPerFrame == 0) {
    return 'F${keyframe.frameIndex + 1}';
  }
  return 'F${keyframe.frameTime.toStringAsFixed(2)}';
}

String _presetLabel(TimelineGraphPreset preset) {
  return switch (preset) {
    TimelineGraphPreset.hold => 'Hold',
    TimelineGraphPreset.linear => 'Linear',
    TimelineGraphPreset.autoBezier => 'Auto',
    TimelineGraphPreset.continuousBezier => 'Cont',
    TimelineGraphPreset.easeIn => 'In',
    TimelineGraphPreset.easeOut => 'Out',
    TimelineGraphPreset.easeInOut => 'In/Out',
  };
}
