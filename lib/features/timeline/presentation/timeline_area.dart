import 'dart:async';

import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/ui/app_tooltip.dart';
import 'package:flutter/services.dart';
import 'package:flutter/widgets.dart' as widgets;
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' hide IconButton;

class TimelineArea extends StatelessWidget {
  const TimelineArea({
    required this.verticalScrollController,
    required this.horizontalScrollController,
    super.key,
  });

  final widgets.ScrollController verticalScrollController;
  final widgets.ScrollController horizontalScrollController;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return _TimelineAreaCompositionDropTarget(
      child: ColoredBox(
        color: colors.timeline,
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          children: [
            const SizedBox(
              height: AppDims.timelineCommandBarHeight,
              child: Padding(
                padding: EdgeInsets.fromLTRB(8, 4, 8, 4),
                child: _TimelineCommandStrip(),
              ),
            ),
            Expanded(
              child: _TimelineScroller(
                verticalScrollController: verticalScrollController,
                horizontalScrollController: horizontalScrollController,
              ),
            ),
          ],
        ),
      ),
    );
  }
}

class _TimelineScroller extends ConsumerWidget {
  const _TimelineScroller({
    required this.verticalScrollController,
    required this.horizontalScrollController,
  });

  final widgets.ScrollController verticalScrollController;
  final widgets.ScrollController horizontalScrollController;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final durationFrames = ref.watch(
      timelinePanelControllerProvider.select((state) => state.durationFrames),
    );
    final pixelsPerFrame = ref.watch(
      timelinePanelControllerProvider.select((state) => state.pixelsPerFrame),
    );
    final contentWidth = (durationFrames * pixelsPerFrame).clamp(
      360.0,
      24000.0,
    );
    final colors = ColorScheme.of(context);
    return widgets.RawScrollbar(
      controller: horizontalScrollController,
      thumbVisibility: true,
      trackVisibility: true,
      thickness: 8,
      radius: const widgets.Radius.circular(20),
      thumbColor: colors.scrollbarThumb,
      trackColor: colors.scrollbarBg,
      child: SingleChildScrollView(
        key: const ValueKey('timeline-horizontal-scroll'),
        controller: horizontalScrollController,
        scrollDirection: Axis.horizontal,
        child: SizedBox(
          width: contentWidth,
          child: LayoutBuilder(
            builder: (context, constraints) {
              return SizedBox(
                height: constraints.maxHeight,
                child: Stack(
                  children: [
                    Column(
                      crossAxisAlignment: CrossAxisAlignment.stretch,
                      children: [
                        const SizedBox(
                          height: AppDims.timelineTimecodeHeight,
                          child: _TimelineRuler(),
                        ),
                        ColoredBox(
                          color: colors.tracksHeader,
                          child: SizedBox(
                            height: AppDims.timelineTrackHeaderHeight,
                            child: DecoratedBox(
                              decoration: BoxDecoration(
                                border: Border(
                                  bottom: BorderSide(color: colors.border),
                                ),
                              ),
                            ),
                          ),
                        ),
                        Expanded(
                          child: _TimelineTrackViewport(
                            controller: verticalScrollController,
                          ),
                        ),
                      ],
                    ),
                    const Positioned.fill(child: _TimelineScrubSurface()),
                    const Positioned.fill(child: _TimelinePlayhead()),
                  ],
                ),
              );
            },
          ),
        ),
      ),
    );
  }
}

class _TimelineRuler extends ConsumerWidget {
  const _TimelineRuler();

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final colors = ColorScheme.of(context);
    final durationFrames = ref.watch(
      timelinePanelControllerProvider.select((state) => state.durationFrames),
    );
    final pixelsPerFrame = ref.watch(
      timelinePanelControllerProvider.select((state) => state.pixelsPerFrame),
    );
    final tickEvery = (48 / pixelsPerFrame).ceil().clamp(1, 60);
    return DecoratedBox(
      key: const ValueKey('timeline-ruler'),
      decoration: BoxDecoration(
        color: colors.tracksHeader,
        border: Border(bottom: BorderSide(color: colors.border)),
      ),
      child: Stack(
        children: [
          for (var frame = 0; frame < durationFrames; frame += tickEvery)
            Positioned(
              left: frame * pixelsPerFrame,
              top: 0,
              bottom: 0,
              width: 1,
              child: DecoratedBox(
                decoration: BoxDecoration(
                  border: Border(
                    left: BorderSide(
                      color: colors.border.withValues(alpha: 0.72),
                    ),
                  ),
                ),
                child: Padding(
                  padding: const EdgeInsets.only(left: 4, top: 4),
                  child: Text('${frame + 1}').xSmall.muted,
                ),
              ),
            ),
        ],
      ),
    );
  }
}

class _TimelineScrubSurface extends ConsumerStatefulWidget {
  const _TimelineScrubSurface();

  @override
  ConsumerState<_TimelineScrubSurface> createState() =>
      _TimelineScrubSurfaceState();
}

class _TimelineScrubSurfaceState extends ConsumerState<_TimelineScrubSurface> {
  int? _lastSentFrame;

  @override
  Widget build(BuildContext context) {
    return MouseRegion(
      cursor: SystemMouseCursors.precise,
      child: GestureDetector(
        key: const ValueKey('timeline-scrub-surface'),
        behavior: HitTestBehavior.translucent,
        onTapDown: (details) => _setFrameFromLocalX(details.localPosition.dx),
        onHorizontalDragStart: (details) =>
            _setFrameFromLocalX(details.localPosition.dx),
        onHorizontalDragUpdate: (details) =>
            _setFrameFromLocalX(details.localPosition.dx),
        onHorizontalDragEnd: (_) => _lastSentFrame = null,
      ),
    );
  }

  void _setFrameFromLocalX(double localX) {
    final state = ref.read(timelinePanelControllerProvider);
    final frame = (localX / state.pixelsPerFrame)
        .floor()
        .clamp(0, state.durationFrames - 1)
        .toInt();
    if (_lastSentFrame == frame) {
      return;
    }
    _lastSentFrame = frame;
    unawaited(
      ref.read(timelinePanelControllerProvider.notifier).setActiveFrame(frame),
    );
  }
}

class _TimelinePlayhead extends ConsumerWidget {
  const _TimelinePlayhead();

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final activeFrame = ref.watch(
      timelinePanelControllerProvider.select((state) => state.activeFrame),
    );
    final pixelsPerFrame = ref.watch(
      timelinePanelControllerProvider.select((state) => state.pixelsPerFrame),
    );
    final colors = ColorScheme.of(context);
    final left = activeFrame * pixelsPerFrame;
    return ClipRect(
      child: IgnorePointer(
        child: Stack(
          children: [
            Positioned(
              left: left,
              top: 0,
              bottom: 0,
              width: 2,
              child: ColoredBox(color: colors.primary),
            ),
            Positioned(
              left: left - 5,
              top: 0,
              width: 12,
              height: 12,
              child: DecoratedBox(
                decoration: BoxDecoration(
                  color: colors.primary,
                  borderRadius: BorderRadius.circular(2),
                ),
              ),
            ),
          ],
        ),
      ),
    );
  }
}

class _TimelineTrackViewport extends StatelessWidget {
  const _TimelineTrackViewport({required this.controller});

  final widgets.ScrollController controller;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return widgets.RawScrollbar(
      controller: controller,
      thumbVisibility: true,
      trackVisibility: true,
      thickness: 8,
      radius: const widgets.Radius.circular(20),
      thumbColor: colors.scrollbarThumb,
      trackColor: colors.scrollbarBg,
      child: LayoutBuilder(
        builder: (context, constraints) {
          return SingleChildScrollView(
            key: const ValueKey('timeline-tracks-v-scroll'),
            controller: controller,
            child: ConstrainedBox(
              constraints: BoxConstraints(minHeight: constraints.maxHeight),
              child: const _TimelineTracks(),
            ),
          );
        },
      ),
    );
  }
}

class _TimelineTracks extends ConsumerWidget {
  const _TimelineTracks();

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final layers = ref.watch(
      timelinePanelControllerProvider.select((state) => state.layers),
    );
    final durationFrames = ref.watch(
      timelinePanelControllerProvider.select((state) => state.durationFrames),
    );
    final pixelsPerFrame = ref.watch(
      timelinePanelControllerProvider.select((state) => state.pixelsPerFrame),
    );
    final visualLayers = layers.reversed.toList(growable: false);
    if (visualLayers.isEmpty) {
      return const SizedBox.shrink();
    }
    return Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        for (var index = 0; index < visualLayers.length; index += 1) ...[
          _TimelineTrackRow(
            layer: visualLayers[index],
            durationFrames: durationFrames,
            pixelsPerFrame: pixelsPerFrame,
          ),
          if (index != visualLayers.length - 1) const SizedBox(height: 4),
        ],
      ],
    );
  }
}

class _TimelineTrackRow extends ConsumerWidget {
  const _TimelineTrackRow({
    required this.layer,
    required this.durationFrames,
    required this.pixelsPerFrame,
  });

  final EngineLayerSnapshot layer;
  final int durationFrames;
  final double pixelsPerFrame;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final colors = ColorScheme.of(context);
    final active = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => state.activeLayerId == layer.id,
      ),
    );
    final rasterTimeline = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => state.rasterLayerTimelinesByLayerId[layer.id],
      ),
    );
    final celLabels = rasterTimeline == null
        ? const <int, String>{}
        : _celLabelsFor(rasterTimeline.exposures);
    final layerStart = layer.startFrame.clamp(0, durationFrames - 1).toInt();
    final layerEnd = layer.endFrameExclusive
        .clamp(layerStart + 1, durationFrames)
        .toInt();
    return Container(
      key: ValueKey('timeline-track-row-${layer.id}'),
      height: AppDims.timelineTrackRowHeight,
      color: colors.trackItem.withValues(alpha: active ? 0.86 : 0.54),
      child: Stack(
        children: [
          for (var frame = 0; frame <= durationFrames; frame += 12)
            Positioned(
              left: frame * pixelsPerFrame,
              top: 0,
              bottom: 0,
              width: 1,
              child: ColoredBox(color: colors.border.withValues(alpha: 0.35)),
            ),
          Positioned(
            key: ValueKey('timeline-layer-range-${layer.id}'),
            left: layerStart * pixelsPerFrame,
            top: 1,
            width: ((layerEnd - layerStart) * pixelsPerFrame).clamp(
              3.0,
              24000.0,
            ),
            height: AppDims.timelineTrackRowHeight - 2,
            child: DecoratedBox(
              decoration: BoxDecoration(
                color: active
                    ? Color.lerp(colors.trackItem, colors.primary, 0.26)
                    : colors.trackItem.withValues(alpha: 0.92),
                border: Border.all(
                  color: active
                      ? colors.primary.withValues(alpha: 0.55)
                      : colors.border.withValues(alpha: 0.62),
                ),
                borderRadius: BorderRadius.circular(AppDims.radiusSm),
              ),
            ),
          ),
          if (rasterTimeline != null) ...[
            for (final exposure in rasterTimeline.exposures)
              if (_clippedExposureLength(exposure, layerStart, layerEnd) > 0)
                _ExposureBlock(
                  key: ValueKey(
                    'timeline-exposure-${layer.id}-${exposure.start}',
                  ),
                  exposure: exposure,
                  celLabel: celLabels[exposure.drawingId],
                  pixelsPerFrame: pixelsPerFrame,
                  visualStart: _clippedExposureStart(
                    exposure,
                    layerStart,
                    layerEnd,
                  ),
                  visualLength: _clippedExposureLength(
                    exposure,
                    layerStart,
                    layerEnd,
                  ),
                ),
          ] else
            Positioned(
              left: layerStart * pixelsPerFrame,
              top: 3,
              width: ((layerEnd - layerStart) * pixelsPerFrame).clamp(
                3.0,
                24000.0,
              ),
              height: AppDims.timelineTrackRowHeight - 6,
              child: ColoredBox(color: colors.muted.withValues(alpha: 0.32)),
            ),
        ],
      ),
    );
  }
}

class _ExposureBlock extends StatelessWidget {
  const _ExposureBlock({
    required this.exposure,
    required this.celLabel,
    required this.pixelsPerFrame,
    required this.visualStart,
    required this.visualLength,
    super.key,
  });

  final EngineExposureSpanSnapshot exposure;
  final String? celLabel;
  final double pixelsPerFrame;
  final int visualStart;
  final int visualLength;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final blockColor = exposure.isBlank
        ? colors.timeline.withValues(alpha: 0.55)
        : Color.lerp(colors.primary, colors.foreground, 0.28)!;
    return Positioned(
      left: visualStart * pixelsPerFrame,
      top: 2,
      width: (visualLength * pixelsPerFrame).clamp(3.0, 20000.0),
      height: AppDims.timelineTrackRowHeight - 4,
      child: DecoratedBox(
        decoration: BoxDecoration(
          color: blockColor.withValues(alpha: exposure.isBlank ? 0.36 : 0.72),
          border: Border.all(
            color: exposure.isBlank
                ? colors.border.withValues(alpha: 0.7)
                : colors.primary.withValues(alpha: 0.78),
          ),
          borderRadius: BorderRadius.circular(AppDims.radiusSm),
        ),
        child: visualLength >= 4 && !exposure.isBlank
            ? Align(
                alignment: Alignment.centerLeft,
                child: Padding(
                  padding: const EdgeInsets.symmetric(horizontal: 4),
                  child: Text(celLabel ?? '').xSmall.foreground,
                ),
              )
            : null,
      ),
    );
  }
}

int _clippedExposureStart(
  EngineExposureSpanSnapshot exposure,
  int layerStart,
  int layerEnd,
) {
  return exposure.start.clamp(layerStart, layerEnd).toInt();
}

int _clippedExposureLength(
  EngineExposureSpanSnapshot exposure,
  int layerStart,
  int layerEnd,
) {
  final start = _clippedExposureStart(exposure, layerStart, layerEnd);
  final end = (exposure.start + exposure.length)
      .clamp(layerStart, layerEnd)
      .toInt();
  return end - start;
}

Map<int, String> _celLabelsFor(List<EngineExposureSpanSnapshot> exposures) {
  final labels = <int, String>{};
  for (final exposure in exposures) {
    if (exposure.isBlank || labels.containsKey(exposure.drawingId)) {
      continue;
    }
    labels[exposure.drawingId] = _celLabel(labels.length);
  }
  return labels;
}

String _celLabel(int index) {
  const letters = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ';
  if (index < letters.length) {
    return letters[index];
  }
  return 'Cel ${index + 1}';
}

class _TimelineCommandStrip extends ConsumerWidget {
  const _TimelineCommandStrip();

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final state = ref.watch(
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
    final activeLayer = state.$2.where((layer) => layer.id == state.$1);
    final rasterTimeline = state.$3[state.$1];
    final layer = activeLayer.isEmpty ? null : activeLayer.first;
    final frameInLayer = layer?.containsFrame(state.$6) ?? false;
    final enabled =
        layer != null &&
        layer.kind == EngineLayerKind.raster &&
        rasterTimeline != null;
    final celEnabled = enabled && frameInLayer;
    return DecoratedBox(
      key: const ValueKey('timeline-command-strip'),
      decoration: BoxDecoration(
        color: ColorScheme.of(context).panel.withValues(alpha: 0.92),
        border: Border.all(color: ColorScheme.of(context).border),
        borderRadius: BorderRadius.circular(AppDims.radius),
      ),
      child: Padding(
        padding: const EdgeInsets.all(3),
        child: SingleChildScrollView(
          scrollDirection: Axis.horizontal,
          child: Row(
            mainAxisSize: MainAxisSize.min,
            children: [
              _TimelineCommandGroup(
                label: 'Transport',
                children: [
                  _PlaybackButton(
                    key: const ValueKey('timeline-playback-toggle'),
                    active: state.$4,
                    onTap: () => ref
                        .read(timelinePanelControllerProvider.notifier)
                        .togglePlayback(),
                  ),
                  _FrameReadout(
                    frameIndex: state.$6,
                    fpsNumerator: state.$7,
                    fpsDenominator: state.$8,
                  ),
                ],
              ),
              _TimelineCommandGroup(
                label: 'Cel',
                children: [
                  _CommandButton(
                    key: const ValueKey('timeline-command-create-blank'),
                    label: 'New Empty',
                    icon: Icons.add_rounded,
                    enabled: celEnabled,
                    onTap: () => ref
                        .read(timelinePanelControllerProvider.notifier)
                        .createBlankFrameAtActiveFrame(),
                  ),
                  _CommandButton(
                    key: const ValueKey('timeline-command-duplicate'),
                    label: 'Duplicate',
                    icon: Icons.content_copy_rounded,
                    enabled: celEnabled,
                    onTap: () => ref
                        .read(timelinePanelControllerProvider.notifier)
                        .duplicateDrawingAtActiveFrame(),
                  ),
                  _CommandButton(
                    key: const ValueKey('timeline-command-linked'),
                    label: 'Link',
                    icon: Icons.link_rounded,
                    enabled: celEnabled,
                    onTap: () => ref
                        .read(timelinePanelControllerProvider.notifier)
                        .duplicateLinkedDrawingAtActiveFrame(),
                  ),
                  _CommandButton(
                    key: const ValueKey('timeline-command-hold'),
                    label: 'Extend',
                    icon: Icons.keyboard_tab_rounded,
                    enabled: celEnabled,
                    onTap: () => ref
                        .read(timelinePanelControllerProvider.notifier)
                        .insertHoldFrameAtActiveFrame(),
                  ),
                  _CommandButton(
                    key: const ValueKey('timeline-command-clear'),
                    label: 'Clear Cel',
                    icon: Icons.delete_outline,
                    enabled: celEnabled,
                    onTap: () => ref
                        .read(timelinePanelControllerProvider.notifier)
                        .clearExposureAtActiveFrame(),
                  ),
                ],
              ),
              if (layer != null)
                _TimelineCommandGroup(
                  label: 'Layer',
                  children: [
                    _LayerRangeControls(
                      layer: layer,
                      durationFrames: state.$9,
                      enabled: true,
                    ),
                  ],
                ),
              if (rasterTimeline != null) ...[
                _TimelineCommandGroup(
                  label: 'On Paint',
                  children: [
                    _ModeButton(
                      key: const ValueKey('timeline-creation-hold'),
                      label: 'Hold Until Next',
                      selected:
                          rasterTimeline.creationMode ==
                          EngineExposureCreationMode.holdUntilNext,
                      enabled: enabled,
                      onTap: () => ref
                          .read(timelinePanelControllerProvider.notifier)
                          .setExposureCreationMode(
                            EngineExposureCreationMode.holdUntilNext,
                          ),
                    ),
                    _ModeButton(
                      key: const ValueKey('timeline-creation-one'),
                      label: 'One Frame',
                      selected:
                          rasterTimeline.creationMode ==
                          EngineExposureCreationMode.singleFrame,
                      enabled: enabled,
                      onTap: () => ref
                          .read(timelinePanelControllerProvider.notifier)
                          .setExposureCreationMode(
                            EngineExposureCreationMode.singleFrame,
                          ),
                    ),
                    _ModeButton(
                      key: const ValueKey('timeline-creation-fixed'),
                      label: 'Fixed N',
                      selected:
                          rasterTimeline.creationMode ==
                          EngineExposureCreationMode.fixedExposure,
                      enabled: enabled,
                      onTap: () => ref
                          .read(timelinePanelControllerProvider.notifier)
                          .setExposureCreationMode(
                            EngineExposureCreationMode.fixedExposure,
                          ),
                    ),
                    _FixedExposureLengthControl(
                      key: const ValueKey('timeline-fixed-exposure-length'),
                      value: rasterTimeline.fixedExposureLength,
                      enabled: enabled,
                    ),
                  ],
                ),
                _TimelineCommandGroup(
                  label: 'Before Start',
                  children: [
                    _ModeButton(
                      key: const ValueKey('timeline-pre-none'),
                      label: 'None',
                      selected:
                          rasterTimeline.preBehavior ==
                          EnginePrePostBehavior.none,
                      enabled: enabled,
                      onTap: () => ref
                          .read(timelinePanelControllerProvider.notifier)
                          .setPreBehavior(EnginePrePostBehavior.none),
                    ),
                    _ModeButton(
                      key: const ValueKey('timeline-pre-hold'),
                      label: 'Hold',
                      selected:
                          rasterTimeline.preBehavior ==
                          EnginePrePostBehavior.hold,
                      enabled: enabled,
                      onTap: () => ref
                          .read(timelinePanelControllerProvider.notifier)
                          .setPreBehavior(EnginePrePostBehavior.hold),
                    ),
                    _ModeButton(
                      key: const ValueKey('timeline-pre-loop'),
                      label: 'Loop',
                      selected:
                          rasterTimeline.preBehavior ==
                          EnginePrePostBehavior.loop,
                      enabled: enabled,
                      onTap: () => ref
                          .read(timelinePanelControllerProvider.notifier)
                          .setPreBehavior(EnginePrePostBehavior.loop),
                    ),
                    _ModeButton(
                      key: const ValueKey('timeline-pre-pingpong'),
                      label: 'Ping-Pong',
                      selected:
                          rasterTimeline.preBehavior ==
                          EnginePrePostBehavior.pingPong,
                      enabled: enabled,
                      onTap: () => ref
                          .read(timelinePanelControllerProvider.notifier)
                          .setPreBehavior(EnginePrePostBehavior.pingPong),
                    ),
                  ],
                ),
                _TimelineCommandGroup(
                  label: 'After End',
                  children: [
                    _ModeButton(
                      key: const ValueKey('timeline-post-none'),
                      label: 'None',
                      selected:
                          rasterTimeline.postBehavior ==
                          EnginePrePostBehavior.none,
                      enabled: enabled,
                      onTap: () => ref
                          .read(timelinePanelControllerProvider.notifier)
                          .setPostBehavior(EnginePrePostBehavior.none),
                    ),
                    _ModeButton(
                      key: const ValueKey('timeline-post-hold'),
                      label: 'Hold',
                      selected:
                          rasterTimeline.postBehavior ==
                          EnginePrePostBehavior.hold,
                      enabled: enabled,
                      onTap: () => ref
                          .read(timelinePanelControllerProvider.notifier)
                          .setPostBehavior(EnginePrePostBehavior.hold),
                    ),
                    _ModeButton(
                      key: const ValueKey('timeline-post-loop'),
                      label: 'Loop',
                      selected:
                          rasterTimeline.postBehavior ==
                          EnginePrePostBehavior.loop,
                      enabled: enabled,
                      onTap: () => ref
                          .read(timelinePanelControllerProvider.notifier)
                          .setPostBehavior(EnginePrePostBehavior.loop),
                    ),
                    _ModeButton(
                      key: const ValueKey('timeline-post-pingpong'),
                      label: 'Ping-Pong',
                      selected:
                          rasterTimeline.postBehavior ==
                          EnginePrePostBehavior.pingPong,
                      enabled: enabled,
                      onTap: () => ref
                          .read(timelinePanelControllerProvider.notifier)
                          .setPostBehavior(EnginePrePostBehavior.pingPong),
                    ),
                  ],
                ),
                _TimelineCommandGroup(
                  label: 'Onion',
                  children: [_OnionSkinControls(onionSkin: state.$5)],
                ),
              ],
            ],
          ),
        ),
      ),
    );
  }
}

class _PlaybackButton extends StatelessWidget {
  const _PlaybackButton({required this.active, required this.onTap, super.key});

  final bool active;
  final VoidCallback onTap;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return AppTooltip(
      message: active ? 'Pause playback' : 'Play timeline',
      child: GestureDetector(
        behavior: HitTestBehavior.opaque,
        onTap: onTap,
        child: Container(
          width: 24,
          height: 20,
          alignment: Alignment.center,
          decoration: BoxDecoration(
            color: active
                ? Color.lerp(
                    colors.editorControlSurfaceRaised,
                    colors.primary,
                    0.5,
                  )!
                : colors.editorControlSurfaceRaised,
            border: Border.all(
              color: active ? colors.primary : colors.editorControlBorder,
            ),
            borderRadius: BorderRadius.circular(AppDims.radiusSm),
          ),
          child: Icon(
            active ? Icons.pause_rounded : Icons.play_arrow_rounded,
            size: 14,
            color: colors.foreground,
          ),
        ),
      ),
    );
  }
}

class _TimelineCommandGroup extends StatelessWidget {
  const _TimelineCommandGroup({required this.label, required this.children});

  final String label;
  final List<Widget> children;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return Padding(
      padding: const EdgeInsets.only(right: 5),
      child: DecoratedBox(
        decoration: BoxDecoration(
          color: colors.editorControlSurface.withValues(alpha: 0.58),
          border: Border.all(color: colors.editorControlBorder),
          borderRadius: BorderRadius.circular(AppDims.radiusSm),
        ),
        child: Padding(
          padding: const EdgeInsets.fromLTRB(5, 2, 3, 2),
          child: Row(
            mainAxisSize: MainAxisSize.min,
            children: [
              Padding(
                padding: const EdgeInsets.only(right: 5),
                child: Text(label).xSmall.muted,
              ),
              ...children,
            ],
          ),
        ),
      ),
    );
  }
}

class _FrameReadout extends StatelessWidget {
  const _FrameReadout({
    required this.frameIndex,
    required this.fpsNumerator,
    required this.fpsDenominator,
  });

  final int frameIndex;
  final int fpsNumerator;
  final int fpsDenominator;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final fps = (fpsNumerator / (fpsDenominator == 0 ? 1 : fpsDenominator))
        .round()
        .clamp(1, 999);
    final seconds = frameIndex ~/ fps;
    final frames = frameIndex % fps;
    final timecode =
        '${(seconds ~/ 60).toString().padLeft(2, '0')}:'
        '${(seconds % 60).toString().padLeft(2, '0')}:'
        '${frames.toString().padLeft(2, '0')}';
    return Container(
      key: const ValueKey('timeline-frame-readout'),
      height: 20,
      alignment: Alignment.center,
      padding: const EdgeInsets.symmetric(horizontal: 7),
      decoration: BoxDecoration(
        color: colors.editorControlSurfaceRaised,
        border: Border.all(color: colors.editorControlBorder),
        borderRadius: BorderRadius.circular(AppDims.radiusSm),
      ),
      child: Text('F ${frameIndex + 1}  $timecode').xSmall.foreground,
    );
  }
}

class _FixedExposureLengthControl extends ConsumerStatefulWidget {
  const _FixedExposureLengthControl({
    required this.value,
    required this.enabled,
    super.key,
  });

  final int value;
  final bool enabled;

  @override
  ConsumerState<_FixedExposureLengthControl> createState() =>
      _FixedExposureLengthControlState();
}

class _FixedExposureLengthControlState
    extends ConsumerState<_FixedExposureLengthControl> {
  late final TextEditingController _controller;

  @override
  void initState() {
    super.initState();
    _controller = TextEditingController(text: widget.value.toString());
  }

  @override
  void didUpdateWidget(covariant _FixedExposureLengthControl oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (widget.value != oldWidget.value &&
        _controller.text != widget.value.toString()) {
      _controller.text = widget.value.toString();
    }
  }

  @override
  void dispose() {
    _controller.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return Padding(
      padding: const EdgeInsets.only(right: 2),
      child: SizedBox(
        width: 38,
        height: 20,
        child: TextField(
          key: const ValueKey('timeline-fixed-exposure-length-input'),
          controller: _controller,
          enabled: widget.enabled,
          filled: true,
          padding: const EdgeInsets.symmetric(horizontal: 5, vertical: 0),
          style: TextStyle(color: colors.foreground, fontSize: 10),
          keyboardType: TextInputType.number,
          inputFormatters: [FilteringTextInputFormatter.digitsOnly],
          onChanged: _commit,
        ),
      ),
    );
  }

  void _commit(String text) {
    final parsed = int.tryParse(text);
    if (parsed == null) {
      return;
    }
    final next = parsed.clamp(1, 999).toInt();
    unawaited(
      ref
          .read(timelinePanelControllerProvider.notifier)
          .setFixedExposureLength(next),
    );
  }
}

class _LayerRangeControls extends StatelessWidget {
  const _LayerRangeControls({
    required this.layer,
    required this.durationFrames,
    required this.enabled,
  });

  final EngineLayerSnapshot layer;
  final int durationFrames;
  final bool enabled;

  @override
  Widget build(BuildContext context) {
    final inFrame = layer.startFrame + 1;
    final outFrame = layer.endFrameExclusive;
    final length = layer.durationFrames;
    return Row(
      mainAxisSize: MainAxisSize.min,
      children: [
        _LayerRangeField(
          key: ValueKey('timeline-layer-range-in-${layer.id}'),
          label: 'In',
          value: inFrame,
          enabled: enabled,
          onCommit: (value) {
            final nextStart = (value - 1).clamp(0, durationFrames - 1).toInt();
            final nextEnd = (nextStart + length).clamp(
              nextStart + 1,
              durationFrames,
            );
            return _setRange(context, nextStart, nextEnd.toInt());
          },
        ),
        _LayerRangeField(
          key: ValueKey('timeline-layer-range-out-${layer.id}'),
          label: 'Out',
          value: outFrame,
          enabled: enabled,
          onCommit: (value) {
            final nextEnd = value
                .clamp(layer.startFrame + 1, durationFrames)
                .toInt();
            return _setRange(context, layer.startFrame, nextEnd);
          },
        ),
        _LayerRangeField(
          key: ValueKey('timeline-layer-range-len-${layer.id}'),
          label: 'Len',
          value: length,
          enabled: enabled,
          onCommit: (value) {
            final nextLength = value
                .clamp(1, durationFrames - layer.startFrame)
                .toInt();
            return _setRange(
              context,
              layer.startFrame,
              layer.startFrame + nextLength,
            );
          },
        ),
      ],
    );
  }

  Future<void> _setRange(
    BuildContext context,
    int startFrame,
    int endFrameExclusive,
  ) {
    final container = ProviderScope.containerOf(context, listen: false);
    return container
        .read(timelinePanelControllerProvider.notifier)
        .setActiveLayerFrameRange(
          startFrame: startFrame,
          endFrameExclusive: endFrameExclusive,
        );
  }
}

class _LayerRangeField extends StatefulWidget {
  const _LayerRangeField({
    required this.label,
    required this.value,
    required this.enabled,
    required this.onCommit,
    super.key,
  });

  final String label;
  final int value;
  final bool enabled;
  final Future<void> Function(int value) onCommit;

  @override
  State<_LayerRangeField> createState() => _LayerRangeFieldState();
}

class _LayerRangeFieldState extends State<_LayerRangeField> {
  late final TextEditingController _controller;
  late final FocusNode _focusNode;
  bool _committing = false;

  @override
  void initState() {
    super.initState();
    _controller = TextEditingController(text: widget.value.toString());
    _focusNode = FocusNode(debugLabel: 'timeline_${widget.label}_field');
  }

  @override
  void didUpdateWidget(covariant _LayerRangeField oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (!_focusNode.hasFocus &&
        widget.value != oldWidget.value &&
        _controller.text != widget.value.toString()) {
      _controller.text = widget.value.toString();
    }
  }

  @override
  void dispose() {
    _controller.dispose();
    _focusNode.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return Padding(
      padding: const EdgeInsets.only(right: 3),
      child: Row(
        mainAxisSize: MainAxisSize.min,
        children: [
          Padding(
            padding: const EdgeInsets.only(right: 2),
            child: Text(widget.label).xSmall.muted,
          ),
          SizedBox(
            width: 34,
            height: 20,
            child: Focus(
              focusNode: _focusNode,
              onFocusChange: (focused) {
                if (!focused) {
                  unawaited(_commit());
                }
              },
              child: TextField(
                controller: _controller,
                enabled: widget.enabled,
                filled: true,
                padding: const EdgeInsets.symmetric(horizontal: 5, vertical: 0),
                style: TextStyle(color: colors.foreground, fontSize: 10),
                keyboardType: TextInputType.number,
                inputFormatters: [FilteringTextInputFormatter.digitsOnly],
                onSubmitted: (_) => unawaited(_commit()),
              ),
            ),
          ),
        ],
      ),
    );
  }

  Future<void> _commit() async {
    if (_committing) {
      return;
    }
    final parsed = int.tryParse(_controller.text);
    if (parsed == null) {
      _controller.text = widget.value.toString();
      return;
    }
    if (parsed == widget.value) {
      return;
    }
    _committing = true;
    await widget.onCommit(parsed);
    _committing = false;
  }
}

class _OnionSkinControls extends ConsumerWidget {
  const _OnionSkinControls({required this.onionSkin});

  final EngineOnionSkinSettingsSnapshot onionSkin;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final controller = ref.read(timelinePanelControllerProvider.notifier);
    return Row(
      mainAxisSize: MainAxisSize.min,
      children: [
        _ModeButton(
          key: const ValueKey('timeline-onion-toggle'),
          label: 'Onion',
          selected: onionSkin.enabled,
          enabled: true,
          onTap: () => controller.setOnionSkinEnabled(!onionSkin.enabled),
        ),
        _ModeButton(
          key: const ValueKey('timeline-onion-prev-count'),
          label: 'P${onionSkin.previousCount}',
          selected: false,
          enabled: true,
          onTap: () => controller.setOnionSkinPreviousCount(
            (onionSkin.previousCount + 1) % 5,
          ),
        ),
        _ModeButton(
          key: const ValueKey('timeline-onion-next-count'),
          label: 'N${onionSkin.nextCount}',
          selected: false,
          enabled: true,
          onTap: () =>
              controller.setOnionSkinNextCount((onionSkin.nextCount + 1) % 5),
        ),
        _ModeButton(
          key: const ValueKey('timeline-onion-sampling'),
          label: onionSkin.sampling == EngineOnionSkinSampling.byDistinctDrawing
              ? 'Distinct'
              : 'Frames',
          selected:
              onionSkin.sampling == EngineOnionSkinSampling.byDistinctDrawing,
          enabled: true,
          onTap: () => controller.setOnionSkinSampling(
            onionSkin.sampling == EngineOnionSkinSampling.byDistinctDrawing
                ? EngineOnionSkinSampling.byTimelineFrame
                : EngineOnionSkinSampling.byDistinctDrawing,
          ),
        ),
      ],
    );
  }
}

class _CommandButton extends StatelessWidget {
  const _CommandButton({
    required this.label,
    required this.enabled,
    required this.onTap,
    this.icon,
    super.key,
  });

  final String label;
  final IconData? icon;
  final bool enabled;
  final Future<void> Function() onTap;

  @override
  Widget build(BuildContext context) {
    return _TinyTimelineButton(
      label: label,
      icon: icon,
      enabled: enabled,
      selected: false,
      onTap: () => unawaited(onTap()),
    );
  }
}

class _ModeButton extends StatelessWidget {
  const _ModeButton({
    required this.label,
    required this.selected,
    required this.enabled,
    required this.onTap,
    super.key,
  });

  final String label;
  final bool selected;
  final bool enabled;
  final Future<void> Function() onTap;

  @override
  Widget build(BuildContext context) {
    return _TinyTimelineButton(
      label: label,
      enabled: enabled,
      selected: selected,
      onTap: () => unawaited(onTap()),
    );
  }
}

class _TinyTimelineButton extends StatelessWidget {
  const _TinyTimelineButton({
    required this.label,
    required this.enabled,
    required this.selected,
    required this.onTap,
    this.icon,
  });

  final String label;
  final IconData? icon;
  final bool enabled;
  final bool selected;
  final VoidCallback onTap;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final background = selected
        ? Color.lerp(colors.editorControlSurfaceRaised, colors.primary, 0.5)!
        : colors.editorControlSurfaceRaised;
    return Padding(
      padding: const EdgeInsets.only(right: 2),
      child: GestureDetector(
        behavior: HitTestBehavior.opaque,
        onTap: enabled ? onTap : null,
        child: Container(
          height: 20,
          constraints: const BoxConstraints(minWidth: 28),
          alignment: Alignment.center,
          padding: const EdgeInsets.symmetric(horizontal: 6),
          decoration: BoxDecoration(
            color: enabled
                ? background
                : colors.editorControlSurface.withValues(alpha: 0.45),
            border: Border.all(
              color: selected ? colors.primary : colors.editorControlBorder,
            ),
            borderRadius: BorderRadius.circular(AppDims.radiusSm),
          ),
          child: icon == null
              ? Text(
                  label,
                  overflow: TextOverflow.ellipsis,
                ).xSmall.singleLine.ellipsis.foreground
              : Row(
                  mainAxisSize: MainAxisSize.min,
                  children: [
                    Icon(icon, size: 12, color: colors.foreground),
                    const SizedBox(width: 3),
                    Text(
                      label,
                      overflow: TextOverflow.ellipsis,
                    ).xSmall.singleLine.ellipsis.foreground,
                  ],
                ),
        ),
      ),
    );
  }
}

class _TimelineAreaCompositionDropTarget extends ConsumerStatefulWidget {
  const _TimelineAreaCompositionDropTarget({required this.child});

  final Widget child;

  @override
  ConsumerState<_TimelineAreaCompositionDropTarget> createState() =>
      _TimelineAreaCompositionDropTargetState();
}

class _TimelineAreaCompositionDropTargetState
    extends ConsumerState<_TimelineAreaCompositionDropTarget> {
  bool _hovered = false;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return DragTarget<EngineCompositionSnapshot>(
      onWillAcceptWithDetails: (details) {
        final canDrop = ref
            .read(timelinePanelControllerProvider.notifier)
            .canCreateCompositionLayerFromMedia(details.data.id);
        if (canDrop && !_hovered) {
          setState(() => _hovered = true);
        }
        return canDrop;
      },
      onLeave: (_) {
        if (_hovered) {
          setState(() => _hovered = false);
        }
      },
      onAcceptWithDetails: (details) {
        if (_hovered) {
          setState(() => _hovered = false);
        }
        unawaited(
          ref
              .read(timelinePanelControllerProvider.notifier)
              .createCompositionLayerFromMedia(details.data.id),
        );
      },
      builder: (context, candidates, rejects) {
        return DecoratedBox(
          decoration: BoxDecoration(
            border: Border.all(
              color: _hovered
                  ? colors.primary.withValues(alpha: 0.78)
                  : const Color(0x00000000),
              width: 2,
            ),
          ),
          child: widget.child,
        );
      },
    );
  }
}
