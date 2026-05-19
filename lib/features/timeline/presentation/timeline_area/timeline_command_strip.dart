import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_command_controls.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_command_popovers.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' hide IconButton;

class TimelineCommandStrip extends ConsumerWidget {
  const TimelineCommandStrip({super.key});

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final timeline = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => (
          state.activeLayerId,
          state.layers,
          state.rasterLayerTimelinesByLayerId,
          state.playbackActive,
          state.onionSkin,
          state.activeFrame,
          state.fpsNumerator,
          state.fpsDenominator,
          state.durationFrames,
        ),
      ),
    );
    final activeLayer = timeline.$2.where((layer) => layer.id == timeline.$1);
    final rasterTimeline = timeline.$3[timeline.$1];
    final layer = activeLayer.isEmpty ? null : activeLayer.first;
    final frameInLayer = layer?.containsFrame(timeline.$6) ?? false;
    final enabled =
        layer != null &&
        layer.kind == EngineLayerKind.raster &&
        rasterTimeline != null;
    final celEnabled = enabled && frameInLayer;

    return LayoutBuilder(
      builder: (context, constraints) {
        final fitWidth = (constraints.maxWidth - 24).clamp(120.0, 24000.0);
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
              child: Stack(
                children: [
                  Positioned(
                    left: 0,
                    right: 170,
                    top: 0,
                    bottom: 0,
                    child: SingleChildScrollView(
                      scrollDirection: Axis.horizontal,
                      child: Row(
                        mainAxisSize: MainAxisSize.min,
                        children: [
                          TimelineCommandGroup(
                            label: 'Transport',
                            children: [
                              TimelinePlaybackButton(
                                key: const ValueKey('timeline-playback-toggle'),
                                active: timeline.$4,
                                onTap: () => ref
                                    .read(
                                      timelinePanelControllerProvider.notifier,
                                    )
                                    .togglePlayback(),
                              ),
                              TimelineFrameReadout(
                                frameIndex: timeline.$6,
                                fpsNumerator: timeline.$7,
                                fpsDenominator: timeline.$8,
                              ),
                            ],
                          ),
                          TimelineZoomControls(fitWidth: fitWidth),
                          TimelineCommandGroup(
                            label: 'Cel',
                            children: [
                              TimelineCommandButton(
                                key: const ValueKey(
                                  'timeline-command-create-blank',
                                ),
                                label: 'New Blank',
                                icon: Icons.add_rounded,
                                enabled: celEnabled,
                                onTap: () => ref
                                    .read(
                                      timelinePanelControllerProvider.notifier,
                                    )
                                    .createBlankFrameAtActiveFrame(),
                              ),
                              TimelineCommandButton(
                                key: const ValueKey(
                                  'timeline-command-duplicate',
                                ),
                                label: 'Duplicate',
                                icon: Icons.content_copy_rounded,
                                enabled: celEnabled,
                                onTap: () => ref
                                    .read(
                                      timelinePanelControllerProvider.notifier,
                                    )
                                    .duplicateDrawingAtActiveFrame(),
                              ),
                              TimelineCommandButton(
                                key: const ValueKey('timeline-command-linked'),
                                label: 'Linked',
                                icon: Icons.link_rounded,
                                enabled: celEnabled,
                                onTap: () => ref
                                    .read(
                                      timelinePanelControllerProvider.notifier,
                                    )
                                    .duplicateLinkedDrawingAtActiveFrame(),
                              ),
                              TimelineCommandButton(
                                key: const ValueKey('timeline-command-hold'),
                                label: 'Extend Exposure',
                                icon: Icons.keyboard_tab_rounded,
                                enabled: celEnabled,
                                onTap: () => ref
                                    .read(
                                      timelinePanelControllerProvider.notifier,
                                    )
                                    .insertHoldFrameAtActiveFrame(),
                              ),
                              TimelineCommandButton(
                                key: const ValueKey('timeline-command-clear'),
                                label: 'Clear',
                                icon: Icons.delete_outline,
                                enabled: celEnabled,
                                onTap: () => ref
                                    .read(
                                      timelinePanelControllerProvider.notifier,
                                    )
                                    .clearExposureAtActiveFrame(),
                              ),
                            ],
                          ),
                          if (layer != null)
                            TimelineLayerRangePopoverButton(
                              layer: layer,
                              durationFrames: timeline.$9,
                            ),
                          if (rasterTimeline != null)
                            TimelineExposurePopoverButton(
                              enabled: enabled,
                              rasterTimeline: rasterTimeline,
                            ),
                        ],
                      ),
                    ),
                  ),
                  Positioned(
                    right: 0,
                    top: 0,
                    bottom: 0,
                    width: 166,
                    child: TimelineOnionSkinHeaderControls(
                      onionSkin: timeline.$5,
                    ),
                  ),
                ],
              ),
            ),
          ),
        );
      },
    );
  }
}
