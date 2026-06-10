import 'dart:ui' as ui;

import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_zoom_geometry.dart';
import 'package:animation_app/features/timeline/presentation/timeline_scroll_controller_utils.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter/widgets.dart' as widgets;
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' hide IconButton;

class TimelineFooterBar extends StatelessWidget {
  const TimelineFooterBar({
    required this.trackNamesWidth,
    required this.splitHandleWidth,
    required this.horizontalScrollController,
    this.trailingInsetWidth = 0,
    super.key,
  });

  final double trackNamesWidth;
  final double splitHandleWidth;
  final widgets.ScrollController horizontalScrollController;
  final double trailingInsetWidth;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return DecoratedBox(
      key: const ValueKey('timeline-footer-bar'),
      decoration: BoxDecoration(
        color: colors.bottomBar,
        border: Border(top: BorderSide(color: colors.border)),
      ),
      child: SizedBox(
        height: AppDims.timelineFooterHeight,
        child: Row(
          children: [
            SizedBox(
              width: trackNamesWidth + splitHandleWidth,
              child: DecoratedBox(
                decoration: BoxDecoration(
                  border: Border(
                    right: BorderSide(
                      color: colors.border.withValues(alpha: 0.75),
                    ),
                  ),
                ),
                child: const TimelineFooterPreviewDiagnostics(),
              ),
            ),
            Expanded(
              child: Row(
                children: [
                  Expanded(
                    child: LayoutBuilder(
                      builder: (context, constraints) {
                        return Row(
                          children: [
                            SizedBox(
                              width: 154,
                              child: TimelineFooterScaleControl(
                                horizontalScrollController:
                                    horizontalScrollController,
                                viewportWidth: constraints.maxWidth,
                              ),
                            ),
                            Expanded(
                              child: Padding(
                                padding: const EdgeInsets.fromLTRB(8, 0, 8, 0),
                                child: TimelineFooterScrollbar(
                                  horizontalScrollController:
                                      horizontalScrollController,
                                  viewportWidth: constraints.maxWidth,
                                ),
                              ),
                            ),
                          ],
                        );
                      },
                    ),
                  ),
                  if (trailingInsetWidth > 0)
                    SizedBox(
                      width: trailingInsetWidth,
                      child: DecoratedBox(
                        decoration: BoxDecoration(
                          border: Border(
                            left: BorderSide(
                              color: colors.border.withValues(alpha: 0.75),
                            ),
                          ),
                        ),
                      ),
                    ),
                ],
              ),
            ),
          ],
        ),
      ),
    );
  }
}

class TimelineFooterPreviewDiagnostics extends ConsumerWidget {
  const TimelineFooterPreviewDiagnostics({super.key});

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final diagnostics = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => (
          state.lastPresentedFrame,
          state.previewRenderTimeUs,
          state.previewReadbackTimeUs,
          state.previewBackPressureReason,
        ),
      ),
    );
    final colors = ColorScheme.of(context);
    final reason = switch (diagnostics.$4) {
      PreviewBackPressureReason.idle => null,
      PreviewBackPressureReason.renderBusy => 'render',
    };
    final segments = [
      'Frame ${diagnostics.$1}',
      'Render ${_formatUs(diagnostics.$2)}',
      'Read ${_formatUs(diagnostics.$3)}',
      ?reason,
    ];
    return Padding(
      key: const ValueKey('timeline-preview-diagnostics'),
      padding: const EdgeInsets.symmetric(horizontal: 8),
      child: Align(
        alignment: Alignment.centerLeft,
        child: widgets.Text(
          segments.join('  '),
          maxLines: 1,
          overflow: widgets.TextOverflow.ellipsis,
          style: widgets.TextStyle(
            color: colors.mutedForeground.withValues(alpha: 0.86),
            fontSize: 11,
            height: 1,
          ),
        ),
      ),
    );
  }
}

String _formatUs(int microseconds) {
  if (microseconds <= 0) {
    return '0.0ms';
  }
  return '${(microseconds / 1000.0).toStringAsFixed(1)}ms';
}

class TimelineFooterScaleControl extends ConsumerStatefulWidget {
  const TimelineFooterScaleControl({
    required this.horizontalScrollController,
    required this.viewportWidth,
    super.key,
  });

  final widgets.ScrollController horizontalScrollController;
  final double viewportWidth;

  @override
  ConsumerState<TimelineFooterScaleControl> createState() =>
      _TimelineFooterScaleControlState();
}

class _TimelineFooterScaleControlState
    extends ConsumerState<TimelineFooterScaleControl> {
  TimelineVisibleFrameRange? _dragBaseRange;
  double? _dragBasePixelsPerFrame;
  bool _dragAnchoredLeft = false;

  @override
  Widget build(BuildContext context) {
    final timeline = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => (state.durationFrames, state.pixelsPerFrame, state.viewMode),
      ),
    );
    final leadingInset = timelineLeadingInsetForViewMode(timeline.$3);
    final minPixelsPerFrame = timelineMinPixelsPerFrameForViewport(
      durationFrames: timeline.$1,
      viewportWidth: widget.viewportWidth,
      leadingInset: leadingInset,
    );
    final colors = ColorScheme.of(context);
    return Padding(
      padding: const EdgeInsets.only(left: 7),
      child: Row(
        children: [
          CustomPaint(
            size: const Size(20, 14),
            painter: _TimelineMountainPainter(
              color: colors.mutedForeground.withValues(alpha: 0.78),
              tall: false,
            ),
          ),
          Expanded(
            child: SizedBox(
              key: const ValueKey('timeline-footer-scale-slider'),
              height: AppDims.timelineFooterHeight,
              child: TimelineFooterScaleSlider(
                value: timeline.$2,
                minValue: minPixelsPerFrame,
                onChangeStart: () => _startScaleDrag(
                  durationFrames: timeline.$1,
                  pixelsPerFrame: timeline.$2,
                  leadingInset: leadingInset,
                ),
                onChanged: (next) => _setTimelineScale(
                  durationFrames: timeline.$1,
                  pixelsPerFrame: timeline.$2,
                  leadingInset: leadingInset,
                  nextPixelsPerFrame: next,
                ),
                onChangeEnd: _endScaleDrag,
              ),
            ),
          ),
          CustomPaint(
            size: const Size(24, 14),
            painter: _TimelineMountainPainter(
              color: colors.mutedForeground.withValues(alpha: 0.88),
              tall: true,
            ),
          ),
        ],
      ),
    );
  }

  void _startScaleDrag({
    required int durationFrames,
    required double pixelsPerFrame,
    required double leadingInset,
  }) {
    _dragBasePixelsPerFrame = pixelsPerFrame;
    _dragBaseRange = _visibleRange(
      durationFrames: durationFrames,
      pixelsPerFrame: pixelsPerFrame,
      leadingInset: leadingInset,
    );
    _dragAnchoredLeft = (_dragBaseRange?.startFrame ?? 0) <= 0.0001;
  }

  void _setTimelineScale({
    required int durationFrames,
    required double pixelsPerFrame,
    required double leadingInset,
    required double nextPixelsPerFrame,
  }) {
    final minPixelsPerFrame = timelineMinPixelsPerFrameForViewport(
      durationFrames: durationFrames,
      viewportWidth: widget.viewportWidth,
      leadingInset: leadingInset,
    );
    if (durationFrames <= 0 || widget.viewportWidth <= 0) {
      ref
          .read(timelinePanelControllerProvider.notifier)
          .setPixelsPerFrame(
            nextPixelsPerFrame,
            minPixelsPerFrame: minPixelsPerFrame,
          );
      return;
    }
    final baseRange =
        _dragBaseRange ??
        _visibleRange(
          durationFrames: durationFrames,
          pixelsPerFrame: pixelsPerFrame,
          leadingInset: leadingInset,
        );
    final basePixelsPerFrame = _dragBasePixelsPerFrame ?? pixelsPerFrame;
    final targetSpan =
        baseRange.frameSpan * basePixelsPerFrame / nextPixelsPerFrame;
    var nextRange = timelineScaleVisibleRange(
      durationFrames: durationFrames,
      currentRange: baseRange,
      targetFrameSpan: targetSpan,
      anchorLeft: _dragAnchoredLeft,
    );
    if (nextRange.startFrame <= 0.0001) {
      _dragAnchoredLeft = true;
    }

    ref
        .read(timelinePanelControllerProvider.notifier)
        .setPixelsPerFrame(
          nextPixelsPerFrame,
          minPixelsPerFrame: minPixelsPerFrame,
        );
    _jumpScrollToRangeStart(
      durationFrames: durationFrames,
      pixelsPerFrame: nextPixelsPerFrame,
      leadingInset: leadingInset,
      startFrame: nextRange.startFrame,
    );
  }

  TimelineVisibleFrameRange _visibleRange({
    required int durationFrames,
    required double pixelsPerFrame,
    required double leadingInset,
  }) {
    final scrollOffset = timelineScrollControllerOffset(
      widget.horizontalScrollController,
    );
    return timelineVisibleFrameRange(
      durationFrames: durationFrames,
      pixelsPerFrame: pixelsPerFrame,
      viewportWidth: widget.viewportWidth,
      horizontalScrollOffset: scrollOffset,
      leadingInset: leadingInset,
    );
  }

  void _jumpScrollToRangeStart({
    required int durationFrames,
    required double pixelsPerFrame,
    required double leadingInset,
    required double startFrame,
  }) {
    if (!widget.horizontalScrollController.hasClients) {
      return;
    }
    final offset = timelineScrollOffsetForStartFrame(
      durationFrames: durationFrames,
      pixelsPerFrame: pixelsPerFrame,
      viewportWidth: widget.viewportWidth,
      startFrame: startFrame,
      leadingInset: leadingInset,
    );
    timelineJumpScrollControllerTo(widget.horizontalScrollController, offset);
  }

  void _endScaleDrag() {
    _dragBaseRange = null;
    _dragBasePixelsPerFrame = null;
    _dragAnchoredLeft = false;
  }
}

class TimelineFooterScaleSlider extends StatelessWidget {
  const TimelineFooterScaleSlider({
    required this.value,
    required this.minValue,
    required this.onChangeStart,
    required this.onChanged,
    required this.onChangeEnd,
    super.key,
  });

  final double value;
  final double minValue;
  final VoidCallback onChangeStart;
  final ValueChanged<double> onChanged;
  final VoidCallback onChangeEnd;

  @override
  Widget build(BuildContext context) {
    const thumbSize = 8.0;
    final colors = ColorScheme.of(context);
    final min = minValue.clamp(
      TimelinePanelState.absoluteMinPixelsPerFrame,
      TimelinePanelState.maxPixelsPerFrame,
    );
    final normalized =
        (value - min) / (TimelinePanelState.maxPixelsPerFrame - min);
    return LayoutBuilder(
      builder: (context, constraints) {
        final usableWidth = (constraints.maxWidth - thumbSize).clamp(
          1.0,
          double.infinity,
        );

        void setFromX(double x) {
          final t = ((x - thumbSize / 2) / usableWidth).clamp(0.0, 1.0);
          onChanged(min + t * (TimelinePanelState.maxPixelsPerFrame - min));
        }

        return GestureDetector(
          behavior: HitTestBehavior.opaque,
          onTapDown: (details) {
            onChangeStart();
            setFromX(details.localPosition.dx);
            onChangeEnd();
          },
          onHorizontalDragStart: (_) => onChangeStart(),
          onHorizontalDragUpdate: (details) =>
              setFromX(details.localPosition.dx),
          onHorizontalDragEnd: (_) => onChangeEnd(),
          onHorizontalDragCancel: onChangeEnd,
          child: MouseRegion(
            cursor: SystemMouseCursors.click,
            child: Stack(
              alignment: Alignment.centerLeft,
              children: [
                Positioned(
                  left: thumbSize / 2,
                  right: thumbSize / 2,
                  child: Container(
                    height: 3,
                    decoration: BoxDecoration(
                      color: colors.editorSliderTrack,
                      borderRadius: BorderRadius.circular(AppDims.radiusSm),
                    ),
                  ),
                ),
                Positioned(
                  left: normalized.clamp(0.0, 1.0) * usableWidth,
                  child: SizedBox.square(
                    key: const ValueKey('timeline-footer-scale-thumb'),
                    dimension: thumbSize,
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

class TimelineFooterScrollbar extends ConsumerWidget {
  const TimelineFooterScrollbar({
    required this.horizontalScrollController,
    required this.viewportWidth,
    super.key,
  });

  final widgets.ScrollController horizontalScrollController;
  final double viewportWidth;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final timeline = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => (state.durationFrames, state.pixelsPerFrame, state.viewMode),
      ),
    );
    final leadingInset = timelineLeadingInsetForViewMode(timeline.$3);
    return widgets.AnimatedBuilder(
      animation: horizontalScrollController,
      builder: (context, _) {
        final scrollOffset = timelineScrollControllerOffset(
          horizontalScrollController,
        );
        final contentWidth = timelineContentWidth(
          durationFrames: timeline.$1,
          pixelsPerFrame: timeline.$2,
          leadingInset: leadingInset,
        );
        return _TimelineFooterScrollbarSurface(
          contentWidth: contentWidth,
          viewportWidth: viewportWidth,
          scrollOffset: scrollOffset,
          onScrollOffset: (offset) =>
              _jumpTimelineScroll(horizontalScrollController, offset),
        );
      },
    );
  }
}

class _TimelineFooterScrollbarSurface extends StatefulWidget {
  const _TimelineFooterScrollbarSurface({
    required this.contentWidth,
    required this.viewportWidth,
    required this.scrollOffset,
    required this.onScrollOffset,
  });

  final double contentWidth;
  final double viewportWidth;
  final double scrollOffset;
  final ValueChanged<double> onScrollOffset;

  @override
  State<_TimelineFooterScrollbarSurface> createState() =>
      _TimelineFooterScrollbarSurfaceState();
}

class _TimelineFooterScrollbarSurfaceState
    extends State<_TimelineFooterScrollbarSurface> {
  double? _dragStartScrollOffset;
  double _dragDeltaX = 0;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return LayoutBuilder(
      builder: (context, constraints) {
        final geometry = timelineScrollbarGeometry(
          contentWidth: widget.contentWidth,
          viewportWidth: widget.viewportWidth,
          scrollOffset: widget.scrollOffset,
          trackWidth: constraints.maxWidth,
        );
        final maxScroll = (widget.contentWidth - widget.viewportWidth).clamp(
          0.0,
          double.infinity,
        );
        final travel = constraints.maxWidth - geometry.thumbWidth;
        return GestureDetector(
          key: const ValueKey('timeline-horizontal-scrollbar'),
          behavior: HitTestBehavior.opaque,
          onTapDown: (details) {
            if (travel <= 0 || maxScroll <= 0) {
              return;
            }
            final targetLeft =
                (details.localPosition.dx - geometry.thumbWidth / 2).clamp(
                  0.0,
                  travel,
                );
            widget.onScrollOffset(targetLeft / travel * maxScroll);
          },
          child: MouseRegion(
            cursor: SystemMouseCursors.click,
            child: Stack(
              alignment: Alignment.centerLeft,
              children: [
                Container(
                  height: 9,
                  decoration: BoxDecoration(
                    color: colors.scrollbarBg,
                    borderRadius: BorderRadius.circular(20),
                    border: Border.all(
                      color: colors.editorControlBorder.withValues(alpha: 0.7),
                    ),
                  ),
                ),
                Positioned(
                  left: geometry.thumbLeft,
                  width: geometry.thumbWidth,
                  height: 9,
                  child: GestureDetector(
                    key: const ValueKey('timeline-horizontal-scrollbar-thumb'),
                    behavior: HitTestBehavior.opaque,
                    onHorizontalDragStart: (_) {
                      _dragStartScrollOffset = widget.scrollOffset;
                      _dragDeltaX = 0;
                    },
                    onHorizontalDragUpdate: (details) {
                      if (travel <= 0 || maxScroll <= 0) {
                        return;
                      }
                      final startOffset =
                          _dragStartScrollOffset ?? widget.scrollOffset;
                      _dragDeltaX += details.delta.dx;
                      widget.onScrollOffset(
                        startOffset + _dragDeltaX / travel * maxScroll,
                      );
                    },
                    onHorizontalDragEnd: (_) => _clearScrollbarDrag(),
                    onHorizontalDragCancel: _clearScrollbarDrag,
                    child: DecoratedBox(
                      decoration: BoxDecoration(
                        color: colors.scrollbarThumb,
                        borderRadius: BorderRadius.circular(20),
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

  void _clearScrollbarDrag() {
    _dragStartScrollOffset = null;
    _dragDeltaX = 0;
  }
}

class _TimelineMountainPainter extends CustomPainter {
  const _TimelineMountainPainter({required this.color, required this.tall});

  final Color color;
  final bool tall;

  @override
  void paint(ui.Canvas canvas, ui.Size size) {
    final paint = ui.Paint()
      ..color = color
      ..style = ui.PaintingStyle.fill;
    final base = size.height - 2;
    final path = ui.Path()
      ..moveTo(1, base)
      ..lineTo(size.width * 0.36, tall ? 3 : 7)
      ..lineTo(size.width * 0.56, tall ? 8 : 9)
      ..lineTo(size.width * 0.74, tall ? 5 : 8)
      ..lineTo(size.width - 1, base)
      ..close();
    canvas.drawPath(path, paint);
  }

  @override
  bool shouldRepaint(covariant _TimelineMountainPainter oldDelegate) {
    return oldDelegate.color != color || oldDelegate.tall != tall;
  }
}

void _jumpTimelineScroll(
  widgets.ScrollController horizontalScrollController,
  double offset,
) {
  timelineJumpScrollControllerTo(horizontalScrollController, offset);
}
