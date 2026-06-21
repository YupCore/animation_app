import 'dart:async';

import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_zoom_geometry.dart';
import 'package:animation_app/features/timeline/presentation/precompose_dialog.dart';
import 'package:animation_app/features/timeline/presentation/solid_layer_settings_dialog.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_graph_panels.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_graph_viewport_controller.dart';
import 'package:animation_app/features/timeline/presentation/timeline_footer_bar.dart';
import 'package:animation_app/features/timeline/presentation/timeline_scroll_controller_utils.dart';
import 'package:animation_app/features/timeline/presentation/track_names_panel.dart';
import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter/gestures.dart';
import 'package:flutter/services.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter/widgets.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart'
    hide Column, Expanded, Positioned, Row, Stack;

class TimelinePanel extends ConsumerStatefulWidget {
  const TimelinePanel({super.key});

  @override
  ConsumerState<TimelinePanel> createState() => _TimelinePanelState();
}

class _TimelinePanelState extends ConsumerState<TimelinePanel> {
  static const double _splitHandleWidth = 7;
  static const double _graphInspectorWidth = 320;

  late final ScrollController _trackNamesVerticalController;
  late final ScrollController _tracksVerticalController;
  late final ScrollController _timelineHorizontalController;
  late final TextEditingController _layerSearchController;
  late final ValueNotifier<String> _layerSearchQuery;
  late final TimelineGraphViewportController _graphViewportController;
  final GlobalKey _panelKey = GlobalKey(debugLabel: 'timeline-panel-root');
  bool _syncingVerticalScroll = false;
  double _trackNamesWidth = AppDims.timelineTrackNamesWidth;

  @override
  void initState() {
    super.initState();
    _trackNamesVerticalController = ScrollController();
    _tracksVerticalController = ScrollController();
    _timelineHorizontalController = ScrollController();
    _layerSearchController = TextEditingController();
    _layerSearchQuery = ValueNotifier<String>('');
    _graphViewportController = TimelineGraphViewportController();
    _trackNamesVerticalController.addListener(_syncTrackNamesScroll);
    _tracksVerticalController.addListener(_syncTracksScroll);
  }

  @override
  void dispose() {
    _trackNamesVerticalController.removeListener(_syncTrackNamesScroll);
    _tracksVerticalController.removeListener(_syncTracksScroll);
    _trackNamesVerticalController.dispose();
    _tracksVerticalController.dispose();
    _timelineHorizontalController.dispose();
    _layerSearchController.dispose();
    _layerSearchQuery.dispose();
    _graphViewportController.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final viewMode = ref.watch(
      timelinePanelControllerProvider.select((state) => state.viewMode),
    );
    WidgetsBinding.instance.addPostFrameCallback((_) {
      if (!mounted) {
        return;
      }
      _syncVerticalScroll(
        source: _trackNamesVerticalController,
        target: _tracksVerticalController,
      );
    });
    return LayoutBuilder(
      builder: (context, constraints) {
        return Listener(
          key: _panelKey,
          behavior: HitTestBehavior.translucent,
          onPointerSignal: _registerCtrlWheelZoomSignal,
          child: Stack(
            children: [
              Column(
                children: [
                  Expanded(
                    child: viewMode == TimelineViewMode.graphEditor
                        ? Row(
                            crossAxisAlignment: CrossAxisAlignment.stretch,
                            children: [
                              SizedBox(
                                width: _trackNamesWidth,
                                child: TrackNamesPanel(
                                  verticalScrollController:
                                      _trackNamesVerticalController,
                                  searchController: _layerSearchController,
                                  searchQueryListenable: _layerSearchQuery,
                                  onSearchChanged: _handleLayerSearchChanged,
                                  onClearSearch: _clearLayerSearch,
                                  onPointerSignal: _registerCtrlWheelZoomSignal,
                                ),
                              ),
                              _TimelineSplitResizeHandle(
                                width: _splitHandleWidth,
                                onDragDelta: (delta) {
                                  setState(() {
                                    _trackNamesWidth =
                                        (_trackNamesWidth + delta).clamp(
                                          AppDims.timelineTrackNamesWidth,
                                          520.0,
                                        );
                                  });
                                },
                              ),
                              Expanded(
                                child: TimelineArea(
                                  verticalScrollController:
                                      _tracksVerticalController,
                                  horizontalScrollController:
                                      _timelineHorizontalController,
                                  searchQueryListenable: _layerSearchQuery,
                                  graphViewportController:
                                      _graphViewportController,
                                  onPointerSignal: _registerCtrlWheelZoomSignal,
                                ),
                              ),
                              const SizedBox(
                                width: _graphInspectorWidth,
                                child: TimelineGraphInspectorPanel(),
                              ),
                            ],
                          )
                        : Row(
                            crossAxisAlignment: CrossAxisAlignment.stretch,
                            children: [
                              SizedBox(
                                width: _trackNamesWidth,
                                child: TrackNamesPanel(
                                  verticalScrollController:
                                      _trackNamesVerticalController,
                                  searchController: _layerSearchController,
                                  searchQueryListenable: _layerSearchQuery,
                                  onSearchChanged: _handleLayerSearchChanged,
                                  onClearSearch: _clearLayerSearch,
                                  onPointerSignal: _registerCtrlWheelZoomSignal,
                                ),
                              ),
                              _TimelineSplitResizeHandle(
                                width: _splitHandleWidth,
                                onDragDelta: (delta) {
                                  setState(() {
                                    _trackNamesWidth =
                                        (_trackNamesWidth + delta).clamp(
                                          AppDims.timelineTrackNamesWidth,
                                          520.0,
                                        );
                                  });
                                },
                              ),
                              Expanded(
                                child: TimelineArea(
                                  verticalScrollController:
                                      _tracksVerticalController,
                                  horizontalScrollController:
                                      _timelineHorizontalController,
                                  searchQueryListenable: _layerSearchQuery,
                                  graphViewportController:
                                      _graphViewportController,
                                  onPointerSignal: _registerCtrlWheelZoomSignal,
                                ),
                              ),
                            ],
                          ),
                  ),
                  TimelineFooterBar(
                    trackNamesWidth: _trackNamesWidth,
                    splitHandleWidth: _splitHandleWidth,
                    horizontalScrollController: _timelineHorizontalController,
                    trailingInsetWidth: viewMode == TimelineViewMode.graphEditor
                        ? _graphInspectorWidth
                        : 0,
                  ),
                ],
              ),
              const _TimelineRowsBootstrap(),
              _TimelineErrorBanner(leftOffset: _trackNamesWidth),
              const TimelinePrecomposeDialogHost(),
              const SolidLayerSettingsDialogHost(),
            ],
          ),
        );
      },
    );
  }

  void _registerCtrlWheelZoomSignal(PointerSignalEvent event) {
    if (event is! PointerScrollEvent ||
        !HardwareKeyboard.instance.isControlPressed) {
      return;
    }
    GestureBinding.instance.pointerSignalResolver.register(event, (
      resolvedEvent,
    ) {
      if (resolvedEvent is! PointerScrollEvent) {
        return;
      }
      resolvedEvent.respond(allowPlatformDefault: false);
      _handleCtrlWheelZoom(resolvedEvent);
    });
  }

  void _handleCtrlWheelZoom(PointerScrollEvent event) {
    final timeline = ref.read(timelinePanelControllerProvider);
    final panelBox = _panelKey.currentContext?.findRenderObject() as RenderBox?;
    final panelWidth = panelBox?.size.width ?? 0.0;
    final panelLocalPosition =
        panelBox?.globalToLocal(event.position) ?? event.localPosition;
    final leftInset = _trackNamesWidth + _splitHandleWidth;
    final rightInset = timeline.viewMode == TimelineViewMode.graphEditor
        ? _graphInspectorWidth
        : 0.0;
    final trackViewportWidth = panelWidth - leftInset - rightInset;
    if (trackViewportWidth <= 0) {
      return;
    }

    final factor = event.scrollDelta.dy < 0 ? 1.12 : 1 / 1.12;
    _zoomTimelineAtAnchor(
      durationFrames: timeline.durationFrames,
      currentPixelsPerFrame: timeline.pixelsPerFrame,
      nextPixelsPerFrame: timeline.pixelsPerFrame * factor,
      viewportWidth: trackViewportWidth,
      leadingInset: timelineLeadingInsetForViewMode(timeline.viewMode),
      anchorLocalX: (panelLocalPosition.dx - leftInset)
          .clamp(0.0, trackViewportWidth)
          .toDouble(),
    );
  }

  void _zoomTimelineAtAnchor({
    required int durationFrames,
    required double currentPixelsPerFrame,
    required double nextPixelsPerFrame,
    required double viewportWidth,
    required double leadingInset,
    required double anchorLocalX,
  }) {
    final minPixelsPerFrame = timelineMinPixelsPerFrameForViewport(
      durationFrames: durationFrames,
      viewportWidth: viewportWidth,
      leadingInset: leadingInset,
    );
    final clampedNextPixelsPerFrame = nextPixelsPerFrame
        .clamp(minPixelsPerFrame, TimelinePanelState.maxPixelsPerFrame)
        .toDouble();
    if ((clampedNextPixelsPerFrame - currentPixelsPerFrame).abs() < 0.001) {
      return;
    }
    if (durationFrames <= 0 || viewportWidth <= 0) {
      ref
          .read(timelinePanelControllerProvider.notifier)
          .setPixelsPerFrame(
            clampedNextPixelsPerFrame,
            minPixelsPerFrame: minPixelsPerFrame,
          );
      return;
    }

    final scrollOffset = timelineScrollControllerOffset(
      _timelineHorizontalController,
    );
    final range = timelineVisibleFrameRange(
      durationFrames: durationFrames,
      pixelsPerFrame: currentPixelsPerFrame,
      viewportWidth: viewportWidth,
      horizontalScrollOffset: scrollOffset,
      leadingInset: leadingInset,
    );
    final anchorFrame =
        ((scrollOffset +
                    anchorLocalX -
                    leadingInset -
                    AppDims.timelineFrameStartGutter) /
                currentPixelsPerFrame)
            .clamp(range.startFrame, range.endFrame)
            .toDouble();
    final anchorFraction = range.frameSpan <= 0
        ? 0.0
        : ((anchorFrame - range.startFrame) / range.frameSpan)
              .clamp(0.0, 1.0)
              .toDouble();
    final nextRange = timelineZoomVisibleRangeAtAnchor(
      durationFrames: durationFrames,
      currentRange: range,
      targetFrameSpan:
          range.frameSpan * currentPixelsPerFrame / clampedNextPixelsPerFrame,
      anchorFraction: anchorFraction,
    );
    ref
        .read(timelinePanelControllerProvider.notifier)
        .setPixelsPerFrame(
          clampedNextPixelsPerFrame,
          minPixelsPerFrame: minPixelsPerFrame,
        );
    if (!_timelineHorizontalController.hasClients) {
      return;
    }
    final offset = timelineScrollOffsetForStartFrame(
      durationFrames: durationFrames,
      pixelsPerFrame: clampedNextPixelsPerFrame,
      viewportWidth: viewportWidth,
      startFrame: nextRange.startFrame,
      leadingInset: leadingInset,
    );
    timelineJumpScrollControllerTo(_timelineHorizontalController, offset);
  }

  void _syncTrackNamesScroll() {
    _syncVerticalScroll(
      source: _trackNamesVerticalController,
      target: _tracksVerticalController,
    );
  }

  void _syncTracksScroll() {
    _syncVerticalScroll(
      source: _tracksVerticalController,
      target: _trackNamesVerticalController,
    );
  }

  void _syncVerticalScroll({
    required ScrollController source,
    required ScrollController target,
  }) {
    if (_syncingVerticalScroll || !source.hasClients || !target.hasClients) {
      return;
    }
    final targetPosition = target.position;
    final nextOffset = source.offset.clamp(
      targetPosition.minScrollExtent,
      targetPosition.maxScrollExtent,
    );
    if ((target.offset - nextOffset).abs() < 0.5) {
      return;
    }
    _syncingVerticalScroll = true;
    target.jumpTo(nextOffset);
    _syncingVerticalScroll = false;
  }

  void _handleLayerSearchChanged(String value) {
    if (_layerSearchQuery.value == value) {
      return;
    }
    _layerSearchQuery.value = value;
  }

  void _clearLayerSearch() {
    if (_layerSearchController.text.isEmpty &&
        _layerSearchQuery.value.isEmpty) {
      return;
    }
    _layerSearchController.clear();
    _layerSearchQuery.value = '';
  }
}

class _TimelineSplitResizeHandle extends StatelessWidget {
  const _TimelineSplitResizeHandle({
    required this.width,
    required this.onDragDelta,
  });

  final double width;
  final ValueChanged<double> onDragDelta;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return MouseRegion(
      cursor: SystemMouseCursors.resizeColumn,
      child: GestureDetector(
        key: const ValueKey('timeline-track-split-resize'),
        behavior: HitTestBehavior.opaque,
        onHorizontalDragUpdate: (details) => onDragDelta(details.delta.dx),
        child: SizedBox(
          width: width,
          child: Center(
            child: SizedBox(
              width: 1,
              height: double.infinity,
              child: ColoredBox(color: colors.border.withValues(alpha: 0.75)),
            ),
          ),
        ),
      ),
    );
  }
}

class _TimelineErrorBanner extends ConsumerWidget {
  const _TimelineErrorBanner({required this.leftOffset});

  final double leftOffset;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final errorMessage = ref.watch(
      timelinePanelControllerProvider.select((state) => state.errorMessage),
    );
    if (errorMessage == null) {
      return const SizedBox.shrink();
    }
    final colors = ColorScheme.of(context);
    return Positioned(
      key: const ValueKey('timeline-error-banner'),
      left: leftOffset + AppDims.gapLg,
      right: AppDims.gapLg,
      top: AppDims.gapLg,
      child: DecoratedBox(
        decoration: BoxDecoration(
          color: Color.lerp(colors.panel, colors.destructive, 0.28)!,
          border: Border.all(color: colors.destructive.withValues(alpha: 0.7)),
          borderRadius: BorderRadius.circular(AppDims.radius),
        ),
        child: Padding(
          padding: const EdgeInsets.symmetric(
            horizontal: AppDims.panelPadLg,
            vertical: AppDims.gapMd,
          ),
          child: Text(
            errorMessage,
            overflow: TextOverflow.ellipsis,
          ).xSmall.singleLine.ellipsis.foreground,
        ),
      ),
    );
  }
}

class _TimelineRowsBootstrap extends ConsumerStatefulWidget {
  const _TimelineRowsBootstrap();

  @override
  ConsumerState<_TimelineRowsBootstrap> createState() =>
      _TimelineRowsBootstrapState();
}

class _TimelineRowsBootstrapState
    extends ConsumerState<_TimelineRowsBootstrap> {
  bool _initialRefreshScheduled = false;

  @override
  Widget build(BuildContext context) {
    ref.listen<int>(
      viewportPanelControllerProvider.select(
        (state) => state.activeCompositionId,
      ),
      (previous, next) {
        if (previous != next) {
          _refreshForActiveComposition();
        }
      },
    );
    ref.listen<bool>(
      engineServiceProvider.select(
        (state) => state.initialized && state.projectReady,
      ),
      (previous, next) {
        if (next) {
          _refreshForActiveComposition();
        } else {
          ref.read(timelinePanelControllerProvider.notifier).clearLayers();
        }
      },
    );

    if (!_initialRefreshScheduled) {
      _initialRefreshScheduled = true;
      WidgetsBinding.instance.addPostFrameCallback((_) {
        if (!mounted) {
          return;
        }
        _refreshForActiveComposition();
      });
    }

    return const SizedBox.shrink();
  }

  void _refreshForActiveComposition() {
    unawaited(
      ref
          .read(timelinePanelControllerProvider.notifier)
          .refreshActiveCompositionLayers(),
    );
  }
}
