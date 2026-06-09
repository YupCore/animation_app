import 'dart:async';

import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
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
          state.selectedProperty,
          state.selectedGraphProperties,
          state.selectedGraphChannel,
          state.selectedKeyframes,
          state.graphView,
          state.graphSelectedOnly,
          state.graphSnapToFrames,
          state.hiddenGraphChannels,
          state.animatedPropertyGroupsByLayerId,
        ),
      ),
    );
    final activeLayer = timeline.$3.where((layer) => layer.id == timeline.$2);
    final rasterTimeline = timeline.$4[timeline.$2];
    final layer = activeLayer.isEmpty ? null : activeLayer.first;
    final frameInLayer = layer?.containsFrame(timeline.$7) ?? false;
    final paintLayerSelected = layer?.kind == EngineLayerKind.raster;
    final enabled = paintLayerSelected && rasterTimeline != null;
    final celEnabled = enabled && frameInLayer;
    final graphMode = timeline.$1 == TimelineViewMode.graphEditor;
    final controller = ref.read(timelinePanelControllerProvider.notifier);
    final graphSeries = graphMode
        ? timelineGraphSeriesForLayers(
            layers: timeline.$3,
            groupsByLayerId: timeline.$19,
            selectedProperty: timeline.$11,
            selectedProperties: timeline.$12,
            selectedKeyframes: timeline.$14,
            selectedOnly: timeline.$16,
            hiddenChannels: timeline.$18,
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
                            label: 'Dope',
                            selected: timeline.$1 == TimelineViewMode.dopeSheet,
                            enabled: true,
                            onTap: () async => controller.setViewMode(
                              TimelineViewMode.dopeSheet,
                            ),
                          ),
                          TimelineModeButton(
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
                              selected: timeline.$15 == TimelineGraphView.value,
                              enabled: true,
                              onTap: () async => controller.setGraphView(
                                TimelineGraphView.value,
                              ),
                            ),
                            TimelineModeButton(
                              label: 'Speed',
                              selected: timeline.$15 == TimelineGraphView.speed,
                              enabled: true,
                              onTap: () async => controller.setGraphView(
                                TimelineGraphView.speed,
                              ),
                            ),
                            TimelineModeButton(
                              key: const ValueKey(
                                'timeline-graph-selected-toggle',
                              ),
                              label: timeline.$16 ? 'Selected' : 'All',
                              selected: timeline.$16,
                              enabled: true,
                              onTap: () async => controller
                                  .setGraphSelectedOnly(!timeline.$16),
                            ),
                            TimelineModeButton(
                              key: const ValueKey('timeline-graph-snap-toggle'),
                              label: timeline.$17 ? 'Snap' : 'Free',
                              selected: timeline.$17,
                              enabled: true,
                              onTap: () async => controller
                                  .setGraphSnapToFrames(!timeline.$17),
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
                              enabled: timeline.$14.isNotEmpty,
                              selected: false,
                              onTap:
                                  graphViewportController.requestFitSelection,
                            ),
                          ],
                        ),
                        TimelineCommandGroup(
                          label: 'Interp',
                          children: [
                            for (final preset
                                in TimelineGraphInterpolationPreset.values)
                              TimelineTinyButton(
                                key: ValueKey(
                                  'timeline-graph-preset-${preset.name}',
                                ),
                                label: _presetLabel(preset),
                                enabled: timeline.$14.isNotEmpty,
                                selected: false,
                                onTap: () {
                                  unawaited(
                                    controller
                                        .applyInterpolationPresetToSelectedKeyframes(
                                          preset,
                                        ),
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
                    _selectedReadout(graphSeries, timeline.$13, timeline.$14) ??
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

String _presetLabel(TimelineGraphInterpolationPreset preset) {
  return switch (preset) {
    TimelineGraphInterpolationPreset.hold => 'Hold',
    TimelineGraphInterpolationPreset.linear => 'Linear',
    TimelineGraphInterpolationPreset.autoBezier => 'Auto',
    TimelineGraphInterpolationPreset.continuousBezier => 'Cont',
    TimelineGraphInterpolationPreset.easeIn => 'In',
    TimelineGraphInterpolationPreset.easeOut => 'Out',
    TimelineGraphInterpolationPreset.easeInOut => 'In/Out',
  };
}
