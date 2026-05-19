import 'dart:async';

import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/ui/app_tooltip.dart';
import 'package:flutter/services.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' hide IconButton;

class TimelineArea extends StatelessWidget {
  const TimelineArea({super.key});

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return _TimelineAreaCompositionDropTarget(
      child: ColoredBox(
        color: colors.timeline,
        child: Stack(
          children: const [
            Positioned.fill(child: _TimelineScroller()),
            Positioned(
              right: 4,
              top: 3,
              bottom: 3,
              width: 16,
              child: _TimelineScrollbar(),
            ),
            Positioned(
              top: 4,
              left: 8,
              right: 28,
              child: _TimelineCommandStrip(),
            ),
          ],
        ),
      ),
    );
  }
}

class _TimelineScroller extends ConsumerWidget {
  const _TimelineScroller();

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
    return SingleChildScrollView(
      scrollDirection: Axis.horizontal,
      child: SizedBox(
        width: contentWidth,
        child: Stack(
          children: const [
            Positioned(
              left: 0,
              top: 0,
              right: 0,
              height: AppDims.timelineTimecodeHeight,
              child: _TimelineRuler(),
            ),
            Positioned(
              left: 0,
              top:
                  AppDims.timelineTimecodeHeight +
                  AppDims.timelineTrackHeaderHeight,
              right: 0,
              bottom: 0,
              child: _TimelineTracks(),
            ),
            Positioned.fill(child: _TimelineScrubSurface()),
            Positioned.fill(child: _TimelinePlayhead()),
          ],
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
                  child: Text('$frame').xSmall.muted,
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
    return IgnorePointer(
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
    return Container(
      key: ValueKey('timeline-track-row-${layer.id}'),
      height: AppDims.timelineTrackRowHeight,
      color: active
          ? Color.lerp(colors.trackItem, colors.primary, 0.18)
          : colors.trackItem.withValues(alpha: 0.72),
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
          if (rasterTimeline != null)
            for (final exposure in rasterTimeline.exposures)
              _ExposureBlock(
                key: ValueKey(
                  'timeline-exposure-${layer.id}-${exposure.start}',
                ),
                exposure: exposure,
                pixelsPerFrame: pixelsPerFrame,
              )
          else
            Positioned(
              left: 0,
              right: 0,
              top: 3,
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
    required this.pixelsPerFrame,
    super.key,
  });

  final EngineExposureSpanSnapshot exposure;
  final double pixelsPerFrame;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final blockColor = exposure.isBlank
        ? colors.timeline.withValues(alpha: 0.55)
        : Color.lerp(colors.primary, colors.foreground, 0.28)!;
    return Positioned(
      left: exposure.start * pixelsPerFrame,
      top: 2,
      width: (exposure.length * pixelsPerFrame).clamp(3.0, 20000.0),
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
        child: exposure.length >= 4 && !exposure.isBlank
            ? Align(
                alignment: Alignment.centerLeft,
                child: Padding(
                  padding: const EdgeInsets.symmetric(horizontal: 4),
                  child: Text('${exposure.drawingId}').xSmall.foreground,
                ),
              )
            : null,
      ),
    );
  }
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
        ),
      ),
    );
    final activeLayer = state.$2.where((layer) => layer.id == state.$1);
    final rasterTimeline = state.$3[state.$1];
    final enabled =
        activeLayer.isNotEmpty &&
        activeLayer.first.kind == EngineLayerKind.raster &&
        rasterTimeline != null;
    return DecoratedBox(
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
              _PlaybackButton(
                key: const ValueKey('timeline-playback-toggle'),
                active: state.$4,
                onTap: () => ref
                    .read(timelinePanelControllerProvider.notifier)
                    .togglePlayback(),
              ),
              const SizedBox(width: 6),
              _CommandButton(
                key: const ValueKey('timeline-command-create-blank'),
                label: 'Blank',
                enabled: enabled,
                onTap: () => ref
                    .read(timelinePanelControllerProvider.notifier)
                    .createBlankFrameAtActiveFrame(),
              ),
              _CommandButton(
                key: const ValueKey('timeline-command-duplicate'),
                label: 'Dup',
                enabled: enabled,
                onTap: () => ref
                    .read(timelinePanelControllerProvider.notifier)
                    .duplicateDrawingAtActiveFrame(),
              ),
              _CommandButton(
                key: const ValueKey('timeline-command-linked'),
                label: 'Link',
                enabled: enabled,
                onTap: () => ref
                    .read(timelinePanelControllerProvider.notifier)
                    .duplicateLinkedDrawingAtActiveFrame(),
              ),
              _CommandButton(
                key: const ValueKey('timeline-command-hold'),
                label: 'Hold+',
                enabled: enabled,
                onTap: () => ref
                    .read(timelinePanelControllerProvider.notifier)
                    .insertHoldFrameAtActiveFrame(),
              ),
              _CommandButton(
                key: const ValueKey('timeline-command-clear'),
                label: 'Clear',
                enabled: enabled,
                onTap: () => ref
                    .read(timelinePanelControllerProvider.notifier)
                    .clearExposureAtActiveFrame(),
              ),
              const SizedBox(width: 6),
              if (rasterTimeline != null) ...[
                _ModeButton(
                  key: const ValueKey('timeline-creation-hold'),
                  label: 'Hold',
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
                  label: '1f',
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
                  label: 'Fixed',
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
                const SizedBox(width: 6),
                _ModeButton(
                  key: const ValueKey('timeline-pre-none'),
                  label: 'None',
                  selected:
                      rasterTimeline.preBehavior == EnginePrePostBehavior.none,
                  enabled: enabled,
                  onTap: () => ref
                      .read(timelinePanelControllerProvider.notifier)
                      .setPreBehavior(EnginePrePostBehavior.none),
                ),
                _ModeButton(
                  key: const ValueKey('timeline-pre-hold'),
                  label: 'Hold',
                  selected:
                      rasterTimeline.preBehavior == EnginePrePostBehavior.hold,
                  enabled: enabled,
                  onTap: () => ref
                      .read(timelinePanelControllerProvider.notifier)
                      .setPreBehavior(EnginePrePostBehavior.hold),
                ),
                _ModeButton(
                  key: const ValueKey('timeline-pre-loop'),
                  label: 'Loop',
                  selected:
                      rasterTimeline.preBehavior == EnginePrePostBehavior.loop,
                  enabled: enabled,
                  onTap: () => ref
                      .read(timelinePanelControllerProvider.notifier)
                      .setPreBehavior(EnginePrePostBehavior.loop),
                ),
                _ModeButton(
                  key: const ValueKey('timeline-pre-pingpong'),
                  label: 'Ping',
                  selected:
                      rasterTimeline.preBehavior ==
                      EnginePrePostBehavior.pingPong,
                  enabled: enabled,
                  onTap: () => ref
                      .read(timelinePanelControllerProvider.notifier)
                      .setPreBehavior(EnginePrePostBehavior.pingPong),
                ),
                const SizedBox(width: 6),
                _ModeButton(
                  key: const ValueKey('timeline-post-none'),
                  label: 'None',
                  selected:
                      rasterTimeline.postBehavior == EnginePrePostBehavior.none,
                  enabled: enabled,
                  onTap: () => ref
                      .read(timelinePanelControllerProvider.notifier)
                      .setPostBehavior(EnginePrePostBehavior.none),
                ),
                _ModeButton(
                  key: const ValueKey('timeline-post-hold'),
                  label: 'Hold',
                  selected:
                      rasterTimeline.postBehavior == EnginePrePostBehavior.hold,
                  enabled: enabled,
                  onTap: () => ref
                      .read(timelinePanelControllerProvider.notifier)
                      .setPostBehavior(EnginePrePostBehavior.hold),
                ),
                _ModeButton(
                  key: const ValueKey('timeline-post-loop'),
                  label: 'Loop',
                  selected:
                      rasterTimeline.postBehavior == EnginePrePostBehavior.loop,
                  enabled: enabled,
                  onTap: () => ref
                      .read(timelinePanelControllerProvider.notifier)
                      .setPostBehavior(EnginePrePostBehavior.loop),
                ),
                _ModeButton(
                  key: const ValueKey('timeline-post-pingpong'),
                  label: 'Ping',
                  selected:
                      rasterTimeline.postBehavior ==
                      EnginePrePostBehavior.pingPong,
                  enabled: enabled,
                  onTap: () => ref
                      .read(timelinePanelControllerProvider.notifier)
                      .setPostBehavior(EnginePrePostBehavior.pingPong),
                ),
                const SizedBox(width: 6),
                _OnionSkinControls(onionSkin: state.$5),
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
          onTap: () => controller.setOnionSkinNextCount(
            (onionSkin.nextCount + 1) % 5,
          ),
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
    super.key,
  });

  final String label;
  final bool enabled;
  final Future<void> Function() onTap;

  @override
  Widget build(BuildContext context) {
    return _TinyTimelineButton(
      label: label,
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
  });

  final String label;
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
          child: Text(
            label,
            overflow: TextOverflow.ellipsis,
          ).xSmall.singleLine.ellipsis.foreground,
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

class _TimelineScrollbar extends StatelessWidget {
  const _TimelineScrollbar();

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return Container(
      decoration: BoxDecoration(
        color: colors.scrollbarBg,
        borderRadius: BorderRadius.circular(20),
        border: Border.all(color: colors.border),
      ),
      child: Align(
        alignment: Alignment.topCenter,
        child: FractionallySizedBox(
          heightFactor: 0.12,
          widthFactor: 0.75,
          child: Container(
            decoration: BoxDecoration(
              color: colors.scrollbarThumb,
              borderRadius: BorderRadius.circular(20),
              boxShadow: [
                BoxShadow(
                  color: colors.scrollbarShadow,
                  blurRadius: 3,
                  offset: const Offset(0, 6),
                ),
              ],
            ),
          ),
        ),
      ),
    );
  }
}
