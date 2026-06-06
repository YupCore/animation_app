import 'dart:async';
import 'dart:math' as math;

import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_virtualization.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_command_controls.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter/gestures.dart';
import 'package:flutter/services.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart'
    hide Column, Expanded, IconButton, Row;

const double _graphToolbarHeight = 54;
const double _graphPointHitRadius = 11;
const double _graphPointRadius = 4.5;
const double _graphSelectedPointRadius = 5.5;
const double _graphHandlePixels = 28;
const double _graphPlotPadding = 14;

class TimelineGraphViewport extends ConsumerStatefulWidget {
  const TimelineGraphViewport({required this.contentWidth, super.key});

  final double contentWidth;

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

  @override
  Widget build(BuildContext context) {
    final graphState = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => (
          state.activeLayerId,
          state.layers,
          state.selectedProperty,
          state.selectedKeyframes,
          state.graphView,
          state.graphSelectedOnly,
          state.graphSnapToFrames,
          state.hiddenGraphChannels,
          state.animatedPropertyGroupsByLayerId,
          state.pixelsPerFrame,
        ),
      ),
    );
    final layer = graphState.$2.where((entry) => entry.id == graphState.$1);
    final activeLayer = layer.isEmpty ? null : layer.first;
    final groups = activeLayer == null
        ? const <EngineAnimatedPropertyGroupSnapshot>[]
        : graphState.$9[activeLayer.id] ??
              const <EngineAnimatedPropertyGroupSnapshot>[];
    final series = activeLayer == null
        ? const <_GraphSeries>[]
        : [
            for (final entry in timelineGraphSeries(
              layerId: activeLayer.id,
              groups: groups,
              selectedProperty: graphState.$3,
              selectedKeyframes: graphState.$4,
              selectedOnly: graphState.$6,
              hiddenChannels: graphState.$8,
            ))
              _GraphSeries(
                address: entry.address,
                color: _seriesColor(entry.address),
                label: entry.label,
                keyframes: entry.keyframes,
              ),
          ];

    return DecoratedBox(
      decoration: BoxDecoration(
        color: ColorScheme.of(context).tracksHeader.withValues(alpha: 0.58),
        border: Border(top: BorderSide(color: ColorScheme.of(context).border)),
      ),
      child: Column(
        children: [
          _TimelineGraphToolbar(
            layer: activeLayer,
            series: series,
            graphView: graphState.$5,
            selectedOnly: graphState.$6,
            snapToFrames: graphState.$7,
            hiddenChannels: graphState.$8,
            selectedKeyframes: graphState.$4,
            onFitAll: () => _fitRange(_autoGraphRange(series, graphState.$5)),
            onFitSelection: () =>
                _fitSelection(series, graphState.$4, graphState.$5),
          ),
          Expanded(
            child: LayoutBuilder(
              builder: (context, constraints) {
                final range = _resolvedRange(
                  autoRange: _autoGraphRange(series, graphState.$5),
                );
                final selectedFrames = {
                  for (final selection in graphState.$4)
                    _GraphSelectionKey(
                      layerId: selection.layerId,
                      propertyId: selection.propertyId,
                      timeUnits: selection.timeUnits,
                    ),
                };
                return Listener(
                  behavior: HitTestBehavior.opaque,
                  onPointerSignal: (event) {
                    if (event is PointerScrollEvent) {
                      _zoomRange(
                        range,
                        event.scrollDelta.dy < 0 ? 0.9 : 1 / 0.9,
                      );
                    }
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
                      graphState.$5,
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
                      graphState.$5,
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
                    child: CustomPaint(
                      painter: _TimelineGraphPainter(
                        colors: ColorScheme.of(context),
                        graphView: graphState.$5,
                        series: series,
                        range: range,
                        pixelsPerFrame: graphState.$10,
                        selectedFrames: selectedFrames,
                        dragState: _dragState,
                        tangentDragState: _tangentDragState,
                        selectionBoxState: _selectionBoxState,
                      ),
                      child: series.isEmpty
                          ? Center(
                              child: Text(
                                activeLayer == null
                                    ? 'Select a layer to edit curves.'
                                    : 'No animated channels visible in graph editor.',
                              ).small.muted,
                            )
                          : const SizedBox.expand(),
                    ),
                  ),
                );
              },
            ),
          ),
        ],
      ),
    );
  }

  _GraphValueRange _autoGraphRange(
    List<_GraphSeries> series,
    TimelineGraphView graphView,
  ) {
    if (series.isEmpty) {
      return const _GraphValueRange(min: -1, max: 1);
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
      return const _GraphValueRange(min: -1, max: 1);
    }
    if ((maxValue - minValue).abs() < 0.001) {
      final pad = maxValue.abs() < 1 ? 1.0 : maxValue.abs() * 0.2;
      return _GraphValueRange(min: minValue - pad, max: maxValue + pad);
    }
    final pad = (maxValue - minValue) * 0.12;
    return _GraphValueRange(min: minValue - pad, max: maxValue + pad);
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
        yield _segmentSpeed(current, next, t).abs();
      }
    }
  }

  _GraphValueRange _resolvedRange({required _GraphValueRange autoRange}) {
    final minValue = _manualMin;
    final maxValue = _manualMax;
    if (minValue == null || maxValue == null || minValue >= maxValue) {
      return autoRange;
    }
    return _GraphValueRange(min: minValue, max: maxValue);
  }

  void _fitRange(_GraphValueRange range) {
    setState(() {
      _manualMin = range.min;
      _manualMax = range.max;
    });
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
    _fitRange(_GraphValueRange(min: minValue - pad, max: maxValue + pad));
  }

  void _zoomRange(_GraphValueRange range, double factor) {
    final center = (range.min + range.max) / 2;
    final halfSpan = (range.max - range.min) * factor / 2;
    setState(() {
      _manualMin = center - halfSpan;
      _manualMax = center + halfSpan;
    });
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
      setState(() {
        _tangentDragState = _GraphTangentDragState(
          series: tangentHit.series,
          keyframe: tangentHit.keyframe,
          draggingInHandle: tangentHit.draggingInHandle,
          previewSlope: tangentHit.draggingInHandle
              ? tangentHit.keyframe.inTangentSlope
              : tangentHit.keyframe.outTangentSlope,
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
      final selectionKey = _GraphSelectionKey(
        layerId: pointHit.series.address.layerId,
        propertyId: pointHit.series.address.propertyId,
        timeUnits: pointHit.keyframe.timeUnits,
      );
      unawaited(
        ref
            .read(timelinePanelControllerProvider.notifier)
            .selectKeyframe(
              layer: _layerForGraphSeries(pointHit.series),
              propertyId: pointHit.series.address.propertyId,
              timeUnits: pointHit.keyframe.timeUnits,
              toggle: _isControlPressed(),
              range: _isShiftPressed(),
            ),
      );
      if (!selectedFrames.contains(selectionKey)) {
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

  void _handlePanUpdate(
    Offset localPosition,
    Offset delta,
    Size size,
    _GraphValueRange range,
    TimelineGraphView graphView,
  ) {
    final tangentDrag = _tangentDragState;
    if (tangentDrag != null) {
      final plot = _graphPlotRect(size);
      final anchor = _pointOffset(
        tangentDrag.keyframe.frameTime,
        graphView == TimelineGraphView.speed
            ? tangentDrag.keyframe.outTangentSlope.abs()
            : tangentDrag.keyframe.value,
        plot,
        range,
        ref.read(timelinePanelControllerProvider).pixelsPerFrame,
      );
      final frameDelta = math.max(
        0.2,
        (localPosition.dx - anchor.dx).abs() /
            ref.read(timelinePanelControllerProvider).pixelsPerFrame,
      );
      final valueDelta =
          (anchor.dy - localPosition.dy) / plot.height * range.span;
      setState(() {
        _tangentDragState = tangentDrag.copyWith(
          previewSlope: valueDelta / frameDelta,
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
      final valueDelta = -delta.dy / _graphPlotRect(size).height * range.span;
      setState(() {
        _manualMin = (_manualMin ?? range.min) + valueDelta;
        _manualMax = (_manualMax ?? range.max) + valueDelta;
      });
      return;
    }
    final pixelsPerFrame = ref
        .read(timelinePanelControllerProvider)
        .pixelsPerFrame;
    final frameDeltaRaw =
        (localPosition.dx - dragState.origin.dx) / pixelsPerFrame;
    final timeDeltaUnits =
        ref.read(timelinePanelControllerProvider).graphSnapToFrames
        ? frameDeltaRaw.round() * engineAnimationTimeUnitsPerFrame
        : (frameDeltaRaw * engineAnimationTimeUnitsPerFrame).round();
    final valueDelta =
        (dragState.origin.dy - localPosition.dy) /
        _graphPlotRect(size).height *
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
      final current = tangentDrag.keyframe;
      final nextSlope = tangentDrag.previewSlope;
      unawaited(
        ref
            .read(timelinePanelControllerProvider.notifier)
            .setGraphKeyframeTangents(
              channelAddress: tangentDrag.series.address,
              timeUnits: current.timeUnits,
              inTangentMode: tangentDrag.draggingInHandle
                  ? EngineAnimationTangentMode.manual
                  : current.inTangentMode,
              outTangentMode: tangentDrag.draggingInHandle
                  ? current.outTangentMode
                  : EngineAnimationTangentMode.manual,
              inTangentSlope: tangentDrag.draggingInHandle
                  ? nextSlope
                  : current.inTangentSlope,
              outTangentSlope: tangentDrag.draggingInHandle
                  ? current.outTangentSlope
                  : nextSlope,
            ),
      );
      _clearLocalDragState();
      return;
    }

    final dragState = _dragState;
    if (_selectionBoxState != null) {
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
          .read(timelinePanelControllerProvider.notifier)
          .transformSelectedGraphKeyframes(
            valueDeltaByChannel: valueDeltas,
            timeDeltaUnits: dragState.timeDeltaUnits,
          ),
    );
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
    final plot = _graphPlotRect(size);
    final selected = <TimelineKeyframeSelection>{};
    final graphView = ref.read(timelinePanelControllerProvider).graphView;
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
    final current = ref.read(timelinePanelControllerProvider).selectedKeyframes;
    ref
        .read(timelinePanelControllerProvider.notifier)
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
    final plot = _graphPlotRect(size);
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
    final plot = _graphPlotRect(size);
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

  Rect _graphPlotRect(Size size) {
    return Rect.fromLTWH(
      _graphPlotPadding,
      _graphPlotPadding,
      math.max(0, size.width - (_graphPlotPadding * 2)),
      math.max(0, size.height - (_graphPlotPadding * 2)),
    );
  }

  EngineLayerSnapshot _layerForGraphSeries(_GraphSeries series) {
    return ref
        .read(timelinePanelControllerProvider)
        .layers
        .firstWhere((layer) => layer.id == series.address.layerId);
  }
}

class _TimelineGraphToolbar extends ConsumerWidget {
  const _TimelineGraphToolbar({
    required this.layer,
    required this.series,
    required this.graphView,
    required this.selectedOnly,
    required this.snapToFrames,
    required this.hiddenChannels,
    required this.selectedKeyframes,
    required this.onFitAll,
    required this.onFitSelection,
  });

  final EngineLayerSnapshot? layer;
  final List<_GraphSeries> series;
  final TimelineGraphView graphView;
  final bool selectedOnly;
  final bool snapToFrames;
  final Set<TimelineGraphChannelAddress> hiddenChannels;
  final Set<TimelineKeyframeSelection> selectedKeyframes;
  final VoidCallback onFitAll;
  final VoidCallback onFitSelection;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final controller = ref.read(timelinePanelControllerProvider.notifier);
    final firstSelected = _selectedReadout(series, selectedKeyframes);
    return SizedBox(
      height: _graphToolbarHeight,
      child: Padding(
        padding: const EdgeInsets.fromLTRB(8, 6, 8, 4),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          children: [
            Row(
              children: [
                TimelineCommandGroup(
                  label: 'Graph',
                  children: [
                    TimelineModeButton(
                      label: 'Value',
                      selected: graphView == TimelineGraphView.value,
                      enabled: true,
                      onTap: () async =>
                          controller.setGraphView(TimelineGraphView.value),
                    ),
                    TimelineModeButton(
                      label: 'Speed',
                      selected: graphView == TimelineGraphView.speed,
                      enabled: true,
                      onTap: () async =>
                          controller.setGraphView(TimelineGraphView.speed),
                    ),
                    TimelineModeButton(
                      label: selectedOnly ? 'Selected' : 'Layer',
                      selected: selectedOnly,
                      enabled: layer != null,
                      onTap: () async =>
                          controller.setGraphSelectedOnly(!selectedOnly),
                    ),
                    TimelineModeButton(
                      label: snapToFrames ? 'Snap' : 'Free',
                      selected: snapToFrames,
                      enabled: true,
                      onTap: () async =>
                          controller.setGraphSnapToFrames(!snapToFrames),
                    ),
                  ],
                ),
                TimelineCommandGroup(
                  label: 'Fit',
                  children: [
                    TimelineTinyButton(
                      label: 'All',
                      enabled: series.isNotEmpty,
                      selected: false,
                      onTap: onFitAll,
                    ),
                    TimelineTinyButton(
                      label: 'Sel',
                      enabled: selectedKeyframes.isNotEmpty,
                      selected: false,
                      onTap: onFitSelection,
                    ),
                  ],
                ),
                TimelineCommandGroup(
                  label: 'Interp',
                  children: [
                    for (final preset
                        in TimelineGraphInterpolationPreset.values)
                      TimelineTinyButton(
                        label: _presetLabel(preset),
                        enabled: selectedKeyframes.isNotEmpty,
                        selected: false,
                        onTap: () => unawaited(
                          controller
                              .applyInterpolationPresetToSelectedKeyframes(
                                preset,
                              ),
                        ),
                      ),
                  ],
                ),
                const Spacer(),
                if (firstSelected != null) Text(firstSelected).xSmall.muted,
              ],
            ),
            if (series.isNotEmpty)
              SingleChildScrollView(
                scrollDirection: Axis.horizontal,
                child: Row(
                  children: [
                    for (final entry in series)
                      Padding(
                        padding: const EdgeInsets.only(right: 2),
                        child: TimelineModeButton(
                          label: entry.address.componentLabel,
                          selected: !hiddenChannels.contains(entry.address),
                          enabled: true,
                          onTap: () async => controller
                              .toggleGraphChannelVisibility(entry.address),
                        ),
                      ),
                    if (series.length > 1)
                      TimelineTinyButton(
                        label: 'Show All',
                        enabled: true,
                        selected: false,
                        onTap: controller.showAllGraphChannels,
                      ),
                  ],
                ),
              ),
          ],
        ),
      ),
    );
  }

  String? _selectedReadout(
    List<_GraphSeries> series,
    Set<TimelineKeyframeSelection> selectedKeyframes,
  ) {
    for (final entry in series) {
      for (final keyframe in entry.keyframes) {
        if (selectedKeyframes.contains(
          TimelineKeyframeSelection(
            layerId: entry.address.layerId,
            propertyId: entry.address.propertyId,
            timeUnits: keyframe.timeUnits,
          ),
        )) {
          return '${entry.label}  ${_formatGraphFrameLabel(keyframe)}  ${keyframe.value.toStringAsFixed(2)}';
        }
      }
    }
    return null;
  }
}

class _TimelineGraphPainter extends CustomPainter {
  const _TimelineGraphPainter({
    required this.colors,
    required this.graphView,
    required this.series,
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
  final _GraphValueRange range;
  final double pixelsPerFrame;
  final Set<_GraphSelectionKey> selectedFrames;
  final _GraphDragState? dragState;
  final _GraphTangentDragState? tangentDragState;
  final _GraphSelectionBoxState? selectionBoxState;

  @override
  void paint(Canvas canvas, Size size) {
    final plot = Rect.fromLTWH(
      _graphPlotPadding,
      _graphPlotPadding,
      math.max(0, size.width - (_graphPlotPadding * 2)),
      math.max(0, size.height - (_graphPlotPadding * 2)),
    );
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
    final path = Path();
    final first = _previewPoint(entry, entry.keyframes.first, plot);
    path.moveTo(first.dx, first.dy);
    for (var index = 0; index < entry.keyframes.length - 1; index += 1) {
      final current = _previewKeyframe(entry, entry.keyframes[index]);
      final next = _previewKeyframe(entry, entry.keyframes[index + 1]);
      for (var step = 1; step <= 18; step += 1) {
        final t = step / 18;
        final frame =
            current.frameTime + (next.frameTime - current.frameTime) * t;
        final value = graphView == TimelineGraphView.speed
            ? _segmentSpeed(current, next, t).abs()
            : _segmentValue(current, next, t);
        final point = _pointOffset(frame, value, plot, range, pixelsPerFrame);
        path.lineTo(point.dx, point.dy);
      }
    }
    final curve = Paint()
      ..color = entry.color
      ..style = PaintingStyle.stroke
      ..strokeWidth = 2
      ..strokeCap = StrokeCap.round;
    canvas.drawPath(path, curve);

    for (final keyframe in entry.keyframes) {
      final preview = _previewKeyframe(entry, keyframe);
      final selected = selectedFrames.contains(
        _GraphSelectionKey(
          layerId: entry.address.layerId,
          propertyId: entry.address.propertyId,
          timeUnits: keyframe.timeUnits,
        ),
      );
      final point = _pointOffset(
        preview.frameTime,
        graphView == TimelineGraphView.speed
            ? preview.outTangentSlope.abs()
            : preview.value,
        plot,
        range,
        pixelsPerFrame,
      );
      if (graphView == TimelineGraphView.value &&
          selected &&
          _supportsTangents(preview.interpolation)) {
        _paintTangentHandles(canvas, plot, point, preview, entry.color);
      }
      final fill = Paint()
        ..color = selected ? const Color(0xFFFFFFFF) : entry.color
        ..style = PaintingStyle.fill;
      final stroke = Paint()
        ..color = entry.color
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

  void _paintTangentHandles(
    Canvas canvas,
    Rect plot,
    Offset point,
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
      final handle = _tangentHandleOffset(
        point: point,
        slope: slope,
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
      return keyframe;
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

class _GraphValueRange {
  const _GraphValueRange({required this.min, required this.max});

  final double min;
  final double max;

  double get span => math.max(0.0001, max - min);

  @override
  bool operator ==(Object other) =>
      other is _GraphValueRange && other.min == min && other.max == max;

  @override
  int get hashCode => Object.hash(min, max);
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
  });

  final _GraphSeries series;
  final EngineAnimationKeyframeSnapshot keyframe;
  final bool draggingInHandle;
  final double previewSlope;

  _GraphTangentDragState copyWith({double? previewSlope}) {
    return _GraphTangentDragState(
      series: series,
      keyframe: keyframe,
      draggingInHandle: draggingInHandle,
      previewSlope: previewSlope ?? this.previewSlope,
    );
  }

  @override
  bool operator ==(Object other) {
    return other is _GraphTangentDragState &&
        other.series == series &&
        other.keyframe == keyframe &&
        other.draggingInHandle == draggingInHandle &&
        other.previewSlope == previewSlope;
  }

  @override
  int get hashCode =>
      Object.hash(series, keyframe, draggingInHandle, previewSlope);
}

Offset _pointOffset(
  double frame,
  double value,
  Rect plot,
  _GraphValueRange range,
  double pixelsPerFrame,
) {
  final x =
      plot.left + AppDims.timelineFrameStartGutter + frame * pixelsPerFrame;
  final y = plot.bottom - ((value - range.min) / range.span) * plot.height;
  return Offset(x, y.clamp(plot.top, plot.bottom));
}

double _segmentValue(
  EngineAnimationKeyframeSnapshot current,
  EngineAnimationKeyframeSnapshot next,
  double t,
) {
  if (current.interpolation == EngineAnimationInterpolationMode.hold) {
    return current.value;
  }
  if (current.interpolation == EngineAnimationInterpolationMode.linear) {
    return current.value + (next.value - current.value) * t;
  }
  final dt = math.max(1e-6, next.frameTime - current.frameTime);
  final m0 = current.outTangentSlope * dt;
  final m1 = next.inTangentSlope * dt;
  final t2 = t * t;
  final t3 = t2 * t;
  final h00 = 2 * t3 - 3 * t2 + 1;
  final h10 = t3 - 2 * t2 + t;
  final h01 = -2 * t3 + 3 * t2;
  final h11 = t3 - t2;
  return h00 * current.value + h10 * m0 + h01 * next.value + h11 * m1;
}

double _segmentSpeed(
  EngineAnimationKeyframeSnapshot current,
  EngineAnimationKeyframeSnapshot next,
  double t,
) {
  if (current.interpolation == EngineAnimationInterpolationMode.hold) {
    return 0.0;
  }
  final dt = math.max(1e-6, next.frameTime - current.frameTime);
  if (current.interpolation == EngineAnimationInterpolationMode.linear) {
    return (next.value - current.value) / dt;
  }
  final m0 = current.outTangentSlope * dt;
  final m1 = next.inTangentSlope * dt;
  final t2 = t * t;
  final dh00 = 6 * t2 - 6 * t;
  final dh10 = 3 * t2 - 4 * t + 1;
  final dh01 = -6 * t2 + 6 * t;
  final dh11 = 3 * t2 - 2 * t;
  return (dh00 * current.value + dh10 * m0 + dh01 * next.value + dh11 * m1) /
      dt;
}

bool _supportsTangents(EngineAnimationInterpolationMode interpolation) {
  return interpolation == EngineAnimationInterpolationMode.autoBezier ||
      interpolation == EngineAnimationInterpolationMode.continuousBezier ||
      interpolation == EngineAnimationInterpolationMode.manualBezier;
}

Offset _tangentHandleOffset({
  required Offset point,
  required double slope,
  required bool draggingInHandle,
  required double pixelsPerFrame,
  required _GraphValueRange valueRange,
  required double plotHeight,
}) {
  final dx = draggingInHandle ? -_graphHandlePixels : _graphHandlePixels;
  final frameDelta = math.max(0.2, dx.abs() / math.max(0.001, pixelsPerFrame));
  final yScale = plotHeight / valueRange.span;
  return Offset(point.dx + dx, point.dy - (slope * frameDelta * yScale));
}

Color _seriesColor(TimelineGraphChannelAddress address) {
  final transformProperty = address.propertyId.transformProperty;
  if (transformProperty != null) {
    return switch (transformProperty) {
      TimelineTransformPropertyId.anchorPoint =>
        address.componentIndex == 0
            ? const Color(0xFFD97706)
            : const Color(0xFFF59E0B),
      TimelineTransformPropertyId.position =>
        address.componentIndex == 0
            ? const Color(0xFF2F8CFF)
            : const Color(0xFF00B9C9),
      TimelineTransformPropertyId.scale =>
        address.componentIndex == 0
            ? const Color(0xFF22A06B)
            : const Color(0xFF7AD17A),
      TimelineTransformPropertyId.rotation => const Color(0xFFE06767),
      TimelineTransformPropertyId.opacity => const Color(0xFFD6D368),
    };
  }
  final palette = <Color>[
    const Color(0xFFCC6B49),
    const Color(0xFF7B8CDE),
    const Color(0xFF3BAA7A),
    const Color(0xFFC46FD3),
  ];
  return palette[address.componentIndex % palette.length];
}

String _formatGraphFrameLabel(EngineAnimationKeyframeSnapshot keyframe) {
  if (keyframe.isFrameAligned) {
    return 'F${keyframe.frameIndex + 1}';
  }
  final displayFrame = keyframe.frameTime + 1;
  final fixed = displayFrame.toStringAsFixed(2);
  return 'F${fixed.endsWith('00') ? displayFrame.toStringAsFixed(0) : fixed}';
}

String _presetLabel(TimelineGraphInterpolationPreset preset) {
  return switch (preset) {
    TimelineGraphInterpolationPreset.hold => 'Hold',
    TimelineGraphInterpolationPreset.linear => 'Linear',
    TimelineGraphInterpolationPreset.autoBezier => 'Auto',
    TimelineGraphInterpolationPreset.continuousBezier => 'Cont',
    TimelineGraphInterpolationPreset.easeIn => 'In',
    TimelineGraphInterpolationPreset.easeOut => 'Out',
    TimelineGraphInterpolationPreset.easeInOut => 'IO',
  };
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
