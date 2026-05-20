import 'dart:async';

import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/domain/timeline_metrics.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_time_axis.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_tracks_view.dart';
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
    final metrics = TimelineMetrics(
      durationFrames: durationFrames,
      pixelsPerFrame: pixelsPerFrame,
    );
    final frameContentWidth = durationFrames * pixelsPerFrame;
    final contentWidth =
        AppDims.timelineFrameStartGutter +
        frameContentWidth.clamp(360.0, 24000.0);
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
                      Positioned.fill(child: TimelineGrid(metrics: metrics)),
                      const Positioned.fill(child: TimelineScrubSurface()),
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
                                ((local.dx - AppDims.timelineFrameStartGutter) /
                                        pixelsPerFrame)
                                    .floor(),
                                durationFrames,
                              );
                            },
                            child: Column(
                              crossAxisAlignment: CrossAxisAlignment.stretch,
                              children: [
                                SizedBox(
                                  height: AppDims.timelineTimecodeHeight,
                                  child: TimelineRuler(metrics: metrics),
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
                                  child: TimelineTrackViewport(
                                    controller: verticalScrollController,
                                  ),
                                ),
                              ],
                            ),
                          );
                        },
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
    );
  }
}

class TimelineScrubSurface extends ConsumerStatefulWidget {
  const TimelineScrubSurface({super.key});

  @override
  ConsumerState<TimelineScrubSurface> createState() =>
      TimelineScrubSurfaceState();
}

class TimelineScrubSurfaceState extends ConsumerState<TimelineScrubSurface> {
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
}

class TimelinePlayhead extends ConsumerWidget {
  const TimelinePlayhead({super.key});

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

void _setActiveFrame(WidgetRef ref, int frame, int durationFrames) {
  final boundedFrame = frame.clamp(0, durationFrames - 1).toInt();
  unawaited(
    ref
        .read(timelinePanelControllerProvider.notifier)
        .setActiveFrame(boundedFrame),
  );
}
