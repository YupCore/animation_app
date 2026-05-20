import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_zoom_geometry.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:flutter/widgets.dart' as widgets;
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' hide IconButton;

class TimelineZoomNavigator extends ConsumerWidget {
  const TimelineZoomNavigator({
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
        return _TimelineZoomNavigatorSurface(
          durationFrames: timeline.$1,
          pixelsPerFrame: timeline.$2,
          viewportWidth: viewportWidth,
          scrollOffset: scrollOffset,
          onShowRange: (startFrame, endFrame) {
            _showTimelineRange(
              ref: ref,
              horizontalScrollController: horizontalScrollController,
              durationFrames: timeline.$1,
              viewportWidth: viewportWidth,
              startFrame: startFrame,
              endFrame: endFrame,
            );
          },
          onPanRange: (startFrame) {
            _jumpTimelineScrollToStartFrame(
              horizontalScrollController: horizontalScrollController,
              durationFrames: timeline.$1,
              pixelsPerFrame: timeline.$2,
              viewportWidth: viewportWidth,
              startFrame: startFrame,
            );
          },
        );
      },
    );
  }
}

class _TimelineZoomNavigatorSurface extends StatelessWidget {
  const _TimelineZoomNavigatorSurface({
    required this.durationFrames,
    required this.pixelsPerFrame,
    required this.viewportWidth,
    required this.scrollOffset,
    required this.onShowRange,
    required this.onPanRange,
  });

  final int durationFrames;
  final double pixelsPerFrame;
  final double viewportWidth;
  final double scrollOffset;
  final void Function(double startFrame, double endFrame) onShowRange;
  final ValueChanged<double> onPanRange;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return LayoutBuilder(
      builder: (context, constraints) {
        final width = constraints.maxWidth;
        final range = timelineVisibleFrameRange(
          durationFrames: durationFrames,
          pixelsPerFrame: pixelsPerFrame,
          viewportWidth: viewportWidth,
          horizontalScrollOffset: scrollOffset,
        );
        final totalFrames = durationFrames <= 0
            ? 1.0
            : durationFrames.toDouble();
        final left = (range.startFrame / totalFrames * width).clamp(0.0, width);
        final right = (range.endFrame / totalFrames * width).clamp(left, width);
        final rangeWidth = (right - left).clamp(0.0, width);
        final minSpan = (viewportWidth / TimelinePanelState.maxPixelsPerFrame)
            .clamp(1.0, totalFrames);

        double frameDelta(double deltaX) => deltaX / width * totalFrames;

        return MouseRegion(
          cursor: SystemMouseCursors.click,
          child: DecoratedBox(
            key: const ValueKey('timeline-zoom-navigator'),
            decoration: BoxDecoration(
              color: colors.trackNames.withValues(alpha: 0.70),
              border: Border(bottom: BorderSide(color: colors.border)),
            ),
            child: Padding(
              padding: const EdgeInsets.fromLTRB(0, 4, 0, 3),
              child: Stack(
                children: [
                  Positioned.fill(
                    child: Align(
                      alignment: Alignment.center,
                      child: Container(
                        height: 9,
                        decoration: BoxDecoration(
                          color: colors.background.withValues(alpha: 0.58),
                          border: Border.all(color: colors.editorControlBorder),
                          borderRadius: BorderRadius.circular(2),
                        ),
                      ),
                    ),
                  ),
                  Positioned(
                    left: left,
                    width: rangeWidth,
                    top: 2,
                    bottom: 2,
                    child: GestureDetector(
                      key: const ValueKey('timeline-zoom-navigator-range'),
                      behavior: HitTestBehavior.opaque,
                      onHorizontalDragUpdate: (details) {
                        final nextStart =
                            (range.startFrame + frameDelta(details.delta.dx))
                                .clamp(0.0, totalFrames - range.frameSpan);
                        onPanRange(nextStart);
                      },
                      child: DecoratedBox(
                        decoration: BoxDecoration(
                          color: colors.primary.withValues(alpha: 0.24),
                          border: Border.all(
                            color: colors.primary.withValues(alpha: 0.76),
                          ),
                          borderRadius: BorderRadius.circular(2),
                        ),
                      ),
                    ),
                  ),
                  Positioned(
                    left: (left - 4).clamp(0.0, width - 7),
                    top: 0,
                    bottom: 0,
                    width: 8,
                    child: _TimelineNavigatorHandle(
                      key: const ValueKey('timeline-zoom-navigator-left'),
                      cursor: SystemMouseCursors.resizeLeftRight,
                      onDragUpdate: (details) {
                        final nextStart =
                            (range.startFrame + frameDelta(details.delta.dx))
                                .clamp(0.0, range.endFrame - minSpan);
                        onShowRange(nextStart, range.endFrame);
                      },
                    ),
                  ),
                  Positioned(
                    left: (right - 4).clamp(0.0, width - 7),
                    top: 0,
                    bottom: 0,
                    width: 8,
                    child: _TimelineNavigatorHandle(
                      key: const ValueKey('timeline-zoom-navigator-right'),
                      cursor: SystemMouseCursors.resizeLeftRight,
                      onDragUpdate: (details) {
                        final nextEnd =
                            (range.endFrame + frameDelta(details.delta.dx))
                                .clamp(range.startFrame + minSpan, totalFrames);
                        onShowRange(range.startFrame, nextEnd);
                      },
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

class _TimelineNavigatorHandle extends StatelessWidget {
  const _TimelineNavigatorHandle({
    required this.cursor,
    required this.onDragUpdate,
    super.key,
  });

  final MouseCursor cursor;
  final GestureDragUpdateCallback onDragUpdate;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return MouseRegion(
      cursor: cursor,
      child: GestureDetector(
        behavior: HitTestBehavior.opaque,
        onHorizontalDragUpdate: onDragUpdate,
        child: Center(
          child: SizedBox(
            width: 5,
            height: 13,
            child: DecoratedBox(
              decoration: BoxDecoration(
                color: colors.primary,
                borderRadius: BorderRadius.circular(2),
              ),
            ),
          ),
        ),
      ),
    );
  }
}

void _showTimelineRange({
  required WidgetRef ref,
  required widgets.ScrollController horizontalScrollController,
  required int durationFrames,
  required double viewportWidth,
  required double startFrame,
  required double endFrame,
}) {
  final pixelsPerFrame = timelinePixelsPerFrameForRange(
    durationFrames: durationFrames,
    visibleStartFrame: startFrame,
    visibleEndFrame: endFrame,
    viewportWidth: viewportWidth,
  );
  ref
      .read(timelinePanelControllerProvider.notifier)
      .setPixelsPerFrame(pixelsPerFrame);
  widgets.WidgetsBinding.instance.addPostFrameCallback((_) {
    _jumpTimelineScrollToStartFrame(
      horizontalScrollController: horizontalScrollController,
      durationFrames: durationFrames,
      pixelsPerFrame: pixelsPerFrame,
      viewportWidth: viewportWidth,
      startFrame: startFrame,
    );
  });
}

void _jumpTimelineScrollToStartFrame({
  required widgets.ScrollController horizontalScrollController,
  required int durationFrames,
  required double pixelsPerFrame,
  required double viewportWidth,
  required double startFrame,
}) {
  if (!horizontalScrollController.hasClients) {
    return;
  }
  final offset = timelineScrollOffsetForStartFrame(
    durationFrames: durationFrames,
    pixelsPerFrame: pixelsPerFrame,
    viewportWidth: viewportWidth,
    startFrame: startFrame,
  );
  horizontalScrollController.jumpTo(offset);
}
