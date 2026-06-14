import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/domain/timeline_metrics.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_virtualization.dart';
import 'package:animation_app/features/timeline/domain/timeline_zoom_geometry.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_graph_editor.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_graph_viewport_controller.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_graph_y_axis_ruler.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_time_axis.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_tracks_view.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_zoom_navigator.dart';
import 'package:animation_app/features/timeline/presentation/timeline_scroll_controller_utils.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter/gestures.dart';
import 'package:flutter/services.dart';
import 'package:flutter/widgets.dart' as widgets;
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' hide IconButton;

class TimelineScroller extends ConsumerStatefulWidget {
  const TimelineScroller({
    required this.verticalScrollController,
    required this.horizontalScrollController,
    required this.searchQuery,
    required this.graphViewportController,
    this.onPointerSignal,
    super.key,
  });

  final widgets.ScrollController verticalScrollController;
  final widgets.ScrollController horizontalScrollController;
  final String searchQuery;
  final TimelineGraphViewportController graphViewportController;
  final void Function(PointerSignalEvent event)? onPointerSignal;

  @override
  ConsumerState<TimelineScroller> createState() => _TimelineScrollerState();
}

class _TimelineScrollerState extends ConsumerState<TimelineScroller> {
  // Owned by the scroller so the Y axis ruler and the graph viewport share
  // one stable notifier. The viewport writes its resolved range into this
  // sink; the ruler listens to it.
  final ValueNotifier<TimelineGraphValueRange> _yRangeNotifier =
      ValueNotifier<TimelineGraphValueRange>(
        const TimelineGraphValueRange(min: -1, max: 1),
      );

  @override
  void dispose() {
    _yRangeNotifier.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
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
    final viewMode = ref.watch(
      timelinePanelControllerProvider.select((state) => state.viewMode),
    );
    final leadingInset = timelineLeadingInsetForViewMode(viewMode);
    final frameContentWidth = timelineContentWidth(
      durationFrames: durationFrames,
      pixelsPerFrame: pixelsPerFrame,
    );
    final contentWidth = timelineContentWidth(
      durationFrames: durationFrames,
      pixelsPerFrame: pixelsPerFrame,
      leadingInset: leadingInset,
    );
    return LayoutBuilder(
      builder: (context, viewportConstraints) {
        final viewportWidth = viewportConstraints.maxWidth;
        _clampHorizontalScrollAfterLayout(
          ref,
          widget.horizontalScrollController,
          viewportWidth,
        );
        return Column(
          children: [
            SizedBox(
              height: AppDims.timelineNavigatorHeight,
              child: TimelineZoomNavigator(
                horizontalScrollController: widget.horizontalScrollController,
                viewportWidth: viewportWidth,
              ),
            ),
            Expanded(
              child: SingleChildScrollView(
                key: const ValueKey('timeline-horizontal-scroll'),
                controller: widget.horizontalScrollController,
                scrollDirection: Axis.horizontal,
                child: Listener(
                  behavior: HitTestBehavior.translucent,
                  onPointerSignal: _handlePointerSignal,
                  child: SizedBox(
                    width: contentWidth,
                    child: LayoutBuilder(
                      builder: (context, constraints) {
                        return SizedBox(
                          height: constraints.maxHeight,
                          child: Stack(
                            children: [
                              Positioned.fill(
                                child: TimelineGrid(
                                  metrics: metrics,
                                  leadingInset: leadingInset,
                                ),
                              ),
                              Column(
                                crossAxisAlignment: CrossAxisAlignment.stretch,
                                children: [
                                  SizedBox(
                                    height: AppDims.timelineTimecodeHeight,
                                    child: TimelineScrubSurface(
                                      leadingInset: leadingInset,
                                      child: TimelineRuler(
                                        metrics: metrics,
                                        leadingInset: leadingInset,
                                      ),
                                    ),
                                  ),
                                  Expanded(
                                    child:
                                        viewMode == TimelineViewMode.graphEditor
                                        ? Row(
                                            crossAxisAlignment:
                                                CrossAxisAlignment.stretch,
                                            children: [
                                              TimelineGraphYAxisRuler(
                                                yRangeListenable:
                                                    _yRangeNotifier,
                                              ),
                                              Expanded(
                                                child: TimelineGraphViewport(
                                                  contentWidth:
                                                      frameContentWidth,
                                                  controller: widget
                                                      .graphViewportController,
                                                  onPointerSignal:
                                                      _handlePointerSignal,
                                                  yRangeNotifier:
                                                      _yRangeNotifier,
                                                ),
                                              ),
                                            ],
                                          )
                                        : AnimatedBuilder(
                                            animation: widget
                                                .horizontalScrollController,
                                            builder: (context, _) {
                                              final frameWindow =
                                                  timelineVisibleFrameWindow(
                                                    durationFrames:
                                                        durationFrames,
                                                    pixelsPerFrame:
                                                        pixelsPerFrame,
                                                    viewportWidth:
                                                        viewportWidth,
                                                    horizontalScrollOffset:
                                                        timelineScrollControllerOffset(
                                                          widget
                                                              .horizontalScrollController,
                                                        ),
                                                  );
                                              return TimelineTrackViewport(
                                                controller: widget
                                                    .verticalScrollController,
                                                searchQuery: widget.searchQuery,
                                                visibleFrameWindow: frameWindow,
                                              );
                                            },
                                          ),
                                  ),
                                ],
                              ),
                              Positioned.fill(
                                child: TimelinePlayhead(
                                  leadingInset: leadingInset,
                                ),
                              ),
                            ],
                          ),
                        );
                      },
                    ),
                  ),
                ),
              ),
            ),
          ],
        );
      },
    );
  }

  void _handlePointerSignal(PointerSignalEvent event) {
    if (event is! PointerScrollEvent) {
      widget.onPointerSignal?.call(event);
      return;
    }
    if (_isHorizontalWheelIntent(event.scrollDelta)) {
      event.respond(allowPlatformDefault: false);
      _scrollHorizontally(event.scrollDelta);
      return;
    }
    widget.onPointerSignal?.call(event);
  }

  bool _isHorizontalWheelIntent(Offset scrollDelta) {
    return HardwareKeyboard.instance.isShiftPressed ||
        scrollDelta.dx.abs() > scrollDelta.dy.abs();
  }

  void _scrollHorizontally(Offset scrollDelta) {
    final controller = widget.horizontalScrollController;
    if (!controller.hasClients) {
      return;
    }
    final position = controller.positions.first;
    final delta = scrollDelta.dx.abs() > scrollDelta.dy.abs()
        ? scrollDelta.dx
        : scrollDelta.dy;
    if (delta == 0) {
      return;
    }
    position.jumpTo(
      (position.pixels + delta)
          .clamp(position.minScrollExtent, position.maxScrollExtent)
          .toDouble(),
    );
  }
}

void _clampHorizontalScrollAfterLayout(
  WidgetRef ref,
  widgets.ScrollController horizontalScrollController,
  double viewportWidth,
) {
  if (viewportWidth <= 0) {
    return;
  }
  widgets.WidgetsBinding.instance.addPostFrameCallback((_) {
    if (!horizontalScrollController.hasClients) {
      return;
    }
    final timeline = ref.read(timelinePanelControllerProvider);
    final leadingInset = timelineLeadingInsetForViewMode(timeline.viewMode);
    final contentWidth = timelineContentWidth(
      durationFrames: timeline.durationFrames,
      pixelsPerFrame: timeline.pixelsPerFrame,
      leadingInset: leadingInset,
    );
    final maxScroll = (contentWidth - viewportWidth).clamp(
      0.0,
      double.infinity,
    );
    final offset = timelineScrollControllerOffset(horizontalScrollController);
    if (offset > maxScroll) {
      timelineJumpScrollControllerTo(horizontalScrollController, maxScroll);
    }
  });
}

class TimelineScrubSurface extends ConsumerStatefulWidget {
  const TimelineScrubSurface({
    required this.child,
    this.leadingInset = 0,
    super.key,
  });

  final widgets.Widget child;
  final double leadingInset;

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
          ref.read(timelinePanelControllerProvider.notifier).beginScrub();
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
        ((localX - widget.leadingInset - AppDims.timelineFrameStartGutter) /
                state.pixelsPerFrame)
            .floor()
            .clamp(0, state.durationFrames - 1)
            .toInt();
    if (_lastSentFrame == frame) {
      return;
    }
    _lastSentFrame = frame;
    ref.read(timelinePanelControllerProvider.notifier).scrubToFrame(frame);
  }

  void _endScrub(PointerEvent event) {
    if (event.pointer != _activePointer) {
      return;
    }
    _activePointer = null;
    _lastSentFrame = null;
    ref.read(timelinePanelControllerProvider.notifier).endScrub();
  }
}

class TimelinePlayhead extends ConsumerWidget {
  const TimelinePlayhead({
    this.topOffset = 0,
    this.leadingInset = 0,
    super.key,
  });

  final double topOffset;
  final double leadingInset;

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
        leadingInset +
        AppDims.timelineFrameStartGutter +
        activeFrame * pixelsPerFrame;
    return ClipRect(
      child: IgnorePointer(
        child: Stack(
          children: [
            Positioned(
              key: const ValueKey('timeline-playhead-line'),
              left: left,
              top: topOffset,
              bottom: 0,
              width: 2,
              child: ColoredBox(color: colors.primary),
            ),
            Positioned(
              key: const ValueKey('timeline-playhead-head'),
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
