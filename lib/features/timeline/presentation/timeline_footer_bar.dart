import 'dart:ui' as ui;

import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_zoom_geometry.dart';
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
    super.key,
  });

  final double trackNamesWidth;
  final double splitHandleWidth;
  final widgets.ScrollController horizontalScrollController;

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
              ),
            ),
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
          ],
        ),
      ),
    );
  }
}

class TimelineFooterScaleControl extends ConsumerWidget {
  const TimelineFooterScaleControl({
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
        (state) => (state.durationFrames, state.pixelsPerFrame),
      ),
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
                onChanged: (next) {
                  _setTimelineScaleAroundCenter(
                    ref: ref,
                    horizontalScrollController: horizontalScrollController,
                    durationFrames: timeline.$1,
                    viewportWidth: viewportWidth,
                    pixelsPerFrame: timeline.$2,
                    nextPixelsPerFrame: next,
                  );
                },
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
}

class TimelineFooterScaleSlider extends StatelessWidget {
  const TimelineFooterScaleSlider({
    required this.value,
    required this.onChanged,
    super.key,
  });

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
                  height: 3,
                  decoration: BoxDecoration(
                    color: colors.editorSliderTrack,
                    borderRadius: BorderRadius.circular(AppDims.radiusSm),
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
        (state) => (state.durationFrames, state.pixelsPerFrame),
      ),
    );
    return widgets.AnimatedBuilder(
      animation: horizontalScrollController,
      builder: (context, _) {
        final scrollOffset = horizontalScrollController.hasClients
            ? horizontalScrollController.offset
            : 0.0;
        final contentWidth = timelineContentWidth(
          durationFrames: timeline.$1,
          pixelsPerFrame: timeline.$2,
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

class _TimelineFooterScrollbarSurface extends StatelessWidget {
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
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return LayoutBuilder(
      builder: (context, constraints) {
        final geometry = timelineScrollbarGeometry(
          contentWidth: contentWidth,
          viewportWidth: viewportWidth,
          scrollOffset: scrollOffset,
          trackWidth: constraints.maxWidth,
        );
        final maxScroll = (contentWidth - viewportWidth).clamp(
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
            onScrollOffset(targetLeft / travel * maxScroll);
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
                    onHorizontalDragUpdate: (details) {
                      if (travel <= 0 || maxScroll <= 0) {
                        return;
                      }
                      final delta = details.delta.dx / travel * maxScroll;
                      onScrollOffset(scrollOffset + delta);
                    },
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

void _setTimelineScaleAroundCenter({
  required WidgetRef ref,
  required widgets.ScrollController horizontalScrollController,
  required int durationFrames,
  required double viewportWidth,
  required double pixelsPerFrame,
  required double nextPixelsPerFrame,
}) {
  final scrollOffset = horizontalScrollController.hasClients
      ? horizontalScrollController.offset
      : 0.0;
  final range = timelineVisibleFrameRange(
    durationFrames: durationFrames,
    pixelsPerFrame: pixelsPerFrame,
    viewportWidth: viewportWidth,
    horizontalScrollOffset: scrollOffset,
  );
  ref
      .read(timelinePanelControllerProvider.notifier)
      .setPixelsPerFrame(nextPixelsPerFrame);
  widgets.WidgetsBinding.instance.addPostFrameCallback((_) {
    if (!horizontalScrollController.hasClients) {
      return;
    }
    final offset = timelineScrollOffsetForCenteredFrame(
      durationFrames: durationFrames,
      pixelsPerFrame: nextPixelsPerFrame,
      viewportWidth: viewportWidth,
      centerFrame: range.centerFrame,
    );
    horizontalScrollController.jumpTo(offset);
  });
}

void _jumpTimelineScroll(
  widgets.ScrollController horizontalScrollController,
  double offset,
) {
  if (!horizontalScrollController.hasClients) {
    return;
  }
  final position = horizontalScrollController.position;
  horizontalScrollController.jumpTo(
    offset.clamp(position.minScrollExtent, position.maxScrollExtent).toDouble(),
  );
}
