import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/domain/timeline_metrics.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_virtualization.dart';
import 'package:animation_app/features/timeline/domain/timeline_zoom_geometry.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_graph_editor.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_graph_viewport_controller.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_time_axis.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_tracks_view.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_zoom_navigator.dart';
import 'package:animation_app/features/timeline/presentation/timeline_scroll_controller_utils.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter/gestures.dart';
import 'package:flutter/widgets.dart' as widgets;
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' hide IconButton;

class TimelineScroller extends ConsumerWidget {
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
    final viewMode = ref.watch(
      timelinePanelControllerProvider.select((state) => state.viewMode),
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
          ref,
          horizontalScrollController,
          viewportWidth,
        );
        return Column(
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
                child: Listener(
                  behavior: HitTestBehavior.translucent,
                  onPointerSignal: onPointerSignal,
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
                              Column(
                                crossAxisAlignment: CrossAxisAlignment.stretch,
                                children: [
                                  SizedBox(
                                    height: AppDims.timelineTimecodeHeight,
                                    child: TimelineScrubSurface(
                                      child: TimelineRuler(metrics: metrics),
                                    ),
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
                                    child:
                                        viewMode == TimelineViewMode.graphEditor
                                        ? TimelineGraphViewport(
                                            contentWidth: contentWidth,
                                            controller: graphViewportController,
                                          )
                                        : AnimatedBuilder(
                                            animation:
                                                horizontalScrollController,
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
                                                          horizontalScrollController,
                                                        ),
                                                  );
                                              return TimelineTrackViewport(
                                                controller:
                                                    verticalScrollController,
                                                searchQuery: searchQuery,
                                                visibleFrameWindow: frameWindow,
                                              );
                                            },
                                          ),
                                  ),
                                ],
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
            ),
          ],
        );
      },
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
    final contentWidth = timelineContentWidth(
      durationFrames: timeline.durationFrames,
      pixelsPerFrame: timeline.pixelsPerFrame,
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
        ((localX - AppDims.timelineFrameStartGutter) / state.pixelsPerFrame)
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
