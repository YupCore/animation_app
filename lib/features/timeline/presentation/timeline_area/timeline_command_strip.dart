import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_command_controls.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_command_popovers.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_graph_toolbar.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_graph_viewport_controller.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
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
          state.softLockedLayerIds,
        ),
      ),
    );
    final activeLayer = timeline.$3.where((layer) => layer.id == timeline.$2);
    final rasterTimeline = timeline.$4[timeline.$2];
    final layer = activeLayer.isEmpty ? null : activeLayer.first;
    final frameInLayer = layer?.containsFrame(timeline.$7) ?? false;
    final paintLayerSelected = layer?.kind == EngineLayerKind.raster;
    final editLocked =
        layer != null &&
        (layer.locked ||
            timeline.$11.contains(timelineLayerLockKeyForLayer(layer)));
    final enabled = paintLayerSelected && rasterTimeline != null && !editLocked;
    final celEnabled = enabled && frameInLayer;
    final graphMode = timeline.$1 == TimelineViewMode.graphEditor;
    final controller = ref.read(timelinePanelControllerProvider.notifier);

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
          height: 30,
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
                            selected: !graphMode,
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
                      if (graphMode)
                        TimelineGraphToolbar(
                          graphViewportController: graphViewportController,
                        )
                      else ...[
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
                            enabled: !editLocked,
                          ),
                        if (paintLayerSelected && rasterTimeline != null)
                          TimelineExposurePopoverButton(
                            enabled: enabled,
                            rasterTimeline: rasterTimeline,
                          ),
                      ],
                      const SizedBox(width: 6),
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
                ),
            ],
          ),
        ),
      ),
    );
  }
}
