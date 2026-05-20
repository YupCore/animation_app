import 'dart:async';

import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/domain/timeline_metrics.dart';
import 'package:animation_app/features/timeline/domain/timeline_zoom_geometry.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_time_axis.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_tracks_view.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_zoom_navigator.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter/gestures.dart';
import 'package:flutter/services.dart';
import 'package:flutter/widgets.dart' as widgets;
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' hide IconButton;

class TimelineScroller extends ConsumerWidget {
  const TimelineScroller({
    required this.verticalScrollController,
    required this.horizontalScrollController,
    super.key,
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
    final fpsNumerator = ref.watch(
      timelinePanelControllerProvider.select((state) => state.fpsNumerator),
    );
    final fpsDenominator = ref.watch(
      timelinePanelControllerProvider.select((state) => state.fpsDenominator),
    );
    final metrics = TimelineMetrics(
      durationFrames: durationFrames,
      pixelsPerFrame: pixelsPerFrame,
      fpsNumerator: fpsNumerator,
      fpsDenominator: fpsDenominator,
    );
    final contentWidth = timelineContentWidth(
      durationFrames: durationFrames,
      pixelsPerFrame: pixelsPerFrame,
    );
    final colors = ColorScheme.of(context);
    return LayoutBuilder(
      builder: (context, viewportConstraints) {
        final viewportWidth = viewportConstraints.maxWidth;
        _clampHorizontalScrollAfterLayout(
          horizontalScrollController,
          contentWidth,
          viewportWidth,
        );
        return widgets.Listener(
          onPointerSignal: (event) {
            if (event is PointerScrollEvent &&
                HardwareKeyboard.instance.isControlPressed) {
              final factor = event.scrollDelta.dy < 0 ? 1.12 : 1 / 1.12;
              _zoomTimelineAroundViewportCenter(
                ref: ref,
                horizontalScrollController: horizontalScrollController,
                durationFrames: durationFrames,
                viewportWidth: viewportWidth,
                currentPixelsPerFrame: pixelsPerFrame,
                nextPixelsPerFrame: pixelsPerFrame * factor,
              );
            }
          },
          child: Column(
            children: [
              SizedBox(
                height: AppDims.timelineNavigatorHeight,
                child: TimelineZoomNavigator(
                  horizontalScrollController: horizontalScrollController,
                  viewportWidth: viewportWidth,
                ),
              ),
              Expanded(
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
                              Positioned.fill(
                                child: TimelineGrid(metrics: metrics),
                              ),
                              TimelineScrubSurface(
                                child: Column(
                                  crossAxisAlignment:
                                      CrossAxisAlignment.stretch,
                                  children: [
                                    SizedBox(
                                      height: AppDims.timelineTimecodeHeight,
                                      child: TimelineRuler(metrics: metrics),
                                    ),
                                    ColoredBox(
                                      color: colors.tracksHeader,
                                      child: SizedBox(
                                        height:
                                            AppDims.timelineTrackHeaderHeight,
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
                                      child: TimelineTrackViewport(
                                        controller: verticalScrollController,
                                      ),
                                    ),
                                  ],
                                ),
                              ),
                              const Positioned.fill(child: TimelinePlayhead()),
                            ],
                          ),
                        );
                      },
                    ),
                  ),
                ),
              ),
            ],
          ),
        );
      },
    );
  }
}

void _clampHorizontalScrollAfterLayout(
  widgets.ScrollController horizontalScrollController,
  double contentWidth,
  double viewportWidth,
) {
  if (viewportWidth <= 0) {
    return;
  }
  widgets.WidgetsBinding.instance.addPostFrameCallback((_) {
    if (!horizontalScrollController.hasClients) {
      return;
    }
    final maxScroll = (contentWidth - viewportWidth).clamp(
      0.0,
      double.infinity,
    );
    final offset = horizontalScrollController.offset;
    if (offset > maxScroll) {
      horizontalScrollController.jumpTo(maxScroll);
    }
  });
}

void _zoomTimelineAroundViewportCenter({
  required WidgetRef ref,
  required widgets.ScrollController horizontalScrollController,
  required int durationFrames,
  required double viewportWidth,
  required double currentPixelsPerFrame,
  required double nextPixelsPerFrame,
}) {
  if (durationFrames <= 0 || viewportWidth <= 0) {
    ref
        .read(timelinePanelControllerProvider.notifier)
        .setPixelsPerFrame(nextPixelsPerFrame);
    return;
  }
  final minPixelsPerFrame = timelineMinPixelsPerFrameForViewport(
    durationFrames: durationFrames,
    viewportWidth: viewportWidth,
  );
  final scrollOffset = horizontalScrollController.hasClients
      ? horizontalScrollController.offset
      : 0.0;
  final range = timelineVisibleFrameRange(
    durationFrames: durationFrames,
    pixelsPerFrame: currentPixelsPerFrame,
    viewportWidth: viewportWidth,
    horizontalScrollOffset: scrollOffset,
  );
  ref
      .read(timelinePanelControllerProvider.notifier)
      .setPixelsPerFrame(
        nextPixelsPerFrame,
        minPixelsPerFrame: minPixelsPerFrame,
      );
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

class TimelineScrubSurface extends ConsumerStatefulWidget {
  const TimelineScrubSurface({required this.child, super.key});

  final widgets.Widget child;

  @override
  ConsumerState<TimelineScrubSurface> createState() =>
      TimelineScrubSurfaceState();
}

class TimelineScrubSurfaceState extends ConsumerState<TimelineScrubSurface> {
  int? _activePointer;
  int? _lastSentFrame;

  @override
  Widget build(BuildContext context) {
    return MouseRegion(
      cursor: SystemMouseCursors.precise,
      child: widgets.Listener(
        key: const ValueKey('timeline-scrub-surface'),
        behavior: HitTestBehavior.translucent,
        onPointerDown: (event) {
          _activePointer = event.pointer;
          _setFrameFromGlobalPosition(event.position);
        },
        onPointerMove: (event) {
          if (event.pointer != _activePointer) {
            return;
          }
          _setFrameFromGlobalPosition(event.position);
        },
        onPointerUp: _endScrub,
        onPointerCancel: _endScrub,
        child: widget.child,
      ),
    );
  }

  void _setFrameFromGlobalPosition(Offset globalPosition) {
    final box = context.findRenderObject() as RenderBox?;
    if (box == null) {
      return;
    }
    _setFrameFromLocalX(box.globalToLocal(globalPosition).dx);
  }

  void _setFrameFromLocalX(double localX) {
    final state = ref.read(timelinePanelControllerProvider);
    final frame =
        ((localX - AppDims.timelineFrameStartGutter) / state.pixelsPerFrame)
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

  void _endScrub(PointerEvent event) {
    if (event.pointer != _activePointer) {
      return;
    }
    _activePointer = null;
    _lastSentFrame = null;
  }
}

class TimelinePlayhead extends ConsumerWidget {
  const TimelinePlayhead({this.topOffset = 0, super.key});

  final double topOffset;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final activeFrame = ref.watch(
      timelinePanelControllerProvider.select((state) => state.activeFrame),
    );
    final pixelsPerFrame = ref.watch(
      timelinePanelControllerProvider.select((state) => state.pixelsPerFrame),
    );
    final colors = ColorScheme.of(context);
    final left =
        AppDims.timelineFrameStartGutter + activeFrame * pixelsPerFrame;
    return ClipRect(
      child: IgnorePointer(
        child: Stack(
          children: [
            Positioned(
              left: left,
              top: topOffset,
              bottom: 0,
              width: 2,
              child: ColoredBox(color: colors.primary),
            ),
            Positioned(
              left: left - 5,
              top: topOffset,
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
