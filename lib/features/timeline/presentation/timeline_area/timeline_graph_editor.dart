import 'dart:async';
import 'dart:math' as math;

import 'package:animation_app/features/timeline/application/timeline_graph_controller.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/application/timeline_selection_controller.dart';
import 'package:animation_app/features/timeline/domain/timeline_curve_style.dart';
import 'package:animation_app/features/timeline/domain/timeline_graph_edit.dart';
import 'package:animation_app/features/timeline/domain/timeline_graph_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_virtualization.dart';
import 'package:animation_app/features/timeline/domain/timeline_zoom_geometry.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_graph_keyframe_context_menu.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_graph_viewport_controller.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter/gestures.dart';
import 'package:flutter/services.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart'
    hide Column, Expanded, IconButton, Row;

const double _graphPointHitRadius = 11;
const double _graphPointRadius = 4.5;
const double _graphSelectedPointRadius = 5.5;
const double _graphMinimumHandleFrameDelta = 0.05;

class TimelineGraphViewport extends ConsumerStatefulWidget {
  const TimelineGraphViewport({
    required this.contentWidth,
    required this.controller,
    this.onPointerSignal,
    this.yRangeNotifier,
    super.key,
  });

  final double contentWidth;
  final TimelineGraphViewportController controller;
  final void Function(PointerSignalEvent event)? onPointerSignal;

  /// Optional sink the viewport writes the resolved Y range into on every
  /// change. The Y axis ruler (and any other widget that needs the
  /// current visible range) listens to this. Ownership stays with the
  /// caller so the notifier outlives the viewport.
  final ValueNotifier<TimelineGraphValueRange>? yRangeNotifier;

  @override
  ConsumerState<TimelineGraphViewport> createState() =>
      _TimelineGraphViewportState();
}

class _TimelineGraphViewportState extends ConsumerState<TimelineGraphViewport> {
  int? _activePointer;
  double? _manualMin;
  double? _manualMax;
  _GraphDragState? _dragState;
  _GraphTangentDragState? _tangentDragState;
  _GraphSelectionBoxState? _selectionBoxState;
  List<_GraphSeries> _latestSeries = const <_GraphSeries>[];
  Set<TimelineKeyframeSelection> _latestSelectedKeyframes =
      const <TimelineKeyframeSelection>{};
  TimelineGraphView _latestGraphView = TimelineGraphView.value;
  int _lastHandledViewportCommand = 0;

  @override
  void initState() {
    super.initState();
    widget.controller.addListener(_handleViewportCommand);
  }

  @override
  void didUpdateWidget(covariant TimelineGraphViewport oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (oldWidget.controller == widget.controller) {
      return;
    }
    oldWidget.controller.removeListener(_handleViewportCommand);
    widget.controller.addListener(_handleViewportCommand);
  }

  @override
  void dispose() {
    widget.controller.removeListener(_handleViewportCommand);
    super.dispose();
  }

  ValueNotifier<TimelineGraphValueRange>? get _sink => widget.yRangeNotifier;

  @override
  Widget build(BuildContext context) {
    final documentState = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => (
          state.layers,
          state.animatedPropertyGroupsByLayerId,
          state.pixelsPerFrame,
          state.softLockedLayerIds,
        ),
      ),
    );
    final selectionState = ref.watch(
      timelineSelectionControllerProvider.select(
        (state) => (
          state.primaryProperty,
          state.selectedProperties,
          state.selectedKeyframes,
        ),
      ),
    );
    final graphState = ref.watch(
      timelineGraphControllerProvider.select(
        (state) => (
          state.view,
          state.visibility.selectedOnly,
          state.snapToFrames,
          state.visibility.hiddenChannels,
        ),
      ),
    );
    final activeCurve = ref.watch(timelineActiveGraphCurveProvider);
    final styleResolver = ref.watch(timelineGraphCurveStyleResolverProvider);
    final series = [
      for (final entry in timelineGraphSeriesForLayers(
        layers: documentState.$1,
        groupsByLayerId: documentState.$2,
        selectedProperty: selectionState.$1,
        selectedProperties: selectionState.$2,
        selectedKeyframes: selectionState.$3,
        selectedOnly: graphState.$2,
        hiddenChannels: graphState.$4,
      ))
        _GraphSeries(
          address: entry.address,
          color: styleResolver
              .resolve(
                entry.address,
                emphasis: activeCurve == entry.address
                    ? TimelineGraphCurveEmphasis.active
                    : TimelineGraphCurveEmphasis.normal,
              )
              .strokeColor,
          label: entry.label,
          keyframes: entry.keyframes,
        ),
    ];
    _latestSeries = series;
    _latestSelectedKeyframes = selectionState.$3;
    _latestGraphView = graphState.$1;

    return LayoutBuilder(
      builder: (context, constraints) {
        final range = _resolvedRange(
          autoRange: _autoGraphRange(series, graphState.$1),
        );
        _publishRange(range);
        final selectedFrames = {
          for (final selection in selectionState.$3)
            _GraphSelectionKey(
              layerId: selection.layerId,
              propertyId: selection.propertyId,
              timeUnits: selection.timeUnits,
            ),
        };
        bool layerIdLocked(int layerId) {
          for (final layer in documentState.$1) {
            if (layer.id == layerId) {
              return layer.locked ||
                  documentState.$4.contains(
                    timelineLayerLockKeyForLayer(layer),
                  );
            }
          }
          return false;
        }

        final selectionTouchesLockedLayer = selectionState.$3.any(
          (selection) => layerIdLocked(selection.layerId),
        );
        return Listener(
          behavior: HitTestBehavior.opaque,
          onPointerSignal: (event) {
            if (event is! PointerScrollEvent) {
              return;
            }
            if (HardwareKeyboard.instance.isShiftPressed ||
                event.scrollDelta.dx.abs() > event.scrollDelta.dy.abs()) {
              widget.onPointerSignal?.call(event);
              return;
            }
            // Graph mode is a free 2D canvas for the value-vs-time plot.
            // Claim plain/Ctrl vertical wheel so the parent horizontal
            // scroll view does not also react. Shift+wheel and native
            // horizontal wheel deltas intentionally fall through to that
            // parent, matching dope sheet horizontal scrolling.
            //   Ctrl + wheel -> cursor-anchored Y zoom (intensity 0.9)
            //   plain wheel  -> scroll the Y range up/down
            // The X timeline zoom is owned by the panel-level Ctrl+wheel
            // handler; it only fires when the wheel lands outside the
            // graph viewport because we consume the event here.
            final plot = graphPlotRect(constraints.biggest);
            GestureBinding.instance.pointerSignalResolver.register(event, (
              resolvedEvent,
            ) {
              if (resolvedEvent is! PointerScrollEvent) {
                return;
              }
              resolvedEvent.respond(allowPlatformDefault: false);
              if (HardwareKeyboard.instance.isControlPressed) {
                final factor = resolvedEvent.scrollDelta.dy < 0 ? 0.9 : 1 / 0.9;
                _zoomRangeAtY(
                  range,
                  resolvedEvent.localPosition.dy,
                  plot,
                  factor,
                );
                return;
              }
              _panRangeBy(range, resolvedEvent.scrollDelta, plot);
            });
          },
          onPointerDown: (event) {
            if ((event.buttons & kPrimaryMouseButton) == 0) {
              return;
            }
            _activePointer = event.pointer;
            _handlePointerDown(
              event.localPosition,
              constraints.biggest,
              series,
              range,
              selectedFrames,
              graphState.$1,
            );
          },
          onPointerMove: (event) {
            if (event.pointer != _activePointer) {
              return;
            }
            _handlePanUpdate(
              event.localPosition,
              event.delta,
              constraints.biggest,
              range,
              graphState.$1,
            );
          },
          onPointerUp: (event) {
            if (event.pointer != _activePointer) {
              return;
            }
            _activePointer = null;
            _handlePanEnd(series, constraints.biggest, range);
          },
          onPointerCancel: (event) {
            if (event.pointer != _activePointer) {
              return;
            }
            _activePointer = null;
            _clearLocalDragState();
          },
          child: SizedBox(
            key: const ValueKey('timeline-graph-canvas'),
            width: widget.contentWidth,
            child: TimelineGraphKeyframeContextMenu(
              enabled: !selectionTouchesLockedLayer,
              child: ClipRect(
                clipper: _GraphPlotClipper(
                  plot: graphPlotRect(constraints.biggest),
                ),
                child: CustomPaint(
                  painter: _TimelineGraphPainter(
                    colors: ColorScheme.of(context),
                    graphView: graphState.$1,
                    series: series,
                    activeChannel: activeCurve,
                    range: range,
                    pixelsPerFrame: documentState.$3,
                    selectedFrames: selectedFrames,
                    dragState: _dragState,
                    tangentDragState: _tangentDragState,
                    selectionBoxState: _selectionBoxState,
                  ),
                  child: series.isEmpty
                      ? Center(
                          child: Text(
                            documentState.$1.isEmpty
                                ? 'Select a layer to edit curves.'
                                : 'No animated channels visible in graph editor.',
                          ).small.muted,
                        )
                      : const SizedBox.expand(),
                ),
              ),
            ),
          ),
        );
      },
    );
  }

  void _handleViewportCommand() {
    if (_lastHandledViewportCommand == widget.controller.commandVersion) {
      return;
    }
    _lastHandledViewportCommand = widget.controller.commandVersion;
    switch (widget.controller.pendingCommand) {
      case TimelineGraphViewportCommand.fitAll:
        _fitRange(_autoGraphRange(_latestSeries, _latestGraphView));
        return;
      case TimelineGraphViewportCommand.fitSelection:
        _fitSelection(
          _latestSeries,
          _latestSelectedKeyframes,
          _latestGraphView,
        );
        return;
      case TimelineGraphViewportCommand.fitActiveCurve:
        _fitActiveCurve(_latestSeries, _latestGraphView);
        return;
      case null:
        return;
    }
  }

  void _fitActiveCurve(List<_GraphSeries> series, TimelineGraphView graphView) {
    if (series.isEmpty) {
      return;
    }
    final active = ref.read(timelineActiveGraphCurveProvider);
    if (active == null) {
      _fitRange(_autoGraphRange(series, graphView));
      return;
    }
    _GraphSeries? match;
    for (final entry in series) {
      if (entry.address == active) {
        match = entry;
        break;
      }
    }
    if (match == null) {
      _fitRange(_autoGraphRange(series, graphView));
      return;
    }
    _fitRange(_autoGraphRange([match], graphView));
  }

  _GraphValueRange _autoGraphRange(
    List<_GraphSeries> series,
    TimelineGraphView graphView,
  ) {
    if (series.isEmpty) {
      return const TimelineGraphValueRange(min: -1, max: 1);
    }
    var minValue = double.infinity;
    var maxValue = double.negativeInfinity;
    for (final entry in series) {
      final values = graphView == TimelineGraphView.speed
          ? _speedSamples(entry.keyframes)
          : entry.keyframes.map((keyframe) => keyframe.value);
      for (final value in values) {
        if (value < minValue) {
          minValue = value;
        }
        if (value > maxValue) {
          maxValue = value;
        }
      }
    }
    if (!minValue.isFinite || !maxValue.isFinite) {
      return const TimelineGraphValueRange(min: -1, max: 1);
    }
    if ((maxValue - minValue).abs() < 0.001) {
      final pad = maxValue.abs() < 1 ? 1.0 : maxValue.abs() * 0.2;
      return TimelineGraphValueRange(min: minValue - pad, max: maxValue + pad);
    }
    final pad = (maxValue - minValue) * 0.12;
    return TimelineGraphValueRange(min: minValue - pad, max: maxValue + pad);
  }

  Iterable<double> _speedSamples(
    List<EngineAnimationKeyframeSnapshot> keyframes,
  ) sync* {
    if (keyframes.length < 2) {
      yield 0.0;
      return;
    }
    for (var index = 0; index < keyframes.length - 1; index += 1) {
      final current = keyframes[index];
      final next = keyframes[index + 1];
      final frameDelta = next.frameTime - current.frameTime;
      if (frameDelta <= 0) {
        continue;
      }
      for (var step = 0; step <= 16; step += 1) {
        final t = step / 16;
        final frame = current.frameTime + frameDelta * t;
        yield timelineEvaluateBezierSegmentSpeed(current, next, frame).abs();
      }
    }
  }

  _GraphValueRange _resolvedRange({required _GraphValueRange autoRange}) {
    final minValue = _manualMin;
    final maxValue = _manualMax;
    if (minValue == null || maxValue == null || minValue >= maxValue) {
      return autoRange;
    }
    return TimelineGraphValueRange(min: minValue, max: maxValue);
  }

  void _publishRange(_GraphValueRange range) {
    final sink = _sink;
    if (sink == null) {
      return;
    }
    final next = TimelineGraphValueRange(min: range.min, max: range.max);
    if (sink.value == next) {
      return;
    }
    // Publishing during `build` would notify the ruler's
    // `ValueListenableBuilder` synchronously while the viewport is still
    // building, which Flutter rejects. Defer to the next frame so the
    // ruler (and any other listener) rebuilds after the viewport settles.
    WidgetsBinding.instance.addPostFrameCallback((_) {
      if (!mounted) {
        return;
      }
      if (sink.value == next) {
        return;
      }
      sink.value = next;
    });
  }

  void _setManualRange({required double min, required double max}) {
    if (min >= max) {
      return;
    }
    setState(() {
      _manualMin = min;
      _manualMax = max;
    });
    final sink = _sink;
    if (sink != null) {
      sink.value = TimelineGraphValueRange(min: min, max: max);
    }
  }

  void _fitRange(_GraphValueRange range) {
    if (range.min >= range.max) {
      return;
    }
    setState(() {
      _manualMin = range.min;
      _manualMax = range.max;
    });
    final sink = _sink;
    if (sink != null) {
      sink.value = TimelineGraphValueRange(min: range.min, max: range.max);
    }
  }

  void _fitSelection(
    List<_GraphSeries> series,
    Set<TimelineKeyframeSelection> selectedKeyframes,
    TimelineGraphView graphView,
  ) {
    final selected = <double>[];
    for (final entry in series) {
      for (final keyframe in entry.keyframes) {
        final selection = TimelineKeyframeSelection(
          layerId: entry.address.layerId,
          propertyId: entry.address.propertyId,
          timeUnits: keyframe.timeUnits,
        );
        if (!selectedKeyframes.contains(selection)) {
          continue;
        }
        selected.add(
          graphView == TimelineGraphView.speed
              ? keyframe.outTangentSlope.abs()
              : keyframe.value,
        );
      }
    }
    if (selected.isEmpty) {
      return;
    }
    final minValue = selected.reduce(math.min);
    final maxValue = selected.reduce(math.max);
    final pad = (maxValue - minValue).abs() < 0.001
        ? 1.0
        : (maxValue - minValue) * 0.18;
    _fitRange(
      TimelineGraphValueRange(min: minValue - pad, max: maxValue + pad),
    );
  }

  void _zoomRange(_GraphValueRange range, double factor) {
    final center = (range.min + range.max) / 2;
    final halfSpan = (range.max - range.min) * factor / 2;
    _setManualRange(min: center - halfSpan, max: center + halfSpan);
  }

  /// Cursor-anchored Y-axis zoom: the data value at [cursorY] stays fixed
  /// while the range scales by [factor]. Falls back to center-anchored zoom
  /// if the cursor is outside the plot.
  void _zoomRangeAtY(
    _GraphValueRange range,
    double cursorY,
    Rect plot,
    double factor,
  ) {
    if (cursorY < plot.top || cursorY > plot.bottom || plot.height <= 0) {
      _zoomRange(range, factor);
      return;
    }
    final normalizedY = (cursorY - plot.top) / plot.height;
    // Y axis: top of plot = range.max, bottom = range.min (screen Y is down).
    final cursorValue = range.max - normalizedY * range.span;
    final newMin = cursorValue - (cursorValue - range.min) * factor;
    final newMax = cursorValue + (range.max - cursorValue) * factor;
    _setManualRange(min: newMin, max: newMax);
  }

  /// Plain wheel scroll: shift the manual Y range by the value-space delta
  /// implied by the wheel movement. `scrollDelta` is in screen pixels
  /// (negative dy = wheel up = show higher values). The current
  /// `_manualMin` / `_manualMax` (or the auto range if no manual override
  /// exists yet) is the base for the shift.
  void _panRangeBy(_GraphValueRange range, Offset scrollDelta, Rect plot) {
    if (plot.height <= 0) {
      return;
    }
    final deltaValue = graphYScrollDeltaValue(
      scrollDeltaY: scrollDelta.dy,
      plotHeight: plot.height,
      range: range,
      scrollFactor: AppDims.graphYScrollFactor,
    );
    final newMin = range.min + deltaValue;
    final newMax = range.max + deltaValue;
    _setManualRange(min: newMin, max: newMax);
  }

  void _handlePointerDown(
    Offset localPosition,
    Size size,
    List<_GraphSeries> series,
    _GraphValueRange range,
    Set<_GraphSelectionKey> selectedFrames,
    TimelineGraphView graphView,
  ) {
    final tangentHit = graphView == TimelineGraphView.value
        ? _tangentHitTest(localPosition, size, series, range, selectedFrames)
        : null;
    if (tangentHit != null) {
      if (_graphSeriesLayerLocked(tangentHit.series)) {
        return;
      }
      setState(() {
        _tangentDragState = _GraphTangentDragState(
          series: tangentHit.series,
          keyframe: tangentHit.keyframe,
          draggingInHandle: tangentHit.draggingInHandle,
          previewSlope: tangentHit.draggingInHandle
              ? tangentHit.keyframe.inTangentSlope
              : tangentHit.keyframe.outTangentSlope,
          previewFrameDelta: _keyframeTangentFrameDelta(
            tangentHit.series,
            tangentHit.keyframe,
            draggingInHandle: tangentHit.draggingInHandle,
          ),
        );
      });
      return;
    }

    final pointHit = _pointHitTest(
      localPosition,
      size,
      series,
      range,
      selectedFrames,
    );
    if (pointHit != null) {
      final hitLocked = _graphSeriesLayerLocked(pointHit.series);
      final selectionKey = _GraphSelectionKey(
        layerId: pointHit.series.address.layerId,
        propertyId: pointHit.series.address.propertyId,
        timeUnits: pointHit.keyframe.timeUnits,
      );
      unawaited(
        ref
            .read(timelineSelectionControllerProvider.notifier)
            .selectKeyframe(
              layer: _layerForGraphSeries(pointHit.series),
              propertyId: pointHit.series.address.propertyId,
              channelAddress: pointHit.series.address,
              timeUnits: pointHit.keyframe.timeUnits,
              toggle: _isControlPressed(),
              range: _isShiftPressed(),
            ),
      );
      if (!selectedFrames.contains(selectionKey)) {
        return;
      }
      if (hitLocked) {
        return;
      }
      final draggedChannels = {
        for (final entry in series)
          for (final keyframe in entry.keyframes)
            if (selectedFrames.contains(
                  _GraphSelectionKey(
                    layerId: entry.address.layerId,
                    propertyId: entry.address.propertyId,
                    timeUnits: keyframe.timeUnits,
                  ),
                ) &&
                keyframe.timeUnits == pointHit.keyframe.timeUnits)
              entry.address,
      };
      setState(() {
        _dragState = _GraphDragState(
          channels: draggedChannels.isEmpty
              ? {pointHit.series.address}
              : draggedChannels,
          origin: localPosition,
          timeDeltaUnits: 0,
          valueDelta: 0.0,
        );
      });
      return;
    }

    setState(() {
      if (_isAltPressed()) {
        _dragState = _GraphDragState.pan(origin: localPosition);
      } else {
        _selectionBoxState = _GraphSelectionBoxState(
          origin: localPosition,
          current: localPosition,
        );
      }
    });
  }

  bool _graphSeriesLayerLocked(_GraphSeries series) {
    final state = ref.read(timelinePanelControllerProvider);
    for (final layer in state.layers) {
      if (layer.id == series.address.layerId) {
        return timelineLayerIsEditLocked(state, layer);
      }
    }
    return false;
  }

  void _handlePanUpdate(
    Offset localPosition,
    Offset delta,
    Size size,
    _GraphValueRange range,
    TimelineGraphView graphView,
  ) {
    final tangentDrag = _tangentDragState;
    if (tangentDrag != null) {
      final plot = graphPlotRect(size);
      final anchor = _pointOffset(
        tangentDrag.keyframe.frameTime,
        graphView == TimelineGraphView.speed
            ? tangentDrag.keyframe.outTangentSlope.abs()
            : tangentDrag.keyframe.value,
        plot,
        range,
        ref.read(timelinePanelControllerProvider).pixelsPerFrame,
      );
      final pixelsPerFrame = ref
          .read(timelinePanelControllerProvider)
          .pixelsPerFrame;
      final rawFrameDelta = tangentDrag.draggingInHandle
          ? (anchor.dx - localPosition.dx) / pixelsPerFrame
          : (localPosition.dx - anchor.dx) / pixelsPerFrame;
      final frameDelta = _clampPreviewTangentFrameDelta(
        tangentDrag.series,
        tangentDrag.keyframe,
        draggingInHandle: tangentDrag.draggingInHandle,
        rawFrameDelta: rawFrameDelta,
      );
      final valueDelta =
          (anchor.dy - localPosition.dy) / plot.height * range.span;
      setState(() {
        _tangentDragState = tangentDrag.copyWith(
          previewSlope: tangentDrag.draggingInHandle
              ? -valueDelta / frameDelta
              : valueDelta / frameDelta,
          previewFrameDelta: frameDelta,
        );
      });
      return;
    }

    final dragState = _dragState;
    if (dragState == null) {
      final selectionBoxState = _selectionBoxState;
      if (selectionBoxState == null) {
        return;
      }
      setState(() {
        _selectionBoxState = selectionBoxState.copyWith(current: localPosition);
      });
      return;
    }
    if (dragState.isPan) {
      final valueDelta = -delta.dy / graphPlotRect(size).height * range.span;
      final nextMin = (_manualMin ?? range.min) + valueDelta;
      final nextMax = (_manualMax ?? range.max) + valueDelta;
      _setManualRange(min: nextMin, max: nextMax);
      return;
    }
    final pixelsPerFrame = ref
        .read(timelinePanelControllerProvider)
        .pixelsPerFrame;
    final frameDeltaRaw =
        (localPosition.dx - dragState.origin.dx) / pixelsPerFrame;
    final timeDeltaUnits =
        ref.read(timelineGraphControllerProvider).snapToFrames
        ? frameDeltaRaw.round() * engineAnimationTimeUnitsPerFrame
        : (frameDeltaRaw * engineAnimationTimeUnitsPerFrame).round();
    final valueDelta =
        (dragState.origin.dy - localPosition.dy) /
        graphPlotRect(size).height *
        range.span;
    setState(() {
      _dragState = dragState.copyWith(
        timeDeltaUnits: timeDeltaUnits,
        valueDelta: graphView == TimelineGraphView.speed ? 0.0 : valueDelta,
      );
    });
  }

  void _handlePanEnd(
    List<_GraphSeries> series,
    Size size,
    _GraphValueRange range,
  ) {
    final tangentDrag = _tangentDragState;
    if (tangentDrag != null) {
      unawaited(_commitTangentDrag(tangentDrag));
      return;
    }

    final dragState = _dragState;
    if (_selectionBoxState != null) {
      // A tiny marquee is an empty click. Match the dope-sheet behavior:
      // clear keyframe selection, but keep graph property focus.
      final box = _selectionBoxState!;
      final dragDistance = (box.current - box.origin).distance;
      if (dragDistance < 4.0) {
        _applyGraphSelection(const <TimelineKeyframeSelection>{});
        _clearLocalDragState();
        return;
      }
      final selection = _selectionFromRect(series, size, range);
      _applyGraphSelection(selection);
      _clearLocalDragState();
      return;
    }
    if (dragState == null || dragState.isPan) {
      _clearLocalDragState();
      return;
    }
    if (dragState.timeDeltaUnits == 0 && dragState.valueDelta.abs() < 0.0001) {
      _clearLocalDragState();
      return;
    }
    final valueDeltas = {
      for (final channel in dragState.channels) channel: dragState.valueDelta,
    };
    unawaited(
      ref
          .read(timelineGraphControllerProvider.notifier)
          .applyGraphEdit(
            TimelineGraphEditTransaction(
              selection: ref.read(timelineSelectionControllerProvider),
              operation: TimelineGraphMoveOperation(
                valueDeltaByChannel: valueDeltas,
                timeDeltaUnits: dragState.timeDeltaUnits,
              ),
            ),
          ),
    );
    _clearLocalDragState();
  }

  Future<void> _commitTangentDrag(_GraphTangentDragState tangentDrag) async {
    final current = tangentDrag.keyframe;
    final aligned =
        current.inTangentMode == EngineAnimationTangentMode.continuous ||
        current.outTangentMode == EngineAnimationTangentMode.continuous;
    final draggedMode = tangentDrag.draggingInHandle
        ? current.inTangentMode
        : current.outTangentMode;
    final nextMode = draggedMode == EngineAnimationTangentMode.continuous
        ? EngineAnimationTangentMode.continuous
        : EngineAnimationTangentMode.manual;
    final nextInMode = aligned
        ? EngineAnimationTangentMode.continuous
        : tangentDrag.draggingInHandle
        ? nextMode
        : current.inTangentMode;
    final nextOutMode = aligned
        ? EngineAnimationTangentMode.continuous
        : tangentDrag.draggingInHandle
        ? current.outTangentMode
        : nextMode;
    await ref
        .read(timelineGraphControllerProvider.notifier)
        .applyGraphEdit(
          TimelineGraphEditTransaction(
            selection: ref.read(timelineSelectionControllerProvider),
            operation: TimelineGraphTangentWriteOperation(
              channelAddress: tangentDrag.series.address,
              timeUnits: current.timeUnits,
              inTangentMode: nextInMode,
              outTangentMode: nextOutMode,
              inTangentSlope: tangentDrag.draggingInHandle || aligned
                  ? tangentDrag.previewSlope
                  : current.inTangentSlope,
              outTangentSlope: !tangentDrag.draggingInHandle || aligned
                  ? tangentDrag.previewSlope
                  : current.outTangentSlope,
              inTangentFrameDelta: tangentDrag.draggingInHandle
                  ? tangentDrag.previewFrameDelta
                  : current.inTangentFrameDelta,
              outTangentFrameDelta: tangentDrag.draggingInHandle
                  ? current.outTangentFrameDelta
                  : tangentDrag.previewFrameDelta,
            ),
          ),
        );
    if (!mounted || _tangentDragState != tangentDrag) {
      return;
    }
    _clearLocalDragState();
  }

  void _clearLocalDragState() {
    if (_dragState == null &&
        _tangentDragState == null &&
        _selectionBoxState == null) {
      return;
    }
    setState(() {
      _dragState = null;
      _tangentDragState = null;
      _selectionBoxState = null;
    });
  }

  Set<TimelineKeyframeSelection> _selectionFromRect(
    List<_GraphSeries> series,
    Size size,
    _GraphValueRange range,
  ) {
    final selectionBoxState = _selectionBoxState;
    if (selectionBoxState == null) {
      return const <TimelineKeyframeSelection>{};
    }
    final rect = selectionBoxState.rect;
    final plot = graphPlotRect(size);
    final selected = <TimelineKeyframeSelection>{};
    final graphView = ref.read(timelineGraphControllerProvider).view;
    final pixelsPerFrame = ref
        .read(timelinePanelControllerProvider)
        .pixelsPerFrame;
    for (final entry in series) {
      for (final keyframe in entry.keyframes) {
        final point = _pointOffset(
          keyframe.frameTime,
          graphView == TimelineGraphView.speed
              ? keyframe.outTangentSlope.abs()
              : keyframe.value,
          plot,
          range,
          pixelsPerFrame,
        );
        if (!rect.inflate(_graphPointRadius).contains(point)) {
          continue;
        }
        selected.add(
          TimelineKeyframeSelection(
            layerId: entry.address.layerId,
            propertyId: entry.address.propertyId,
            timeUnits: keyframe.timeUnits,
          ),
        );
      }
    }
    return selected;
  }

  void _applyGraphSelection(Set<TimelineKeyframeSelection> selection) {
    final currentState = ref.read(timelineSelectionControllerProvider);
    if (selection.isEmpty) {
      if (_isControlPressed()) {
        return;
      }
      ref
          .read(timelineSelectionControllerProvider.notifier)
          .restoreState(
            currentState.copyWith(
              selectedKeyframes: const {},
              keyframeAnchor: () => null,
            ),
          );
      return;
    }
    final current = currentState.selectedKeyframes;
    ref
        .read(timelineSelectionControllerProvider.notifier)
        .replaceSelectedKeyframes(
          _isControlPressed() ? {...current, ...selection} : selection,
          anchor: selection.isEmpty ? null : selection.first,
        );
  }

  _GraphPointHit? _pointHitTest(
    Offset localPosition,
    Size size,
    List<_GraphSeries> series,
    _GraphValueRange range,
    Set<_GraphSelectionKey> selectedFrames,
  ) {
    final plot = graphPlotRect(size);
    _GraphPointHit? best;
    var bestDistance = _graphPointHitRadius;
    for (final entry in series) {
      for (final keyframe in entry.keyframes) {
        final selectionKey = _GraphSelectionKey(
          layerId: entry.address.layerId,
          propertyId: entry.address.propertyId,
          timeUnits: keyframe.timeUnits,
        );
        final preview = _previewPoint(
          entry,
          keyframe,
          plot,
          range,
          selectedFrames.contains(selectionKey),
        );
        final distance = (preview - localPosition).distance;
        if (distance < bestDistance) {
          best = _GraphPointHit(series: entry, keyframe: keyframe);
          bestDistance = distance;
        }
      }
    }
    return best;
  }

  _GraphTangentHit? _tangentHitTest(
    Offset localPosition,
    Size size,
    List<_GraphSeries> series,
    _GraphValueRange range,
    Set<_GraphSelectionKey> selectedFrames,
  ) {
    final plot = graphPlotRect(size);
    for (final entry in series) {
      for (final keyframe in entry.keyframes) {
        final selectionKey = _GraphSelectionKey(
          layerId: entry.address.layerId,
          propertyId: entry.address.propertyId,
          timeUnits: keyframe.timeUnits,
        );
        if (!selectedFrames.contains(selectionKey) ||
            !_supportsTangents(keyframe.interpolation)) {
          continue;
        }
        final point = _pointOffset(
          keyframe.frameTime,
          keyframe.value,
          plot,
          range,
          ref.read(timelinePanelControllerProvider).pixelsPerFrame,
        );
        for (final draggingInHandle in [true, false]) {
          final handle = _tangentHandleOffset(
            point: point,
            slope: draggingInHandle
                ? keyframe.inTangentSlope
                : keyframe.outTangentSlope,
            frameDelta: _keyframeTangentFrameDelta(
              entry,
              keyframe,
              draggingInHandle: draggingInHandle,
            ),
            draggingInHandle: draggingInHandle,
            pixelsPerFrame: ref
                .read(timelinePanelControllerProvider)
                .pixelsPerFrame,
            valueRange: range,
            plotHeight: plot.height,
          );
          if ((handle - localPosition).distance <= _graphPointHitRadius) {
            return _GraphTangentHit(
              series: entry,
              keyframe: keyframe,
              draggingInHandle: draggingInHandle,
            );
          }
        }
      }
    }
    return null;
  }

  Offset _previewPoint(
    _GraphSeries entry,
    EngineAnimationKeyframeSnapshot keyframe,
    Rect plot,
    _GraphValueRange range,
    bool selected,
  ) {
    final dragState = _dragState;
    final timeDeltaUnits =
        selected &&
            dragState != null &&
            dragState.channels.contains(entry.address)
        ? dragState.timeDeltaUnits
        : 0;
    final valueDelta =
        selected &&
            dragState != null &&
            dragState.channels.contains(entry.address)
        ? dragState.valueDelta
        : 0.0;
    return _pointOffset(
      keyframe.frameTime + timeDeltaUnits / engineAnimationTimeUnitsPerFrame,
      keyframe.value + valueDelta,
      plot,
      range,
      ref.read(timelinePanelControllerProvider).pixelsPerFrame,
    );
  }

  EngineLayerSnapshot _layerForGraphSeries(_GraphSeries series) {
    return ref
        .read(timelinePanelControllerProvider)
        .layers
        .firstWhere((layer) => layer.id == series.address.layerId);
  }
}

class _TimelineGraphPainter extends CustomPainter {
  const _TimelineGraphPainter({
    required this.colors,
    required this.graphView,
    required this.series,
    required this.activeChannel,
    required this.range,
    required this.pixelsPerFrame,
    required this.selectedFrames,
    required this.dragState,
    required this.tangentDragState,
    required this.selectionBoxState,
  });

  final ColorScheme colors;
  final TimelineGraphView graphView;
  final List<_GraphSeries> series;
  final TimelineGraphChannelAddress? activeChannel;
  final _GraphValueRange range;
  final double pixelsPerFrame;
  final Set<_GraphSelectionKey> selectedFrames;
  final _GraphDragState? dragState;
  final _GraphTangentDragState? tangentDragState;
  final _GraphSelectionBoxState? selectionBoxState;

  @override
  void paint(Canvas canvas, Size size) {
    final plot = graphPlotRect(size);
    final border = Paint()
      ..color = colors.border
      ..style = PaintingStyle.stroke;
    final grid = Paint()
      ..color = colors.border.withValues(alpha: 0.42)
      ..style = PaintingStyle.stroke
      ..strokeWidth = 1;
    final bg = Paint()
      ..color = colors.trackItem.withValues(alpha: 0.35)
      ..style = PaintingStyle.fill;
    canvas.drawRect(plot, bg);
    for (var step = 1; step < 4; step += 1) {
      final y = plot.top + plot.height * step / 4;
      canvas.drawLine(Offset(plot.left, y), Offset(plot.right, y), grid);
    }
    if (graphView == TimelineGraphView.value &&
        range.min < 0 &&
        range.max > 0) {
      final zeroY = _pointOffset(0, 0, plot, range, pixelsPerFrame).dy;
      final zeroLine = Paint()
        ..color = colors.primary.withValues(alpha: 0.35)
        ..style = PaintingStyle.stroke
        ..strokeWidth = 1;
      canvas.drawLine(
        Offset(plot.left, zeroY),
        Offset(plot.right, zeroY),
        zeroLine,
      );
    }
    canvas.drawRect(plot, border);

    for (final entry in series) {
      _paintSeries(canvas, plot, entry);
    }
    final selectionBox = selectionBoxState;
    if (selectionBox != null) {
      final fill = Paint()
        ..color = colors.primary.withValues(alpha: 0.12)
        ..style = PaintingStyle.fill;
      final stroke = Paint()
        ..color = colors.primary
        ..style = PaintingStyle.stroke
        ..strokeWidth = 1;
      canvas.drawRect(selectionBox.rect, fill);
      canvas.drawRect(selectionBox.rect, stroke);
    }
  }

  void _paintSeries(Canvas canvas, Rect plot, _GraphSeries entry) {
    if (entry.keyframes.isEmpty) {
      return;
    }
    final active = activeChannel == null || activeChannel == entry.address;
    final curve = Paint()
      ..color = active ? entry.color : entry.color.withValues(alpha: 0.42)
      ..style = PaintingStyle.stroke
      ..strokeWidth = active ? 2.4 : 1.5
      ..strokeCap = StrokeCap.round;

    if (graphView == TimelineGraphView.value) {
      _paintValueCurve(canvas, plot, entry, curve);
    } else {
      _paintSpeedCurve(canvas, plot, entry, curve);
    }

    for (final keyframe in entry.keyframes) {
      final preview = _previewKeyframe(entry, keyframe);
      final selected = selectedFrames.contains(
        _GraphSelectionKey(
          layerId: entry.address.layerId,
          propertyId: entry.address.propertyId,
          timeUnits: keyframe.timeUnits,
        ),
      );
      // Dot y matches the curve at the keyframe: the sampled value in value
      // view, the speed of the incoming segment (or 0 for first/hold) in
      // speed view. This keeps dots visually anchored to the curve.
      final dotY = graphView == TimelineGraphView.speed
          ? _keyframeIncomingSpeed(entry, keyframe)
          : preview.value;
      final point = _pointOffset(
        preview.frameTime,
        dotY,
        plot,
        range,
        pixelsPerFrame,
      );
      if (graphView == TimelineGraphView.value &&
          selected &&
          _supportsTangents(preview.interpolation)) {
        _paintTangentHandles(canvas, plot, point, entry, preview, entry.color);
      }
      final fill = Paint()
        ..color = selected
            ? const Color(0xFFFFFFFF)
            : active
            ? entry.color
            : entry.color.withValues(alpha: 0.55)
        ..style = PaintingStyle.fill;
      final stroke = Paint()
        ..color = active ? entry.color : entry.color.withValues(alpha: 0.65)
        ..style = PaintingStyle.stroke
        ..strokeWidth = selected ? 2 : 1.4;
      canvas.drawCircle(
        point,
        selected ? _graphSelectedPointRadius : _graphPointRadius,
        fill,
      );
      canvas.drawCircle(
        point,
        selected ? _graphSelectedPointRadius : _graphPointRadius,
        stroke,
      );
    }
  }

  void _paintValueCurve(
    Canvas canvas,
    Rect plot,
    _GraphSeries entry,
    Paint curve,
  ) {
    final path = Path();
    final first = _previewPoint(entry, entry.keyframes.first, plot);
    path.moveTo(first.dx, first.dy);
    for (var index = 0; index < entry.keyframes.length - 1; index += 1) {
      final current = _previewKeyframe(entry, entry.keyframes[index]);
      final next = _previewKeyframe(entry, entry.keyframes[index + 1]);
      if (current.interpolation == EngineAnimationInterpolationMode.hold) {
        final holdPoint = _pointOffset(
          next.frameTime,
          current.value,
          plot,
          range,
          pixelsPerFrame,
        );
        final nextPoint = _pointOffset(
          next.frameTime,
          next.value,
          plot,
          range,
          pixelsPerFrame,
        );
        path.lineTo(holdPoint.dx, holdPoint.dy);
        path.lineTo(nextPoint.dx, nextPoint.dy);
      } else if (current.interpolation ==
          EngineAnimationInterpolationMode.linear) {
        final nextPoint = _pointOffset(
          next.frameTime,
          next.value,
          plot,
          range,
          pixelsPerFrame,
        );
        path.lineTo(nextPoint.dx, nextPoint.dy);
      } else {
        final geometry = timelineBezierSegmentGeometry(current, next);
        final outHandle = _pointOffset(
          current.frameTime + geometry.outFrameDelta,
          current.value + current.outTangentSlope * geometry.outFrameDelta,
          plot,
          range,
          pixelsPerFrame,
        );
        final inHandle = _pointOffset(
          next.frameTime - geometry.inFrameDelta,
          next.value - next.inTangentSlope * geometry.inFrameDelta,
          plot,
          range,
          pixelsPerFrame,
        );
        final nextPoint = _pointOffset(
          next.frameTime,
          next.value,
          plot,
          range,
          pixelsPerFrame,
        );
        path.cubicTo(
          outHandle.dx,
          outHandle.dy,
          inHandle.dx,
          inHandle.dy,
          nextPoint.dx,
          nextPoint.dy,
        );
      }
    }
    canvas.drawPath(path, curve);
  }

  void _paintSpeedCurve(
    Canvas canvas,
    Rect plot,
    _GraphSeries entry,
    Paint curve,
  ) {
    // Speed graph is a step function: the speed within a segment is the
    // slope of the segment (constant for hold/linear; shown as the average
    // for bezier). At each keyframe boundary, the speed jumps to the next
    // segment's speed, producing a vertical line.
    final keyframes = entry.keyframes;
    if (keyframes.length < 2) {
      return;
    }
    final path = Path();
    var lastSpeed = _keyframeIncomingSpeed(entry, keyframes.first);
    final first = _previewKeyframe(entry, keyframes.first);
    final firstPoint = _pointOffset(
      first.frameTime,
      lastSpeed,
      plot,
      range,
      pixelsPerFrame,
    );
    path.moveTo(firstPoint.dx, firstPoint.dy);
    for (var index = 0; index < keyframes.length - 1; index += 1) {
      final current = _previewKeyframe(entry, keyframes[index]);
      final next = _previewKeyframe(entry, keyframes[index + 1]);
      // Hold the current speed until the next keyframe boundary.
      final currentPoint = _pointOffset(
        current.frameTime,
        lastSpeed,
        plot,
        range,
        pixelsPerFrame,
      );
      if (index > 0) {
        path.lineTo(currentPoint.dx, currentPoint.dy);
      }
      // Compute the next segment's speed (slope of value change between
      // current and next keyframes). For hold interpolation, the segment
      // speed is 0 because the value doesn't change.
      final nextSpeed = timelineEvaluateBezierSegmentSpeed(
        current,
        next,
        (current.frameTime + next.frameTime) / 2,
      ).abs();
      final nextPoint = _pointOffset(
        next.frameTime,
        nextSpeed,
        plot,
        range,
        pixelsPerFrame,
      );
      // Vertical jump at the keyframe boundary.
      path.lineTo(nextPoint.dx, currentPoint.dy);
      path.lineTo(nextPoint.dx, nextPoint.dy);
      lastSpeed = nextSpeed;
    }
    canvas.drawPath(path, curve);
  }

  double _keyframeIncomingSpeed(
    _GraphSeries entry,
    EngineAnimationKeyframeSnapshot keyframe,
  ) {
    final keyframes = entry.keyframes;
    final index = keyframes.indexOf(keyframe);
    if (index <= 0) {
      return 0.0;
    }
    final previous = keyframes[index - 1];
    return timelineEvaluateBezierSegmentSpeed(
      previous,
      keyframe,
      (previous.frameTime + keyframe.frameTime) / 2,
    ).abs();
  }

  void _paintTangentHandles(
    Canvas canvas,
    Rect plot,
    Offset point,
    _GraphSeries entry,
    EngineAnimationKeyframeSnapshot keyframe,
    Color color,
  ) {
    final handlePaint = Paint()
      ..color = color.withValues(alpha: 0.6)
      ..style = PaintingStyle.stroke
      ..strokeWidth = 1;
    for (final draggingInHandle in [true, false]) {
      final dragging =
          tangentDragState != null &&
          tangentDragState!.series.address ==
              TimelineGraphChannelAddress(
                layerId: keyframe.layerId,
                propertyId: _propertyIdForKeyframe(keyframe),
                componentIndex: keyframe.componentIndex,
              ) &&
          tangentDragState!.keyframe.timeUnits == keyframe.timeUnits &&
          tangentDragState!.draggingInHandle == draggingInHandle;
      final slope = dragging
          ? tangentDragState!.previewSlope
          : draggingInHandle
          ? keyframe.inTangentSlope
          : keyframe.outTangentSlope;
      final frameDelta = dragging
          ? tangentDragState!.previewFrameDelta
          : _keyframeTangentFrameDelta(
              entry,
              keyframe,
              draggingInHandle: draggingInHandle,
            );
      final handle = _tangentHandleOffset(
        point: point,
        slope: slope,
        frameDelta: frameDelta,
        draggingInHandle: draggingInHandle,
        pixelsPerFrame: pixelsPerFrame,
        valueRange: range,
        plotHeight: plot.height,
      );
      canvas.drawLine(point, handle, handlePaint);
      final knob = Paint()
        ..color = color
        ..style = PaintingStyle.fill;
      canvas.drawCircle(handle, 3.5, knob);
    }
  }

  EngineAnimationKeyframeSnapshot _previewKeyframe(
    _GraphSeries entry,
    EngineAnimationKeyframeSnapshot keyframe,
  ) {
    final selected = selectedFrames.contains(
      _GraphSelectionKey(
        layerId: entry.address.layerId,
        propertyId: entry.address.propertyId,
        timeUnits: keyframe.timeUnits,
      ),
    );
    if (!selected ||
        dragState == null ||
        !dragState!.channels.contains(entry.address)) {
      final tangentDrag = tangentDragState;
      if (tangentDrag == null ||
          tangentDrag.series.address != entry.address ||
          tangentDrag.keyframe.timeUnits != keyframe.timeUnits) {
        return keyframe;
      }
      final aligned =
          keyframe.inTangentMode == EngineAnimationTangentMode.continuous ||
          keyframe.outTangentMode == EngineAnimationTangentMode.continuous;
      final draggedMode = tangentDrag.draggingInHandle
          ? keyframe.inTangentMode
          : keyframe.outTangentMode;
      final previewMode = draggedMode == EngineAnimationTangentMode.continuous
          ? EngineAnimationTangentMode.continuous
          : EngineAnimationTangentMode.manual;
      return EngineAnimationKeyframeSnapshot(
        compositionId: keyframe.compositionId,
        layerId: keyframe.layerId,
        domain: keyframe.domain,
        slotIndex: keyframe.slotIndex,
        componentIndex: keyframe.componentIndex,
        timeUnits: keyframe.timeUnits,
        value: keyframe.value,
        interpolation: EngineAnimationInterpolationMode.manualBezier,
        inTangentMode: aligned
            ? EngineAnimationTangentMode.continuous
            : tangentDrag.draggingInHandle
            ? previewMode
            : keyframe.inTangentMode,
        outTangentMode: aligned
            ? EngineAnimationTangentMode.continuous
            : tangentDrag.draggingInHandle
            ? keyframe.outTangentMode
            : previewMode,
        inTangentSlope: tangentDrag.draggingInHandle || aligned
            ? tangentDrag.previewSlope
            : keyframe.inTangentSlope,
        outTangentSlope: !tangentDrag.draggingInHandle || aligned
            ? tangentDrag.previewSlope
            : keyframe.outTangentSlope,
        inTangentFrameDelta: tangentDrag.draggingInHandle
            ? tangentDrag.previewFrameDelta
            : keyframe.inTangentFrameDelta,
        outTangentFrameDelta: tangentDrag.draggingInHandle
            ? keyframe.outTangentFrameDelta
            : tangentDrag.previewFrameDelta,
      );
    }
    return EngineAnimationKeyframeSnapshot(
      compositionId: keyframe.compositionId,
      layerId: keyframe.layerId,
      domain: keyframe.domain,
      slotIndex: keyframe.slotIndex,
      componentIndex: keyframe.componentIndex,
      timeUnits: keyframe.timeUnits + dragState!.timeDeltaUnits,
      value: keyframe.value + dragState!.valueDelta,
      interpolation: keyframe.interpolation,
      inTangentMode: keyframe.inTangentMode,
      outTangentMode: keyframe.outTangentMode,
      inTangentSlope: keyframe.inTangentSlope,
      outTangentSlope: keyframe.outTangentSlope,
      inTangentFrameDelta: keyframe.inTangentFrameDelta,
      outTangentFrameDelta: keyframe.outTangentFrameDelta,
    );
  }

  Offset _previewPoint(
    _GraphSeries entry,
    EngineAnimationKeyframeSnapshot keyframe,
    Rect plot,
  ) {
    final preview = _previewKeyframe(entry, keyframe);
    return _pointOffset(
      preview.frameTime,
      preview.value,
      plot,
      range,
      pixelsPerFrame,
    );
  }

  @override
  bool shouldRepaint(covariant _TimelineGraphPainter oldDelegate) {
    return oldDelegate.graphView != graphView ||
        oldDelegate.series != series ||
        oldDelegate.activeChannel != activeChannel ||
        oldDelegate.range != range ||
        oldDelegate.colors != colors ||
        oldDelegate.pixelsPerFrame != pixelsPerFrame ||
        oldDelegate.selectedFrames != selectedFrames ||
        oldDelegate.dragState != dragState ||
        oldDelegate.tangentDragState != tangentDragState ||
        oldDelegate.selectionBoxState != selectionBoxState;
  }
}

class _GraphSeries {
  const _GraphSeries({
    required this.address,
    required this.color,
    required this.label,
    required this.keyframes,
  });

  final TimelineGraphChannelAddress address;
  final Color color;
  final String label;
  final List<EngineAnimationKeyframeSnapshot> keyframes;
}

/// Internal alias so existing call sites that say `_GraphValueRange` keep
/// compiling without dragging the public `TimelineGraphValueRange` name
/// into every helper signature.
typedef _GraphValueRange = TimelineGraphValueRange;

class _GraphPlotClipper extends CustomClipper<Rect> {
  const _GraphPlotClipper({required this.plot});

  final Rect plot;

  @override
  Rect getClip(Size size) {
    final left = plot.left.clamp(0.0, size.width).toDouble();
    final right = plot.right.clamp(left, size.width).toDouble();
    final top = plot.top.clamp(0.0, size.height).toDouble();
    final bottom = plot.bottom.clamp(top, size.height).toDouble();
    return Rect.fromLTRB(left, top, right, bottom);
  }

  @override
  bool shouldReclip(covariant _GraphPlotClipper oldClipper) {
    return oldClipper.plot != plot;
  }
}

class _GraphSelectionKey {
  const _GraphSelectionKey({
    required this.layerId,
    required this.propertyId,
    required this.timeUnits,
  });

  final int layerId;
  final TimelineAnimatedPropertyId propertyId;
  final int timeUnits;

  @override
  bool operator ==(Object other) {
    return other is _GraphSelectionKey &&
        other.layerId == layerId &&
        other.propertyId == propertyId &&
        other.timeUnits == timeUnits;
  }

  @override
  int get hashCode => Object.hash(layerId, propertyId, timeUnits);
}

class _GraphPointHit {
  const _GraphPointHit({required this.series, required this.keyframe});

  final _GraphSeries series;
  final EngineAnimationKeyframeSnapshot keyframe;
}

class _GraphTangentHit extends _GraphPointHit {
  const _GraphTangentHit({
    required super.series,
    required super.keyframe,
    required this.draggingInHandle,
  });

  final bool draggingInHandle;
}

class _GraphDragState {
  const _GraphDragState({
    required this.channels,
    required this.origin,
    required this.timeDeltaUnits,
    required this.valueDelta,
  }) : isPan = false;

  const _GraphDragState.pan({required this.origin})
    : channels = const {},
      timeDeltaUnits = 0,
      valueDelta = 0,
      isPan = true;

  final Set<TimelineGraphChannelAddress> channels;
  final Offset origin;
  final int timeDeltaUnits;
  final double valueDelta;
  final bool isPan;

  _GraphDragState copyWith({int? timeDeltaUnits, double? valueDelta}) {
    return _GraphDragState(
      channels: channels,
      origin: origin,
      timeDeltaUnits: timeDeltaUnits ?? this.timeDeltaUnits,
      valueDelta: valueDelta ?? this.valueDelta,
    );
  }

  @override
  bool operator ==(Object other) {
    return other is _GraphDragState &&
        other.channels == channels &&
        other.origin == origin &&
        other.timeDeltaUnits == timeDeltaUnits &&
        other.valueDelta == valueDelta &&
        other.isPan == isPan;
  }

  @override
  int get hashCode =>
      Object.hash(channels, origin, timeDeltaUnits, valueDelta, isPan);
}

class _GraphSelectionBoxState {
  const _GraphSelectionBoxState({required this.origin, required this.current});

  final Offset origin;
  final Offset current;

  Rect get rect => Rect.fromPoints(origin, current);

  _GraphSelectionBoxState copyWith({Offset? current}) {
    return _GraphSelectionBoxState(
      origin: origin,
      current: current ?? this.current,
    );
  }

  @override
  bool operator ==(Object other) {
    return other is _GraphSelectionBoxState &&
        other.origin == origin &&
        other.current == current;
  }

  @override
  int get hashCode => Object.hash(origin, current);
}

class _GraphTangentDragState {
  const _GraphTangentDragState({
    required this.series,
    required this.keyframe,
    required this.draggingInHandle,
    required this.previewSlope,
    required this.previewFrameDelta,
  });

  final _GraphSeries series;
  final EngineAnimationKeyframeSnapshot keyframe;
  final bool draggingInHandle;
  final double previewSlope;
  final double previewFrameDelta;

  _GraphTangentDragState copyWith({
    double? previewSlope,
    double? previewFrameDelta,
  }) {
    return _GraphTangentDragState(
      series: series,
      keyframe: keyframe,
      draggingInHandle: draggingInHandle,
      previewSlope: previewSlope ?? this.previewSlope,
      previewFrameDelta: previewFrameDelta ?? this.previewFrameDelta,
    );
  }

  @override
  bool operator ==(Object other) {
    return other is _GraphTangentDragState &&
        other.series == series &&
        other.keyframe == keyframe &&
        other.draggingInHandle == draggingInHandle &&
        other.previewSlope == previewSlope &&
        other.previewFrameDelta == previewFrameDelta;
  }

  @override
  int get hashCode => Object.hash(
    series,
    keyframe,
    draggingInHandle,
    previewSlope,
    previewFrameDelta,
  );
}

Offset _pointOffset(
  double frame,
  double value,
  Rect plot,
  _GraphValueRange range,
  double pixelsPerFrame,
) {
  // Y is intentionally NOT clamped to the plot rect here. Clamping makes
  // off-range points pile up on the top or bottom edge ("sticky" lines
  // bug). The painter and the enclosing ClipRect clip the visual output
  // to the plot rect, so values outside the range render off the plot
  // instead of stacking on its edges.
  //
  // The X axis uses the plot rect's own left edge as the origin for frame 0.
  // The scroller gives graph mode a real leading Y-axis lane, so graph-local
  // coordinates stay positive and still align globally with the ruler.
  final x = plot.left + frame * pixelsPerFrame;
  final y = plot.bottom - ((value - range.min) / range.span) * plot.height;
  return Offset(x, y);
}

bool _supportsTangents(EngineAnimationInterpolationMode interpolation) {
  return interpolation == EngineAnimationInterpolationMode.autoBezier ||
      interpolation == EngineAnimationInterpolationMode.continuousBezier ||
      interpolation == EngineAnimationInterpolationMode.manualBezier;
}

double _keyframeTangentFrameDelta(
  _GraphSeries entry,
  EngineAnimationKeyframeSnapshot keyframe, {
  required bool draggingInHandle,
}) {
  final index = entry.keyframes.indexWhere(
    (candidate) => candidate.timeUnits == keyframe.timeUnits,
  );
  if (index < 0) {
    return draggingInHandle
        ? keyframe.inTangentFrameDelta
        : keyframe.outTangentFrameDelta;
  }
  if (draggingInHandle && index > 0) {
    return timelineBezierSegmentGeometry(
      entry.keyframes[index - 1],
      keyframe,
    ).inFrameDelta;
  }
  if (!draggingInHandle && index + 1 < entry.keyframes.length) {
    return timelineBezierSegmentGeometry(
      keyframe,
      entry.keyframes[index + 1],
    ).outFrameDelta;
  }
  final stored = draggingInHandle
      ? keyframe.inTangentFrameDelta
      : keyframe.outTangentFrameDelta;
  return _normalizeTangentFrameDelta(stored);
}

double _clampPreviewTangentFrameDelta(
  _GraphSeries entry,
  EngineAnimationKeyframeSnapshot keyframe, {
  required bool draggingInHandle,
  required double rawFrameDelta,
}) {
  final index = entry.keyframes.indexWhere(
    (candidate) => candidate.timeUnits == keyframe.timeUnits,
  );
  if (index < 0) {
    return _normalizeTangentFrameDelta(rawFrameDelta);
  }
  if (draggingInHandle && index > 0) {
    final segmentFrameDelta =
        keyframe.frameTime - entry.keyframes[index - 1].frameTime;
    return timelineClampBezierHandleFrameDelta(
      rawFrameDelta,
      segmentFrameDelta,
      minimumFrameDelta: math.min(
        _graphMinimumHandleFrameDelta,
        segmentFrameDelta,
      ),
    );
  }
  if (!draggingInHandle && index + 1 < entry.keyframes.length) {
    final segmentFrameDelta =
        entry.keyframes[index + 1].frameTime - keyframe.frameTime;
    return timelineClampBezierHandleFrameDelta(
      rawFrameDelta,
      segmentFrameDelta,
      minimumFrameDelta: math.min(
        _graphMinimumHandleFrameDelta,
        segmentFrameDelta,
      ),
    );
  }
  return _normalizeTangentFrameDelta(rawFrameDelta);
}

Offset _tangentHandleOffset({
  required Offset point,
  required double slope,
  required double frameDelta,
  required bool draggingInHandle,
  required double pixelsPerFrame,
  required _GraphValueRange valueRange,
  required double plotHeight,
}) {
  final dx =
      (draggingInHandle ? -1 : 1) *
      _normalizeTangentFrameDelta(frameDelta) *
      pixelsPerFrame;
  final yScale = plotHeight / valueRange.span;
  final valueDelta = slope * frameDelta * (draggingInHandle ? -1 : 1);
  return Offset(point.dx + dx, point.dy - (valueDelta * yScale));
}

double _normalizeTangentFrameDelta(double frameDelta) {
  if (frameDelta.abs() >= _graphMinimumHandleFrameDelta) {
    return frameDelta.abs();
  }
  return _graphMinimumHandleFrameDelta;
}

TimelineAnimatedPropertyId _propertyIdForKeyframe(
  EngineAnimationKeyframeSnapshot keyframe,
) {
  return TimelineAnimatedPropertyId.fromKeyframe(keyframe);
}

bool _isShiftPressed() {
  final keys = HardwareKeyboard.instance.logicalKeysPressed;
  return keys.contains(LogicalKeyboardKey.shiftLeft) ||
      keys.contains(LogicalKeyboardKey.shiftRight);
}

bool _isControlPressed() {
  final keys = HardwareKeyboard.instance.logicalKeysPressed;
  return keys.contains(LogicalKeyboardKey.controlLeft) ||
      keys.contains(LogicalKeyboardKey.controlRight);
}

bool _isAltPressed() {
  final keys = HardwareKeyboard.instance.logicalKeysPressed;
  return keys.contains(LogicalKeyboardKey.altLeft) ||
      keys.contains(LogicalKeyboardKey.altRight);
}
