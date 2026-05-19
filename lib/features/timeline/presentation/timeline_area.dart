import 'dart:async';

import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/domain/timeline_metrics.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/ui/app_tooltip.dart';
import 'package:flutter/gestures.dart';
import 'package:flutter/services.dart';
import 'package:flutter/widgets.dart' as widgets;
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' hide IconButton;

const Object _timelineExposurePopoverRegion = Object();
const Object _timelineOnionPopoverRegion = Object();
const Object _timelineRangePopoverRegion = Object();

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
    final metrics = TimelineMetrics(
      durationFrames: durationFrames,
      pixelsPerFrame: pixelsPerFrame,
    );
    final contentWidth = (durationFrames * pixelsPerFrame).clamp(
      360.0,
      24000.0,
    );
    final colors = ColorScheme.of(context);
    return widgets.Listener(
      onPointerSignal: (event) {
        if (event is PointerScrollEvent &&
            HardwareKeyboard.instance.isControlPressed) {
          final factor = event.scrollDelta.dy < 0 ? 1.12 : 1 / 1.12;
          ref
              .read(timelinePanelControllerProvider.notifier)
              .zoomTimelineBy(factor);
        }
      },
      child: widgets.RawScrollbar(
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
                      Positioned.fill(child: _TimelineGrid(metrics: metrics)),
                      const Positioned.fill(child: _TimelineScrubSurface()),
                      Builder(
                        builder: (context) {
                          return widgets.Listener(
                            behavior: HitTestBehavior.translucent,
                            onPointerDown: (event) {
                              final box =
                                  context.findRenderObject() as RenderBox?;
                              if (box == null) {
                                return;
                              }
                              final local = box.globalToLocal(event.position);
                              _setActiveFrame(
                                ref,
                                (local.dx / pixelsPerFrame).floor(),
                                durationFrames,
                              );
                            },
                            child: Column(
                              crossAxisAlignment: CrossAxisAlignment.stretch,
                              children: [
                                SizedBox(
                                  height: AppDims.timelineTimecodeHeight,
                                  child: _TimelineRuler(metrics: metrics),
                                ),
                                ColoredBox(
                                  color: colors.tracksHeader,
                                  child: SizedBox(
                                    height: AppDims.timelineTrackHeaderHeight,
                                    child: DecoratedBox(
                                      decoration: BoxDecoration(
                                        border: Border(
                                          bottom: BorderSide(
                                            color: colors.border,
                                          ),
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
                          );
                        },
                      ),
                      const Positioned.fill(child: _TimelinePlayhead()),
                    ],
                  ),
                );
              },
            ),
          ),
        ),
      ),
    );
  }
}

class _TimelineRuler extends ConsumerWidget {
  const _TimelineRuler({required this.metrics});

  final TimelineMetrics metrics;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final colors = ColorScheme.of(context);
    return DecoratedBox(
      key: const ValueKey('timeline-ruler'),
      decoration: BoxDecoration(
        color: colors.tracksHeader.withValues(alpha: 0.88),
        border: Border(bottom: BorderSide(color: colors.border)),
      ),
      child: CustomPaint(
        key: const ValueKey('timeline-ruler-labels'),
        painter: _TimelineRulerPainter(
          metrics: metrics,
          color: colors.mutedForeground,
        ),
      ),
    );
  }
}

class _TimelineRulerPainter extends CustomPainter {
  const _TimelineRulerPainter({required this.metrics, required this.color});

  final TimelineMetrics metrics;
  final Color color;

  @override
  void paint(Canvas canvas, Size size) {
    var lastRight = -double.infinity;
    for (
      var frame = 0;
      frame < metrics.durationFrames;
      frame += metrics.majorTickEvery
    ) {
      final label = '${frame + 1}';
      final painter = TextPainter(
        text: TextSpan(
          text: label,
          style: TextStyle(color: color, fontSize: 10),
        ),
        maxLines: 1,
        textDirection: TextDirection.ltr,
      )..layout();
      final x = metrics.xForFrame(frame) + 2;
      if (x < lastRight + 3 || x + painter.width > size.width) {
        continue;
      }
      painter.paint(canvas, Offset(x, 4));
      lastRight = x + painter.width;
    }
  }

  @override
  bool shouldRepaint(covariant _TimelineRulerPainter oldDelegate) {
    return oldDelegate.metrics.durationFrames != metrics.durationFrames ||
        oldDelegate.metrics.pixelsPerFrame != metrics.pixelsPerFrame ||
        oldDelegate.color != color;
  }
}

class _TimelineGrid extends StatelessWidget {
  const _TimelineGrid({required this.metrics});

  final TimelineMetrics metrics;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return CustomPaint(
      key: const ValueKey('timeline-frame-grid'),
      painter: _TimelineGridPainter(
        metrics: metrics,
        minorColor: colors.border.withValues(alpha: 0.34),
        majorColor: colors.border.withValues(alpha: 0.62),
      ),
    );
  }
}

class _TimelineGridPainter extends CustomPainter {
  const _TimelineGridPainter({
    required this.metrics,
    required this.minorColor,
    required this.majorColor,
  });

  final TimelineMetrics metrics;
  final Color minorColor;
  final Color majorColor;

  @override
  void paint(Canvas canvas, Size size) {
    final minorPaint = Paint()
      ..color = minorColor
      ..strokeWidth = 1;
    final majorPaint = Paint()
      ..color = majorColor
      ..strokeWidth = 1;
    for (
      var frame = 0;
      frame <= metrics.durationFrames;
      frame += metrics.minorTickEvery
    ) {
      final x = metrics.xForFrame(frame) + 0.5;
      final paint = frame % metrics.majorTickEvery == 0
          ? majorPaint
          : minorPaint;
      canvas.drawLine(Offset(x, 0), Offset(x, size.height), paint);
    }
  }

  @override
  bool shouldRepaint(covariant _TimelineGridPainter oldDelegate) {
    return oldDelegate.metrics.durationFrames != metrics.durationFrames ||
        oldDelegate.metrics.pixelsPerFrame != metrics.pixelsPerFrame ||
        oldDelegate.minorColor != minorColor ||
        oldDelegate.majorColor != majorColor;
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
          if (rasterTimeline != null)
            _LayerRangeBlock(
              key: ValueKey('timeline-layer-range-${layer.id}'),
              layer: layer,
              layerStart: layerStart,
              layerEnd: layerEnd,
              durationFrames: durationFrames,
              pixelsPerFrame: pixelsPerFrame,
              active: active,
              bodyInteractive: false,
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
                  layerStart: layerStart,
                  layerEnd: layerEnd,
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
                  onScrubFrame: (frame) =>
                      _setActiveFrame(ref, frame, durationFrames),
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
          if (rasterTimeline == null)
            _LayerRangeBlock(
              key: ValueKey('timeline-layer-range-${layer.id}'),
              layer: layer,
              layerStart: layerStart,
              layerEnd: layerEnd,
              durationFrames: durationFrames,
              pixelsPerFrame: pixelsPerFrame,
              active: active,
              bodyInteractive: true,
            ),
        ],
      ),
    );
  }
}

class _LayerRangeBlock extends ConsumerStatefulWidget {
  const _LayerRangeBlock({
    required this.layer,
    required this.layerStart,
    required this.layerEnd,
    required this.durationFrames,
    required this.pixelsPerFrame,
    required this.active,
    required this.bodyInteractive,
    super.key,
  });

  final EngineLayerSnapshot layer;
  final int layerStart;
  final int layerEnd;
  final int durationFrames;
  final double pixelsPerFrame;
  final bool active;
  final bool bodyInteractive;

  @override
  ConsumerState<_LayerRangeBlock> createState() => _LayerRangeBlockState();
}

class _LayerRangeBlockState extends ConsumerState<_LayerRangeBlock> {
  bool _hovered = false;
  int? _draftStart;
  int? _draftEnd;
  int _dragStartFrame = 0;
  int _dragEndFrame = 0;
  double _dragDeltaX = 0;

  int get _visualStart => _draftStart ?? widget.layerStart;
  int get _visualEnd => _draftEnd ?? widget.layerEnd;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final width = ((_visualEnd - _visualStart) * widget.pixelsPerFrame).clamp(
      3.0,
      24000.0,
    );
    final borderColor = widget.active
        ? colors.primary.withValues(alpha: 0.58)
        : colors.border.withValues(alpha: 0.68);
    final body = MouseRegion(
      onEnter: (_) => setState(() => _hovered = true),
      onExit: (_) => setState(() => _hovered = false),
      child: Stack(
        clipBehavior: Clip.none,
        children: [
          Positioned.fill(
            child: widget.bodyInteractive
                ? GestureDetector(
                    behavior: HitTestBehavior.opaque,
                    onTapDown: (details) =>
                        _setFrameFromLocalX(details.localPosition.dx),
                    child: _LayerRangeDecoration(
                      active: widget.active,
                      borderColor: borderColor,
                    ),
                  )
                : IgnorePointer(
                    child: _LayerRangeDecoration(
                      active: widget.active,
                      borderColor: borderColor,
                    ),
                  ),
          ),
          _RangeResizeHandle(
            handleKey: ValueKey(
              'timeline-layer-range-start-${widget.layer.id}',
            ),
            alignment: Alignment.centerLeft,
            visible: _hovered || _draftStart != null || _draftEnd != null,
            onDragStart: _beginRangeDrag,
            onDragUpdate: (dx) => _updateStartDrag(dx),
            onDragEnd: _commitRangeDrag,
          ),
          _RangeResizeHandle(
            handleKey: ValueKey('timeline-layer-range-end-${widget.layer.id}'),
            alignment: Alignment.centerRight,
            visible: _hovered || _draftStart != null || _draftEnd != null,
            onDragStart: _beginRangeDrag,
            onDragUpdate: (dx) => _updateEndDrag(dx),
            onDragEnd: _commitRangeDrag,
          ),
          if (_draftStart != null || _draftEnd != null)
            Positioned(
              left: 6,
              top: -24,
              child: _RangeDragReadout(
                startFrame: _visualStart,
                endFrameExclusive: _visualEnd,
              ),
            ),
        ],
      ),
    );

    return Positioned(
      left: _visualStart * widget.pixelsPerFrame,
      top: 1,
      width: width,
      height: AppDims.timelineTrackRowHeight - 2,
      child: body,
    );
  }

  void _beginRangeDrag() {
    _dragStartFrame = widget.layerStart;
    _dragEndFrame = widget.layerEnd;
    _dragDeltaX = 0;
    setState(() {
      _draftStart = widget.layerStart;
      _draftEnd = widget.layerEnd;
    });
  }

  void _updateStartDrag(double dx) {
    _dragDeltaX += dx;
    final deltaFrames = (_dragDeltaX / widget.pixelsPerFrame).round();
    final nextStart = (_dragStartFrame + deltaFrames)
        .clamp(0, _dragEndFrame - 1)
        .toInt();
    if (nextStart == _draftStart) {
      return;
    }
    setState(() => _draftStart = nextStart);
  }

  void _updateEndDrag(double dx) {
    _dragDeltaX += dx;
    final deltaFrames = (_dragDeltaX / widget.pixelsPerFrame).round();
    final nextEnd = (_dragEndFrame + deltaFrames)
        .clamp(_dragStartFrame + 1, widget.durationFrames)
        .toInt();
    if (nextEnd == _draftEnd) {
      return;
    }
    setState(() => _draftEnd = nextEnd);
  }

  void _commitRangeDrag() {
    final start = _visualStart;
    final end = _visualEnd;
    setState(() {
      _draftStart = null;
      _draftEnd = null;
    });
    if (start == widget.layerStart && end == widget.layerEnd) {
      return;
    }
    unawaited(
      ref
          .read(timelinePanelControllerProvider.notifier)
          .setLayerFrameRange(
            widget.layer,
            startFrame: start,
            endFrameExclusive: end,
          ),
    );
  }

  void _setFrameFromLocalX(double localX) {
    final frame = (_visualStart + (localX / widget.pixelsPerFrame).floor())
        .clamp(0, widget.durationFrames - 1)
        .toInt();
    _setActiveFrame(ref, frame, widget.durationFrames);
  }
}

class _RangeResizeHandle extends StatelessWidget {
  const _RangeResizeHandle({
    required this.handleKey,
    required this.alignment,
    required this.visible,
    required this.onDragStart,
    required this.onDragUpdate,
    required this.onDragEnd,
  });

  final Key handleKey;
  final Alignment alignment;
  final bool visible;
  final VoidCallback onDragStart;
  final ValueChanged<double> onDragUpdate;
  final VoidCallback onDragEnd;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final startAligned = alignment == Alignment.centerLeft;
    return Positioned.fill(
      child: Stack(
        children: [
          Positioned(
            key: handleKey,
            left: startAligned ? 0 : null,
            right: startAligned ? null : 0,
            top: 0,
            bottom: 0,
            width: 20,
            child: MouseRegion(
              cursor: SystemMouseCursors.resizeLeftRight,
              child: widgets.Listener(
                behavior: HitTestBehavior.opaque,
                onPointerDown: (_) => onDragStart(),
                onPointerMove: (event) => onDragUpdate(event.delta.dx),
                onPointerUp: (_) => onDragEnd(),
                onPointerCancel: (_) => onDragEnd(),
                child: Align(
                  alignment: startAligned
                      ? Alignment.centerLeft
                      : Alignment.centerRight,
                  child: SizedBox(
                    width: visible ? 4 : 3,
                    height: AppDims.timelineTrackRowHeight - 3,
                    child: ColoredBox(
                      color: colors.primary.withValues(
                        alpha: visible ? 0.9 : 0.58,
                      ),
                    ),
                  ),
                ),
              ),
            ),
          ),
        ],
      ),
    );
  }
}

class _LayerRangeDecoration extends StatelessWidget {
  const _LayerRangeDecoration({
    required this.active,
    required this.borderColor,
  });

  final bool active;
  final Color borderColor;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return DecoratedBox(
      decoration: BoxDecoration(
        color: active
            ? colors.primary.withValues(alpha: 0.08)
            : colors.trackItem.withValues(alpha: 0.08),
        border: Border.all(color: borderColor, width: 1.2),
        borderRadius: BorderRadius.circular(AppDims.radiusSm),
      ),
    );
  }
}

class _RangeDragReadout extends StatelessWidget {
  const _RangeDragReadout({
    required this.startFrame,
    required this.endFrameExclusive,
  });

  final int startFrame;
  final int endFrameExclusive;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final duration = endFrameExclusive - startFrame;
    return DecoratedBox(
      decoration: BoxDecoration(
        color: colors.tooltipBackground,
        borderRadius: BorderRadius.circular(AppDims.radiusSm),
        border: Border.all(color: colors.border),
      ),
      child: Padding(
        padding: const EdgeInsets.symmetric(horizontal: 6, vertical: 3),
        child: Text(
          'Start ${startFrame + 1}  End $endFrameExclusive  Duration $duration',
        ).xSmall.foreground,
      ),
    );
  }
}

class _ExposureBlock extends ConsumerStatefulWidget {
  const _ExposureBlock({
    required this.exposure,
    required this.celLabel,
    required this.layerStart,
    required this.layerEnd,
    required this.pixelsPerFrame,
    required this.visualStart,
    required this.visualLength,
    required this.onScrubFrame,
    super.key,
  });

  final EngineExposureSpanSnapshot exposure;
  final String? celLabel;
  final int layerStart;
  final int layerEnd;
  final double pixelsPerFrame;
  final int visualStart;
  final int visualLength;
  final ValueChanged<int> onScrubFrame;

  @override
  ConsumerState<_ExposureBlock> createState() => _ExposureBlockState();
}

class _ExposureBlockState extends ConsumerState<_ExposureBlock> {
  bool _hovered = false;
  int? _draftStart;
  int? _draftEnd;
  int _dragStartFrame = 0;
  int _dragEndFrame = 0;
  double _dragDeltaX = 0;

  int get _visualStart => _draftStart ?? widget.visualStart;
  int get _visualEnd => _draftEnd ?? widget.visualStart + widget.visualLength;
  int get _visualLength => _visualEnd - _visualStart;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final blockColor = widget.exposure.isBlank
        ? colors.timeline.withValues(alpha: 0.55)
        : Color.lerp(colors.primary, colors.foreground, 0.28)!;
    return Positioned(
      left: _visualStart * widget.pixelsPerFrame,
      top: 2,
      width: (_visualLength * widget.pixelsPerFrame).clamp(3.0, 20000.0),
      height: AppDims.timelineTrackRowHeight - 4,
      child: MouseRegion(
        onEnter: (_) => setState(() => _hovered = true),
        onExit: (_) => setState(() => _hovered = false),
        child: Stack(
          clipBehavior: Clip.none,
          children: [
            Positioned.fill(
              child: GestureDetector(
                behavior: HitTestBehavior.opaque,
                onTapDown: (details) {
                  widget.onScrubFrame(
                    _visualStart +
                        (details.localPosition.dx / widget.pixelsPerFrame)
                            .floor(),
                  );
                },
                child: DecoratedBox(
                  decoration: BoxDecoration(
                    color: blockColor.withValues(
                      alpha: widget.exposure.isBlank ? 0.36 : 0.72,
                    ),
                    border: Border.all(
                      color: widget.exposure.isBlank
                          ? colors.border.withValues(alpha: 0.7)
                          : colors.primary.withValues(alpha: 0.78),
                    ),
                    borderRadius: BorderRadius.circular(AppDims.radiusSm),
                  ),
                  child: _visualLength >= 4 && !widget.exposure.isBlank
                      ? Align(
                          alignment: Alignment.centerLeft,
                          child: Padding(
                            padding: const EdgeInsets.only(left: 9, right: 5),
                            child: Text(
                              widget.celLabel ?? '',
                            ).xSmall.foreground,
                          ),
                        )
                      : null,
                ),
              ),
            ),
            _RangeResizeHandle(
              handleKey: ValueKey(
                'timeline-exposure-start-${widget.exposure.layerId}-${widget.exposure.start}',
              ),
              alignment: Alignment.centerLeft,
              visible: _hovered || _draftStart != null || _draftEnd != null,
              onDragStart: _beginExposureDrag,
              onDragUpdate: _updateStartDrag,
              onDragEnd: _commitExposureDrag,
            ),
            _RangeResizeHandle(
              handleKey: ValueKey(
                'timeline-exposure-end-${widget.exposure.layerId}-${widget.exposure.start}',
              ),
              alignment: Alignment.centerRight,
              visible: _hovered || _draftStart != null || _draftEnd != null,
              onDragStart: _beginExposureDrag,
              onDragUpdate: _updateEndDrag,
              onDragEnd: _commitExposureDrag,
            ),
            if (_draftStart != null || _draftEnd != null)
              Positioned(
                left: 6,
                top: -24,
                child: _RangeDragReadout(
                  startFrame: _visualStart,
                  endFrameExclusive: _visualEnd,
                ),
              ),
          ],
        ),
      ),
    );
  }

  void _beginExposureDrag() {
    _dragStartFrame = widget.visualStart;
    _dragEndFrame = widget.visualStart + widget.visualLength;
    _dragDeltaX = 0;
    setState(() {
      _draftStart = _dragStartFrame;
      _draftEnd = _dragEndFrame;
    });
  }

  void _updateStartDrag(double dx) {
    _dragDeltaX += dx;
    final deltaFrames = (_dragDeltaX / widget.pixelsPerFrame).round();
    final nextStart = (_dragStartFrame + deltaFrames)
        .clamp(widget.layerStart, _dragEndFrame - 1)
        .toInt();
    if (nextStart == _draftStart) {
      return;
    }
    setState(() => _draftStart = nextStart);
  }

  void _updateEndDrag(double dx) {
    _dragDeltaX += dx;
    final deltaFrames = (_dragDeltaX / widget.pixelsPerFrame).round();
    final nextEnd = (_dragEndFrame + deltaFrames)
        .clamp(_dragStartFrame + 1, widget.layerEnd)
        .toInt();
    if (nextEnd == _draftEnd) {
      return;
    }
    setState(() => _draftEnd = nextEnd);
  }

  void _commitExposureDrag() {
    final start = _visualStart;
    final end = _visualEnd;
    setState(() {
      _draftStart = null;
      _draftEnd = null;
    });
    if (start == widget.visualStart &&
        end == widget.visualStart + widget.visualLength) {
      return;
    }
    unawaited(
      ref
          .read(timelinePanelControllerProvider.notifier)
          .setRasterExposureFrameRange(
            exposure: widget.exposure,
            startFrame: start,
            endFrameExclusive: end,
          ),
    );
  }
}

void _setActiveFrame(WidgetRef ref, int frame, int durationFrames) {
  final boundedFrame = frame.clamp(0, durationFrames - 1).toInt();
  unawaited(
    ref
        .read(timelinePanelControllerProvider.notifier)
        .setActiveFrame(boundedFrame),
  );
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
                          _TimelineCommandGroup(
                            label: 'Transport',
                            children: [
                              _PlaybackButton(
                                key: const ValueKey('timeline-playback-toggle'),
                                active: timeline.$4,
                                onTap: () => ref
                                    .read(
                                      timelinePanelControllerProvider.notifier,
                                    )
                                    .togglePlayback(),
                              ),
                              _FrameReadout(
                                frameIndex: timeline.$6,
                                fpsNumerator: timeline.$7,
                                fpsDenominator: timeline.$8,
                              ),
                            ],
                          ),
                          _TimelineZoomControls(fitWidth: fitWidth),
                          _TimelineCommandGroup(
                            label: 'Cel',
                            children: [
                              _CommandButton(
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
                              _CommandButton(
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
                              _CommandButton(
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
                              _CommandButton(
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
                              _CommandButton(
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
                            _LayerRangePopoverButton(
                              layer: layer,
                              durationFrames: timeline.$9,
                            ),
                          if (rasterTimeline != null)
                            _ExposurePopoverButton(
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
                    child: _OnionSkinHeaderControls(onionSkin: timeline.$5),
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

class _TimelineZoomControls extends ConsumerWidget {
  const _TimelineZoomControls({required this.fitWidth});

  final double fitWidth;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final pixelsPerFrame = ref.watch(
      timelinePanelControllerProvider.select((state) => state.pixelsPerFrame),
    );
    final controller = ref.read(timelinePanelControllerProvider.notifier);
    return _TimelineCommandGroup(
      label: 'Scale',
      children: [
        _TinyTimelineButton(
          key: const ValueKey('timeline-zoom-out'),
          label: '-',
          enabled: true,
          selected: false,
          onTap: () => controller.zoomTimelineBy(1 / 1.18),
        ),
        SizedBox(
          key: const ValueKey('timeline-zoom-slider'),
          width: 82,
          height: 20,
          child: _TimelineZoomSlider(
            value: pixelsPerFrame,
            onChanged: controller.setPixelsPerFrame,
          ),
        ),
        _TinyTimelineButton(
          key: const ValueKey('timeline-zoom-in'),
          label: '+',
          enabled: true,
          selected: false,
          onTap: () => controller.zoomTimelineBy(1.18),
        ),
        _TinyTimelineButton(
          key: const ValueKey('timeline-zoom-fit'),
          label: 'Fit',
          enabled: true,
          selected: false,
          onTap: () => controller.fitTimelineToWidth(fitWidth),
        ),
      ],
    );
  }
}

class _TimelineZoomSlider extends StatelessWidget {
  const _TimelineZoomSlider({required this.value, required this.onChanged});

  final double value;
  final ValueChanged<double> onChanged;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final normalized =
        (value - TimelinePanelState.minPixelsPerFrame) /
        (TimelinePanelState.maxPixelsPerFrame -
            TimelinePanelState.minPixelsPerFrame);
    return LayoutBuilder(
      builder: (context, constraints) {
        void setFromX(double x) {
          final t = (x / constraints.maxWidth).clamp(0.0, 1.0);
          onChanged(
            TimelinePanelState.minPixelsPerFrame +
                t *
                    (TimelinePanelState.maxPixelsPerFrame -
                        TimelinePanelState.minPixelsPerFrame),
          );
        }

        return GestureDetector(
          behavior: HitTestBehavior.opaque,
          onTapDown: (details) => setFromX(details.localPosition.dx),
          onHorizontalDragUpdate: (details) =>
              setFromX(details.localPosition.dx),
          child: MouseRegion(
            cursor: SystemMouseCursors.click,
            child: Stack(
              alignment: Alignment.centerLeft,
              children: [
                Container(
                  height: 4,
                  decoration: BoxDecoration(
                    color: colors.editorSliderTrack,
                    borderRadius: BorderRadius.circular(AppDims.radiusSm),
                  ),
                ),
                FractionallySizedBox(
                  widthFactor: normalized.clamp(0.0, 1.0),
                  child: Container(
                    height: 4,
                    decoration: BoxDecoration(
                      color: colors.editorSliderValue,
                      borderRadius: BorderRadius.circular(AppDims.radiusSm),
                    ),
                  ),
                ),
                Positioned(
                  left: (normalized.clamp(0.0, 1.0) * constraints.maxWidth) - 4,
                  child: SizedBox.square(
                    dimension: 8,
                    child: DecoratedBox(
                      decoration: BoxDecoration(
                        color: colors.editorSliderThumb,
                        borderRadius: BorderRadius.circular(8),
                        border: Border.all(color: colors.editorControlBorder),
                      ),
                    ),
                  ),
                ),
              ],
            ),
          ),
        );
      },
    );
  }
}

class _LayerRangePopoverButton extends StatelessWidget {
  const _LayerRangePopoverButton({
    required this.layer,
    required this.durationFrames,
  });

  final EngineLayerSnapshot layer;
  final int durationFrames;

  @override
  Widget build(BuildContext context) {
    return _TimelineCommandGroup(
      label: 'Layer',
      children: [
        _TinyTimelineButton(
          key: ValueKey('timeline-layer-range-popover-${layer.id}'),
          label: 'Range',
          enabled: true,
          selected: false,
          onTap: () {
            unawaited(
              showPopover<void>(
                context: context,
                alignment: Alignment.topLeft,
                anchorAlignment: Alignment.bottomLeft,
                widthConstraint: PopoverConstraint.intrinsic,
                heightConstraint: PopoverConstraint.flexible,
                modal: false,
                regionGroupId: _timelineRangePopoverRegion,
                builder: (_) => _TimelinePopoverPanel(
                  title: 'Layer Range',
                  child: _LayerRangeControls(
                    layer: layer,
                    durationFrames: durationFrames,
                    enabled: true,
                  ),
                ),
              ).future,
            );
          },
        ),
      ],
    );
  }
}

class _ExposurePopoverButton extends StatelessWidget {
  const _ExposurePopoverButton({
    required this.enabled,
    required this.rasterTimeline,
  });

  final bool enabled;
  final EngineRasterLayerTimelineSnapshot rasterTimeline;

  @override
  Widget build(BuildContext context) {
    return _TimelineCommandGroup(
      label: 'Options',
      children: [
        _TinyTimelineButton(
          key: const ValueKey('timeline-exposure-popover'),
          label: 'Exposure',
          enabled: enabled,
          selected: false,
          onTap: () {
            unawaited(
              showPopover<void>(
                context: context,
                alignment: Alignment.topLeft,
                anchorAlignment: Alignment.bottomLeft,
                widthConstraint: PopoverConstraint.intrinsic,
                heightConstraint: PopoverConstraint.flexible,
                modal: false,
                regionGroupId: _timelineExposurePopoverRegion,
                builder: (_) => _ExposureSettingsPopover(
                  enabled: enabled,
                  rasterTimeline: rasterTimeline,
                ),
              ).future,
            );
          },
        ),
      ],
    );
  }
}

class _ExposureSettingsPopover extends ConsumerWidget {
  const _ExposureSettingsPopover({
    required this.enabled,
    required this.rasterTimeline,
  });

  final bool enabled;
  final EngineRasterLayerTimelineSnapshot rasterTimeline;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final controller = ref.read(timelinePanelControllerProvider.notifier);
    return _TimelinePopoverPanel(
      title: 'Exposure',
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        mainAxisSize: MainAxisSize.min,
        children: [
          const Text('New Drawing Behavior').xSmall.muted,
          const SizedBox(height: 4),
          Row(
            mainAxisSize: MainAxisSize.min,
            children: [
              _ModeButton(
                key: const ValueKey('timeline-creation-hold'),
                label: 'Hold Until Next',
                selected:
                    rasterTimeline.creationMode ==
                    EngineExposureCreationMode.holdUntilNext,
                enabled: enabled,
                onTap: () => controller.setExposureCreationMode(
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
                onTap: () => controller.setExposureCreationMode(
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
                onTap: () => controller.setExposureCreationMode(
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
          const SizedBox(height: 8),
          const Text('Before Start').xSmall.muted,
          const SizedBox(height: 4),
          _PrePostButtons(
            prefix: 'pre',
            selected: rasterTimeline.preBehavior,
            enabled: enabled,
            onSelected: controller.setPreBehavior,
          ),
          const SizedBox(height: 8),
          const Text('After End').xSmall.muted,
          const SizedBox(height: 4),
          _PrePostButtons(
            prefix: 'post',
            selected: rasterTimeline.postBehavior,
            enabled: enabled,
            onSelected: controller.setPostBehavior,
          ),
        ],
      ),
    );
  }
}

class _PrePostButtons extends StatelessWidget {
  const _PrePostButtons({
    required this.prefix,
    required this.selected,
    required this.enabled,
    required this.onSelected,
  });

  final String prefix;
  final EnginePrePostBehavior selected;
  final bool enabled;
  final Future<void> Function(EnginePrePostBehavior behavior) onSelected;

  @override
  Widget build(BuildContext context) {
    return Row(
      mainAxisSize: MainAxisSize.min,
      children: [
        _prePostButton('none', 'None', EnginePrePostBehavior.none),
        _prePostButton('hold', 'Hold', EnginePrePostBehavior.hold),
        _prePostButton('loop', 'Loop', EnginePrePostBehavior.loop),
        _prePostButton('pingpong', 'Ping-Pong', EnginePrePostBehavior.pingPong),
      ],
    );
  }

  Widget _prePostButton(
    String keySuffix,
    String label,
    EnginePrePostBehavior behavior,
  ) {
    return _ModeButton(
      key: ValueKey('timeline-$prefix-$keySuffix'),
      label: label,
      selected: selected == behavior,
      enabled: enabled,
      onTap: () => onSelected(behavior),
    );
  }
}

class _OnionSkinHeaderControls extends ConsumerWidget {
  const _OnionSkinHeaderControls({required this.onionSkin});

  final EngineOnionSkinSettingsSnapshot onionSkin;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final controller = ref.read(timelinePanelControllerProvider.notifier);
    return _TimelineCommandGroup(
      label: 'Onion',
      children: [
        _ModeButton(
          key: const ValueKey('timeline-onion-toggle'),
          label: 'On',
          selected: onionSkin.enabled,
          enabled: true,
          onTap: () => controller.setOnionSkinEnabled(!onionSkin.enabled),
        ),
        _TinyTimelineButton(
          key: const ValueKey('timeline-onion-popover'),
          label: 'P${onionSkin.previousCount} N${onionSkin.nextCount}',
          enabled: true,
          selected: false,
          onTap: () {
            unawaited(
              showPopover<void>(
                context: context,
                alignment: Alignment.topRight,
                anchorAlignment: Alignment.bottomRight,
                widthConstraint: PopoverConstraint.intrinsic,
                heightConstraint: PopoverConstraint.flexible,
                modal: false,
                regionGroupId: _timelineOnionPopoverRegion,
                builder: (_) => _TimelinePopoverPanel(
                  title: 'Onion Skin',
                  child: _OnionSkinControls(onionSkin: onionSkin),
                ),
              ).future,
            );
          },
        ),
      ],
    );
  }
}

class _TimelinePopoverPanel extends StatelessWidget {
  const _TimelinePopoverPanel({required this.title, required this.child});

  final String title;
  final Widget child;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return DecoratedBox(
      decoration: BoxDecoration(
        color: colors.panel,
        border: Border.all(color: colors.border),
        borderRadius: BorderRadius.circular(AppDims.radius),
      ),
      child: Padding(
        padding: const EdgeInsets.all(8),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          mainAxisSize: MainAxisSize.min,
          children: [
            Text(title).xSmall.foreground,
            const SizedBox(height: 7),
            child,
          ],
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
          label: 'Start',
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
          label: 'End',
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
          label: 'Duration',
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
        .setLayerFrameRange(
          layer,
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
    super.key,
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
