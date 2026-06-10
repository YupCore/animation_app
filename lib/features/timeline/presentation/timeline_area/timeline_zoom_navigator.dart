import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_zoom_geometry.dart';
import 'package:animation_app/features/timeline/presentation/timeline_scroll_controller_utils.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:flutter/widgets.dart' as widgets;
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' hide IconButton;

class TimelineZoomNavigator extends ConsumerStatefulWidget {
  const TimelineZoomNavigator({
    required this.horizontalScrollController,
    required this.viewportWidth,
    super.key,
  });

  final widgets.ScrollController horizontalScrollController;
  final double viewportWidth;

  @override
  ConsumerState<TimelineZoomNavigator> createState() =>
      _TimelineZoomNavigatorState();
}

class _TimelineZoomNavigatorState extends ConsumerState<TimelineZoomNavigator> {
  int _scrollJumpSerial = 0;

  @override
  Widget build(BuildContext context) {
    final timeline = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => (state.durationFrames, state.pixelsPerFrame, state.viewMode),
      ),
    );
    final leadingInset = timelineLeadingInsetForViewMode(timeline.$3);
    return widgets.AnimatedBuilder(
      animation: widget.horizontalScrollController,
      builder: (context, _) {
        final scrollOffset = timelineScrollControllerOffset(
          widget.horizontalScrollController,
        );
        return _TimelineZoomNavigatorSurface(
          durationFrames: timeline.$1,
          pixelsPerFrame: timeline.$2,
          viewportWidth: widget.viewportWidth,
          scrollOffset: scrollOffset,
          leadingInset: leadingInset,
          onShowRange: (startFrame, endFrame) {
            _showTimelineRange(
              durationFrames: timeline.$1,
              viewportWidth: widget.viewportWidth,
              leadingInset: leadingInset,
              startFrame: startFrame,
              endFrame: endFrame,
            );
          },
          onPanRange: (startFrame) {
            _jumpTimelineScrollToStartFrame(
              durationFrames: timeline.$1,
              pixelsPerFrame: timeline.$2,
              viewportWidth: widget.viewportWidth,
              leadingInset: leadingInset,
              startFrame: startFrame,
            );
          },
        );
      },
    );
  }

  void _showTimelineRange({
    required int durationFrames,
    required double viewportWidth,
    required double leadingInset,
    required double startFrame,
    required double endFrame,
  }) {
    final minPixelsPerFrame = timelineMinPixelsPerFrameForViewport(
      durationFrames: durationFrames,
      viewportWidth: viewportWidth,
      leadingInset: leadingInset,
    );
    final pixelsPerFrame = timelinePixelsPerFrameForRange(
      durationFrames: durationFrames,
      visibleStartFrame: startFrame,
      visibleEndFrame: endFrame,
      viewportWidth: viewportWidth,
      minPixelsPerFrame: minPixelsPerFrame,
      leadingInset: leadingInset,
    );
    ref
        .read(timelinePanelControllerProvider.notifier)
        .setPixelsPerFrame(
          pixelsPerFrame,
          minPixelsPerFrame: minPixelsPerFrame,
        );
    _scheduleTimelineScrollToStartFrame(
      durationFrames: durationFrames,
      pixelsPerFrame: pixelsPerFrame,
      viewportWidth: viewportWidth,
      leadingInset: leadingInset,
      startFrame: startFrame,
    );
  }

  void _scheduleTimelineScrollToStartFrame({
    required int durationFrames,
    required double pixelsPerFrame,
    required double viewportWidth,
    required double leadingInset,
    required double startFrame,
  }) {
    final serial = ++_scrollJumpSerial;
    widgets.WidgetsBinding.instance.addPostFrameCallback((_) {
      if (!mounted || serial != _scrollJumpSerial) {
        return;
      }
      _jumpTimelineScrollToStartFrame(
        durationFrames: durationFrames,
        pixelsPerFrame: pixelsPerFrame,
        viewportWidth: viewportWidth,
        leadingInset: leadingInset,
        startFrame: startFrame,
      );
    });
  }

  void _jumpTimelineScrollToStartFrame({
    required int durationFrames,
    required double pixelsPerFrame,
    required double viewportWidth,
    required double leadingInset,
    required double startFrame,
  }) {
    if (!widget.horizontalScrollController.hasClients) {
      return;
    }
    final offset = timelineScrollOffsetForStartFrame(
      durationFrames: durationFrames,
      pixelsPerFrame: pixelsPerFrame,
      viewportWidth: viewportWidth,
      startFrame: startFrame,
      leadingInset: leadingInset,
    );
    timelineJumpScrollControllerTo(widget.horizontalScrollController, offset);
  }
}

class _TimelineZoomNavigatorSurface extends StatefulWidget {
  const _TimelineZoomNavigatorSurface({
    required this.durationFrames,
    required this.pixelsPerFrame,
    required this.viewportWidth,
    required this.scrollOffset,
    required this.leadingInset,
    required this.onShowRange,
    required this.onPanRange,
  });

  final int durationFrames;
  final double pixelsPerFrame;
  final double viewportWidth;
  final double scrollOffset;
  final double leadingInset;
  final void Function(double startFrame, double endFrame) onShowRange;
  final ValueChanged<double> onPanRange;

  @override
  State<_TimelineZoomNavigatorSurface> createState() =>
      _TimelineZoomNavigatorSurfaceState();
}

class _TimelineZoomNavigatorSurfaceState
    extends State<_TimelineZoomNavigatorSurface> {
  static const double _horizontalInset = 6;

  _TimelineNavigatorDragSession? _drag;
  TimelineVisibleFrameRange? _dragDisplayRange;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return LayoutBuilder(
      builder: (context, constraints) {
        final width = constraints.maxWidth;
        final trackWidth = (width - _horizontalInset * 2).clamp(
          1.0,
          double.infinity,
        );
        final currentRange = timelineVisibleFrameRange(
          durationFrames: widget.durationFrames,
          pixelsPerFrame: widget.pixelsPerFrame,
          viewportWidth: widget.viewportWidth,
          horizontalScrollOffset: widget.scrollOffset,
          leadingInset: widget.leadingInset,
        );
        final range = _dragDisplayRange ?? currentRange;
        final totalFrames = widget.durationFrames <= 0
            ? 1.0
            : widget.durationFrames.toDouble();
        final left =
            _horizontalInset +
            (range.startFrame / totalFrames * trackWidth).clamp(
              0.0,
              trackWidth,
            );
        final right =
            _horizontalInset +
            (range.endFrame / totalFrames * trackWidth).clamp(
              left - _horizontalInset,
              trackWidth,
            );
        final rangeWidth = (right - left).clamp(0.0, width);
        final minSpan =
            (widget.viewportWidth / TimelinePanelState.maxPixelsPerFrame).clamp(
              1.0,
              totalFrames,
            );

        double frameDelta(double deltaX) => deltaX / trackWidth * totalFrames;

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
                  Positioned(
                    left: _horizontalInset,
                    right: _horizontalInset,
                    top: 0,
                    bottom: 0,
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
                      onHorizontalDragStart: (_) => _startDrag(range),
                      onHorizontalDragUpdate: (details) {
                        final drag = _updateDrag(details.delta.dx);
                        if (drag == null) {
                          return;
                        }
                        final nextStart =
                            (drag.startFrame + frameDelta(drag.deltaX)).clamp(
                              0.0,
                              totalFrames - drag.frameSpan,
                            );
                        _setDragDisplayRange(
                          TimelineVisibleFrameRange(
                            startFrame: nextStart,
                            endFrame: nextStart + drag.frameSpan,
                          ),
                        );
                        widget.onPanRange(nextStart);
                      },
                      onHorizontalDragEnd: (_) => _endDrag(),
                      onHorizontalDragCancel: _endDrag,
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
                    left: (left - 5).clamp(0.0, width - 10),
                    top: 0,
                    bottom: 0,
                    width: 10,
                    child: _TimelineNavigatorHandle(
                      key: const ValueKey('timeline-zoom-navigator-left'),
                      cursor: SystemMouseCursors.resizeLeftRight,
                      onDragStart: (_) => _startDrag(range),
                      onDragUpdate: (details) {
                        final drag = _updateDrag(details.delta.dx);
                        if (drag == null) {
                          return;
                        }
                        final nextStart =
                            (drag.startFrame + frameDelta(drag.deltaX)).clamp(
                              0.0,
                              drag.endFrame - minSpan,
                            );
                        _setDragDisplayRange(
                          TimelineVisibleFrameRange(
                            startFrame: nextStart,
                            endFrame: drag.endFrame,
                          ),
                        );
                        widget.onShowRange(nextStart, drag.endFrame);
                      },
                      onDragEnd: (_) => _endDrag(),
                      onDragCancel: _endDrag,
                    ),
                  ),
                  Positioned(
                    left: (right - 5).clamp(0.0, width - 10),
                    top: 0,
                    bottom: 0,
                    width: 10,
                    child: _TimelineNavigatorHandle(
                      key: const ValueKey('timeline-zoom-navigator-right'),
                      cursor: SystemMouseCursors.resizeLeftRight,
                      onDragStart: (_) => _startDrag(range),
                      onDragUpdate: (details) {
                        final drag = _updateDrag(details.delta.dx);
                        if (drag == null) {
                          return;
                        }
                        final nextEnd =
                            (drag.endFrame + frameDelta(drag.deltaX)).clamp(
                              drag.startFrame + minSpan,
                              totalFrames,
                            );
                        _setDragDisplayRange(
                          TimelineVisibleFrameRange(
                            startFrame: drag.startFrame,
                            endFrame: nextEnd,
                          ),
                        );
                        widget.onShowRange(drag.startFrame, nextEnd);
                      },
                      onDragEnd: (_) => _endDrag(),
                      onDragCancel: _endDrag,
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

  void _startDrag(TimelineVisibleFrameRange range) {
    _drag = _TimelineNavigatorDragSession(
      startFrame: range.startFrame,
      endFrame: range.endFrame,
    );
    _setDragDisplayRange(range);
  }

  _TimelineNavigatorDragSession? _updateDrag(double deltaX) {
    final drag = _drag;
    if (drag == null) {
      return null;
    }
    final next = drag.copyWith(deltaX: drag.deltaX + deltaX);
    _drag = next;
    return next;
  }

  void _setDragDisplayRange(TimelineVisibleFrameRange range) {
    setState(() => _dragDisplayRange = range);
  }

  void _endDrag() {
    _drag = null;
    setState(() => _dragDisplayRange = null);
  }
}

class _TimelineNavigatorHandle extends StatelessWidget {
  const _TimelineNavigatorHandle({
    required this.cursor,
    required this.onDragStart,
    required this.onDragUpdate,
    required this.onDragEnd,
    required this.onDragCancel,
    super.key,
  });

  final MouseCursor cursor;
  final GestureDragStartCallback onDragStart;
  final GestureDragUpdateCallback onDragUpdate;
  final GestureDragEndCallback onDragEnd;
  final GestureDragCancelCallback onDragCancel;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return MouseRegion(
      cursor: cursor,
      child: GestureDetector(
        behavior: HitTestBehavior.opaque,
        onHorizontalDragStart: onDragStart,
        onHorizontalDragUpdate: onDragUpdate,
        onHorizontalDragEnd: onDragEnd,
        onHorizontalDragCancel: onDragCancel,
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

class _TimelineNavigatorDragSession {
  const _TimelineNavigatorDragSession({
    required this.startFrame,
    required this.endFrame,
    this.deltaX = 0,
  });

  final double startFrame;
  final double endFrame;
  final double deltaX;

  double get frameSpan => endFrame - startFrame;

  _TimelineNavigatorDragSession copyWith({double? deltaX}) {
    return _TimelineNavigatorDragSession(
      startFrame: startFrame,
      endFrame: endFrame,
      deltaX: deltaX ?? this.deltaX,
    );
  }
}
