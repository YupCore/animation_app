import 'dart:math' as math;

import 'dart:async';

import 'package:animation_app/features/editor_shell/application/editor_preferences_controller.dart';
import 'package:animation_app/features/editor_shell/domain/editor_preferences_models.dart';
import 'package:animation_app/features/timeline/application/timeline_graph_controller.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/application/timeline_selection_controller.dart';
import 'package:animation_app/features/timeline/domain/timeline_graph_edit.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_range_editing.dart';
import 'package:animation_app/features/timeline/domain/timeline_virtualization.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_range_blocks.dart';
import 'package:animation_app/shared/engine/engine_frame_library.dart';
import 'package:animation_app/shared/engine/engine_frame_library_provider.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter/gestures.dart';
import 'package:flutter/rendering.dart' show ScrollCacheExtent;
import 'package:flutter/services.dart';
import 'package:flutter/widgets.dart' as widgets;
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' hide IconButton;

class TimelineTrackViewport extends ConsumerStatefulWidget {
  const TimelineTrackViewport({
    required this.controller,
    required this.searchQuery,
    required this.visibleFrameWindow,
    super.key,
  });

  final widgets.ScrollController controller;
  final String searchQuery;
  final TimelineVisibleFrameWindow visibleFrameWindow;

  @override
  ConsumerState<TimelineTrackViewport> createState() =>
      _TimelineTrackViewportState();
}

class _TimelineTrackViewportState extends ConsumerState<TimelineTrackViewport> {
  int? _marqueePointer;
  Offset? _marqueeOrigin;
  Rect? _marqueeRect;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final layers = ref.watch(
      timelinePanelControllerProvider.select((state) => state.layers),
    );
    final expandedLayerIds = ref.watch(
      timelinePanelControllerProvider.select((state) => state.expandedLayerIds),
    );
    final expandedTransformLayerIds = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => state.expandedTransformLayerIds,
      ),
    );
    final expandedEffectLayerIds = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => state.expandedEffectLayerIds,
      ),
    );
    final expandedMaskLayerIds = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => state.expandedMaskLayerIds,
      ),
    );
    final expandedEffectInstanceKeys = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => state.expandedEffectInstanceKeys,
      ),
    );
    final collapsedMaskSlotKeys = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => state.collapsedMaskSlotKeys,
      ),
    );
    final maskStacksByTargetLayerId = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => state.maskStacksByTargetLayerId,
      ),
    );
    final animatedPropertyGroupsByLayerId = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => state.animatedPropertyGroupsByLayerId,
      ),
    );
    final effectStacksByLayerId = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => state.effectStacksByLayerId,
      ),
    );
    final effectPackagesById = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => state.effectPackagesById,
      ),
    );
    final visibleRows = timelineVisibleRows(
      layers: layers,
      expandedLayerIds: expandedLayerIds,
      expandedTransformLayerIds: expandedTransformLayerIds,
      expandedEffectLayerIds: expandedEffectLayerIds,
      expandedMaskLayerIds: expandedMaskLayerIds,
      expandedEffectInstanceKeys: expandedEffectInstanceKeys,
      collapsedMaskSlotKeys: collapsedMaskSlotKeys,
      searchQuery: widget.searchQuery,
      groupsByLayerId: animatedPropertyGroupsByLayerId,
      maskStacksByTargetLayerId: maskStacksByTargetLayerId,
      effectStacksByLayerId: effectStacksByLayerId,
      effectPackagesById: effectPackagesById,
    );
    return widgets.RawScrollbar(
      controller: widget.controller,
      thumbVisibility: true,
      trackVisibility: true,
      thickness: 8,
      radius: const widgets.Radius.circular(20),
      thumbColor: colors.scrollbarThumb,
      trackColor: colors.scrollbarBg,
      child: LayoutBuilder(
        builder: (context, constraints) {
          return Stack(
            children: [
              Listener(
                behavior: HitTestBehavior.translucent,
                onPointerDown: (event) =>
                    _handleMarqueePointerDown(event, visibleRows),
                onPointerMove: _handleMarqueePointerMove,
                onPointerUp: _handleMarqueePointerUp,
                onPointerCancel: _handleMarqueePointerCancel,
                child: widgets.CustomScrollView(
                  key: const ValueKey('timeline-tracks-v-scroll'),
                  controller: widget.controller,
                  scrollCacheExtent: ScrollCacheExtent.pixels(
                    timelineExpandedLayerSectionExtent *
                        timelineVerticalOverscanRows,
                  ),
                  slivers: [
                    TimelineTracks(
                      minHeight: constraints.maxHeight,
                      visibleFrameWindow: widget.visibleFrameWindow,
                      visibleRows: visibleRows,
                    ),
                  ],
                ),
              ),
              if (visibleRows.isNotEmpty)
                Positioned.fill(
                  child: IgnorePointer(
                    child: CustomPaint(
                      painter: _TimelineMarqueePainter(
                        marqueeRect: _marqueeRect,
                        colors: colors,
                      ),
                      child: const SizedBox.expand(),
                    ),
                  ),
                ),
            ],
          );
        },
      ),
    );
  }

  void _handleMarqueePointerDown(
    PointerDownEvent event,
    List<TimelineVisibleRow> visibleRows,
  ) {
    if ((event.buttons & kPrimaryMouseButton) == 0) {
      return;
    }
    if (_hitMarqueeBlocker(event.localPosition, visibleRows)) {
      return;
    }
    _marqueePointer = event.pointer;
    setState(() {
      _marqueeOrigin = event.localPosition;
      _marqueeRect = Rect.fromPoints(event.localPosition, event.localPosition);
    });
  }

  void _handleMarqueePointerMove(PointerMoveEvent event) {
    if (event.pointer != _marqueePointer) {
      return;
    }
    final origin = _marqueeOrigin;
    if (origin == null) {
      return;
    }
    setState(() {
      _marqueeRect = Rect.fromPoints(origin, event.localPosition);
    });
  }

  void _handleMarqueePointerUp(PointerUpEvent event) {
    if (event.pointer != _marqueePointer) {
      return;
    }
    _marqueePointer = null;
    final marqueeRect = _marqueeRect;
    final visibleRows = _visibleRows();
    final selected = marqueeRect == null
        ? const <TimelineKeyframeSelection>{}
        : _selectedKeyframesInRect(marqueeRect, visibleRows);
    setState(() {
      _marqueeOrigin = null;
      _marqueeRect = null;
    });
    if (marqueeRect == null ||
        marqueeRect.width < 2 ||
        marqueeRect.height < 2) {
      ref
          .read(timelineSelectionControllerProvider.notifier)
          .replaceSelectedKeyframes(const <TimelineKeyframeSelection>{});
      return;
    }
    ref
        .read(timelineSelectionControllerProvider.notifier)
        .replaceSelectedKeyframes(
          _isControlPressed()
              ? {
                  ...ref
                      .read(timelineSelectionControllerProvider)
                      .selectedKeyframes,
                  ...selected,
                }
              : selected,
          anchor: selected.isEmpty ? null : selected.first,
        );
  }

  void _handleMarqueePointerCancel(PointerCancelEvent event) {
    if (event.pointer != _marqueePointer) {
      return;
    }
    _marqueePointer = null;
    setState(() {
      _marqueeOrigin = null;
      _marqueeRect = null;
    });
  }

  List<TimelineVisibleRow> _visibleRows() {
    final state = ref.read(timelinePanelControllerProvider);
    return timelineVisibleRows(
      layers: state.layers,
      expandedLayerIds: state.expandedLayerIds,
      expandedTransformLayerIds: state.expandedTransformLayerIds,
      expandedEffectLayerIds: state.expandedEffectLayerIds,
      expandedMaskLayerIds: state.expandedMaskLayerIds,
      expandedEffectInstanceKeys: state.expandedEffectInstanceKeys,
      collapsedMaskSlotKeys: state.collapsedMaskSlotKeys,
      searchQuery: widget.searchQuery,
      groupsByLayerId: state.animatedPropertyGroupsByLayerId,
      maskStacksByTargetLayerId: state.maskStacksByTargetLayerId,
      effectStacksByLayerId: state.effectStacksByLayerId,
      effectPackagesById: state.effectPackagesById,
    );
  }

  Set<TimelineKeyframeSelection> _selectedKeyframesInRect(
    Rect marqueeRect,
    List<TimelineVisibleRow> visibleRows,
  ) {
    final state = ref.read(timelinePanelControllerProvider);
    final pixelsPerFrame = state.pixelsPerFrame;
    final scrollOffset = widget.controller.hasClients
        ? widget.controller.offset
        : 0.0;
    final selected = <TimelineKeyframeSelection>{};
    var top = -scrollOffset;
    for (var index = 0; index < visibleRows.length; index += 1) {
      final row = visibleRows[index];
      final height = switch (row.kind) {
        TimelineVisibleRowKind.layer => AppDims.timelineTrackRowHeight,
        TimelineVisibleRowKind.group => AppDims.timelineTransformTreeRowHeight,
        TimelineVisibleRowKind.property =>
          AppDims.timelineTransformTreeRowHeight,
      };
      final rowCenterY = top + (height / 2);
      if (row.kind == TimelineVisibleRowKind.property) {
        final groups =
            state.animatedPropertyGroupsByLayerId[row.layer.id] ?? const [];
        final keyedFrames = timelineKeyframesByTimeUnits(
          groups: groups,
          propertyId: row.propertyId!,
        );
        for (final entry in keyedFrames.entries) {
          final frameX =
              AppDims.timelineFrameStartGutter +
              ((entry.key / engineAnimationTimeUnitsPerFrame) * pixelsPerFrame);
          final size = entry.value.length > 1 ? 10.0 : 8.0;
          final keyRect = Rect.fromCenter(
            center: Offset(frameX, rowCenterY),
            width: size + 6,
            height: size + 6,
          );
          if (!marqueeRect.overlaps(keyRect)) {
            continue;
          }
          selected.add(
            TimelineKeyframeSelection(
              layerId: row.layer.id,
              propertyId: row.propertyId!,
              timeUnits: entry.key,
            ),
          );
        }
      }
      top += height;
      if (timelineRowEndsLayerSection(visibleRows, index) &&
          index != visibleRows.length - 1) {
        top += timelineLayerDropSlotHeight;
      }
    }
    return selected;
  }

  bool _hitMarqueeBlocker(
    Offset localPosition,
    List<TimelineVisibleRow> visibleRows,
  ) {
    final state = ref.read(timelinePanelControllerProvider);
    final pixelsPerFrame = state.pixelsPerFrame;
    final scrollOffset = widget.controller.hasClients
        ? widget.controller.offset
        : 0.0;
    var top = -scrollOffset;
    for (var index = 0; index < visibleRows.length; index += 1) {
      final row = visibleRows[index];
      final height = switch (row.kind) {
        TimelineVisibleRowKind.layer => AppDims.timelineTrackRowHeight,
        TimelineVisibleRowKind.group => AppDims.timelineTransformTreeRowHeight,
        TimelineVisibleRowKind.property =>
          AppDims.timelineTransformTreeRowHeight,
      };
      switch (row.kind) {
        case TimelineVisibleRowKind.layer:
          final rasterTimeline =
              state.rasterLayerTimelinesByLayerId[row.layer.id];
          if (rasterTimeline == null) {
            break;
          }
          if (localPosition.dy < top || localPosition.dy > top + height) {
            break;
          }
          final layerStart = row.layer.startFrame
              .clamp(0, state.durationFrames - 1)
              .toInt();
          final layerEnd = row.layer.endFrameExclusive
              .clamp(layerStart + 1, state.durationFrames)
              .toInt();
          for (final exposure in rasterTimeline.exposures) {
            final visualLength = _clippedExposureLength(
              exposure,
              layerStart,
              layerEnd,
            );
            if (visualLength <= 0) {
              continue;
            }
            final rect = timelineExposureBlockRect(
              visualStart: _clippedExposureStart(
                exposure,
                layerStart,
                layerEnd,
              ),
              visualLength: visualLength,
              pixelsPerFrame: pixelsPerFrame,
            ).shift(Offset(0, top));
            if (rect.contains(localPosition)) {
              return true;
            }
          }
        case TimelineVisibleRowKind.group:
          break;
        case TimelineVisibleRowKind.property:
          final groups =
              state.animatedPropertyGroupsByLayerId[row.layer.id] ?? const [];
          final keyedFrames = timelineKeyframesByTimeUnits(
            groups: groups,
            propertyId: row.propertyId!,
          );
          final rowCenterY = top + (height / 2);
          for (final entry in keyedFrames.entries) {
            final frameX =
                AppDims.timelineFrameStartGutter +
                ((entry.key / engineAnimationTimeUnitsPerFrame) *
                    pixelsPerFrame);
            final size = entry.value.length > 1 ? 10.0 : 8.0;
            final keyRect = Rect.fromCenter(
              center: Offset(frameX, rowCenterY),
              width: size + 6,
              height: size + 6,
            );
            if (keyRect.contains(localPosition)) {
              return true;
            }
          }
      }
      top += height;
      if (timelineRowEndsLayerSection(visibleRows, index) &&
          index != visibleRows.length - 1) {
        top += timelineLayerDropSlotHeight;
      }
    }
    return false;
  }
}

class TimelineTracks extends ConsumerWidget {
  const TimelineTracks({
    required this.minHeight,
    required this.visibleFrameWindow,
    required this.visibleRows,
    super.key,
  });

  final double minHeight;
  final TimelineVisibleFrameWindow visibleFrameWindow;
  final List<TimelineVisibleRow> visibleRows;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final durationFrames = ref.watch(
      timelinePanelControllerProvider.select((state) => state.durationFrames),
    );
    final pixelsPerFrame = ref.watch(
      timelinePanelControllerProvider.select((state) => state.pixelsPerFrame),
    );
    final animatedPropertyGroupsByLayerId = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => state.animatedPropertyGroupsByLayerId,
      ),
    );
    if (visibleRows.isEmpty) {
      return widgets.SliverFillRemaining(
        hasScrollBody: false,
        child: GestureDetector(
          key: const ValueKey('timeline-tracks-empty-area'),
          behavior: HitTestBehavior.opaque,
          onTap: () {
            unawaited(
              ref
                  .read(timelinePanelControllerProvider.notifier)
                  .clearActiveLayer(),
            );
          },
          child: SizedBox(width: double.infinity, height: minHeight),
        ),
      );
    }
    return widgets.SliverMainAxisGroup(
      slivers: [
        widgets.SliverList(
          delegate: widgets.SliverChildBuilderDelegate(
            (context, index) {
              final row = visibleRows[index];
              return Column(
                key: ValueKey(
                  'timeline-track-row-${row.layer.id}-${row.kind.name}-${row.propertyId?.keyName ?? row.groupKey ?? 'root'}',
                ),
                crossAxisAlignment: CrossAxisAlignment.stretch,
                children: [
                  switch (row.kind) {
                    TimelineVisibleRowKind.layer => TimelineTrackRow(
                      layer: row.layer,
                      durationFrames: durationFrames,
                      pixelsPerFrame: pixelsPerFrame,
                      visibleFrameWindow: visibleFrameWindow,
                    ),
                    TimelineVisibleRowKind.group => _TimelineGroupTrackRow(
                      key: ValueKey(_timelineGroupRowKey(row)),
                      layer: row.layer,
                    ),
                    TimelineVisibleRowKind.property =>
                      _TimelinePropertyTrackRow(
                        layer: row.layer,
                        propertyId: row.propertyId!,
                        durationFrames: durationFrames,
                        pixelsPerFrame: pixelsPerFrame,
                        visibleFrameWindow: visibleFrameWindow,
                        animatedGroups:
                            animatedPropertyGroupsByLayerId[row.layer.id] ??
                            const <EngineAnimatedPropertyGroupSnapshot>[],
                      ),
                  },
                  if (timelineRowEndsLayerSection(visibleRows, index) &&
                      index != visibleRows.length - 1)
                    const SizedBox(height: timelineLayerDropSlotHeight),
                ],
              );
            },
            childCount: visibleRows.length,
            findChildIndexCallback: (_) => null,
          ),
        ),
        widgets.SliverFillRemaining(
          hasScrollBody: false,
          child: GestureDetector(
            key: const ValueKey('timeline-tracks-empty-tail'),
            behavior: HitTestBehavior.opaque,
            onTap: () {
              unawaited(
                ref
                    .read(timelinePanelControllerProvider.notifier)
                    .clearActiveLayer(),
              );
            },
            child: const SizedBox.expand(),
          ),
        ),
      ],
    );
  }
}

class TimelineTrackRow extends ConsumerWidget {
  const TimelineTrackRow({
    required this.layer,
    required this.durationFrames,
    required this.pixelsPerFrame,
    required this.visibleFrameWindow,
    super.key,
  });

  final EngineLayerSnapshot layer;
  final int durationFrames;
  final double pixelsPerFrame;
  final TimelineVisibleFrameWindow visibleFrameWindow;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final colors = ColorScheme.of(context);
    final active = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => state.activeLayerId == layer.id,
      ),
    );
    final selected = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => state.selectedLayerIds.contains(layer.id),
      ),
    );
    final rasterTimeline = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => state.rasterLayerTimelinesByLayerId[layer.id],
      ),
    );
    final selectedCels = ref.watch(
      timelinePanelControllerProvider.select((state) => state.selectedCels),
    );
    final preferences = ref.watch(editorPreferencesValueProvider);
    final resolvedLabel = resolveEditorLabel(preferences, layer.labelSlot);
    final labelColor = resolvedLabel.hasLabel
        ? Color(resolvedLabel.colorArgb)
        : null;
    final celLabels = rasterTimeline == null
        ? const <int, String>{}
        : _celLabelsFor(
            rasterTimeline.exposures,
            ref
                .watch(projectFrameLibraryProvider)
                .maybeWhen(data: (value) => value, orElse: () => null),
          );
    final exposureBounds = rasterTimeline == null
        ? null
        : timelineExposureContentBounds(rasterTimeline.exposures);
    final layerStart = layer.startFrame.clamp(0, durationFrames - 1).toInt();
    final layerEnd = layer.endFrameExclusive
        .clamp(layerStart + 1, durationFrames)
        .toInt();
    final layerVisible = timelineFrameRangeIntersects(
      startFrame: layerStart,
      endFrameExclusive: layerEnd,
      window: visibleFrameWindow,
    );
    TimelineFrameRange resizeBoundsForExposure(
      EngineExposureSpanSnapshot exposure,
    ) {
      return timelineExposureResizeBounds(
        exposure: exposure,
        exposures: rasterTimeline?.exposures ?? const [],
        layerStart: layerStart,
        layerEnd: layerEnd,
      );
    }

    final visibleExposures = rasterTimeline == null
        ? const <EngineExposureSpanSnapshot>[]
        : rasterTimeline.exposures
              .where((exposure) {
                final start = _clippedExposureStart(
                  exposure,
                  layerStart,
                  layerEnd,
                );
                final length = _clippedExposureLength(
                  exposure,
                  layerStart,
                  layerEnd,
                );
                return length > 0 &&
                    timelineFrameRangeIntersects(
                      startFrame: start,
                      endFrameExclusive: start + length,
                      window: visibleFrameWindow,
                    );
              })
              .toList(growable: false);
    final editLocked = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => timelineLayerIsEditLocked(state, layer),
      ),
    );

    final row = Listener(
      onPointerDown: (event) {
        if (!_isSecondaryPointerDown(event)) {
          return;
        }
        final controller = ref.read(timelinePanelControllerProvider.notifier);
        if (_isShiftPressed()) {
          unawaited(controller.selectLayerRangeTo(layer));
          return;
        }
        if (_isControlPressed()) {
          unawaited(controller.toggleLayerMultiSelection(layer));
        }
      },
      child: GestureDetector(
        key: ValueKey('timeline-track-row-${layer.id}'),
        behavior: HitTestBehavior.opaque,
        onTap: () {
          final controller = ref.read(timelinePanelControllerProvider.notifier);
          if (_isShiftPressed()) {
            unawaited(controller.selectLayerRangeTo(layer));
            return;
          }
          if (_isControlPressed()) {
            unawaited(controller.toggleLayerMultiSelection(layer));
            return;
          }
          unawaited(controller.selectLayer(layer));
        },
        child: Container(
          height: AppDims.timelineTrackRowHeight,
          color: labelColor == null
              ? colors.trackItem.withValues(
                  alpha: active ? 0.86 : (selected ? 0.68 : 0.54),
                )
              : Color.lerp(
                  colors.trackItem.withValues(
                    alpha: active ? 0.86 : (selected ? 0.68 : 0.54),
                  ),
                  labelColor,
                  active
                      ? 0.24
                      : selected
                      ? 0.2
                      : 0.14,
                )!,
          child: Stack(
            children: [
              if (rasterTimeline != null && layerVisible)
                TimelineLayerRangeBlock(
                  key: ValueKey('timeline-layer-range-${layer.id}'),
                  layer: layer,
                  layerStart: layerStart,
                  layerEnd: layerEnd,
                  durationFrames: durationFrames,
                  pixelsPerFrame: pixelsPerFrame,
                  active: active,
                  bodyInteractive: false,
                  showHandles: false,
                  labelColor: labelColor,
                ),
              if (rasterTimeline != null) ...[
                for (final exposure in visibleExposures)
                  if (_clippedExposureLength(exposure, layerStart, layerEnd) >
                      0)
                    TimelineExposureBlock(
                      key: ValueKey(
                        'timeline-exposure-${layer.id}-${exposure.start}',
                      ),
                      exposure: exposure,
                      celLabel: celLabels[exposure.drawingId],
                      layerStart: layerStart,
                      layerEnd: layerEnd,
                      pixelsPerFrame: pixelsPerFrame,
                      visualStart: _clippedExposureStart(
                        exposure,
                        layerStart,
                        layerEnd,
                      ),
                      visualLength: _clippedExposureLength(
                        exposure,
                        layerStart,
                        layerEnd,
                      ),
                      onScrubFrame: (frame) =>
                          _setActiveFrame(ref, frame, durationFrames),
                      minStartFrame: resizeBoundsForExposure(
                        exposure,
                      ).startFrame,
                      maxEndFrame: resizeBoundsForExposure(
                        exposure,
                      ).endFrameExclusive,
                      selected: selectedCels.any(
                        (selected) => selected.matchesExposure(exposure),
                      ),
                      editable: !editLocked,
                      labelColor: labelColor,
                    ),
                if (layerVisible)
                  TimelineLayerRangeBlock(
                    key: ValueKey('timeline-layer-range-handles-${layer.id}'),
                    layer: layer,
                    layerStart: layerStart,
                    layerEnd: layerEnd,
                    durationFrames: durationFrames,
                    pixelsPerFrame: pixelsPerFrame,
                    active: active,
                    bodyInteractive: false,
                    maxStartFrame: exposureBounds?.startFrame,
                    minEndFrame: exposureBounds?.endFrameExclusive,
                    showBody: false,
                    showHandles: !editLocked,
                    labelColor: labelColor,
                  ),
              ] else if (layerVisible)
                Positioned(
                  left:
                      AppDims.timelineFrameStartGutter +
                      layerStart * pixelsPerFrame,
                  top: 3,
                  width: ((layerEnd - layerStart) * pixelsPerFrame)
                      .clamp(3.0, double.infinity)
                      .toDouble(),
                  height: AppDims.timelineTrackRowHeight - 6,
                  child: ColoredBox(
                    color: (labelColor ?? colors.muted).withValues(
                      alpha: labelColor == null ? 0.32 : 0.4,
                    ),
                  ),
                ),
              if (rasterTimeline == null && layerVisible)
                TimelineLayerRangeBlock(
                  key: ValueKey('timeline-layer-range-${layer.id}'),
                  layer: layer,
                  layerStart: layerStart,
                  layerEnd: layerEnd,
                  durationFrames: durationFrames,
                  pixelsPerFrame: pixelsPerFrame,
                  active: active,
                  bodyInteractive: true,
                  bodyMovable: !editLocked,
                  showHandles: !editLocked,
                  labelColor: labelColor,
                ),
            ],
          ),
        ),
      ),
    );
    if (rasterTimeline == null) {
      return row;
    }
    return DragTarget<EngineFrameLibraryFrame>(
      onWillAcceptWithDetails: (_) =>
          layer.kind == EngineLayerKind.raster && !editLocked,
      onAcceptWithDetails: (details) {
        final renderBox = context.findRenderObject() as widgets.RenderBox?;
        if (renderBox == null) {
          return;
        }
        final local = renderBox.globalToLocal(details.offset);
        final frame =
            ((local.dx - AppDims.timelineFrameStartGutter) / pixelsPerFrame)
                .floor()
                .clamp(layerStart, layerEnd - 1)
                .toInt();
        unawaited(
          ref
              .read(timelinePanelControllerProvider.notifier)
              .createFrameReferenceAt(
                layerId: layer.id,
                frameIndex: frame,
                payloadId: details.data.payloadId,
              ),
        );
      },
      builder: (context, candidateData, rejectedData) => row,
    );
  }
}

class _TimelineGroupTrackRow extends ConsumerWidget {
  const _TimelineGroupTrackRow({required this.layer, super.key});

  final EngineLayerSnapshot layer;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final colors = ColorScheme.of(context);
    final active = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => state.activeLayerId == layer.id,
      ),
    );
    final selected = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => state.selectedLayerIds.contains(layer.id),
      ),
    );
    return Container(
      height: AppDims.timelineTransformTreeRowHeight,
      color: colors.trackItem.withValues(
        alpha: active
            ? 0.72
            : selected
            ? 0.62
            : 0.52,
      ),
      child: Stack(
        children: [
          Positioned(
            left: AppDims.timelineFrameStartGutter,
            right: 0,
            top: (AppDims.timelineTransformTreeRowHeight / 2) - 0.5,
            child: Container(
              height: 1,
              color: colors.border.withValues(alpha: 0.75),
            ),
          ),
        ],
      ),
    );
  }
}

class _TimelinePropertyTrackRow extends ConsumerStatefulWidget {
  const _TimelinePropertyTrackRow({
    required this.layer,
    required this.propertyId,
    required this.durationFrames,
    required this.pixelsPerFrame,
    required this.visibleFrameWindow,
    required this.animatedGroups,
  });

  final EngineLayerSnapshot layer;
  final TimelineAnimatedPropertyId propertyId;
  final int durationFrames;
  final double pixelsPerFrame;
  final TimelineVisibleFrameWindow visibleFrameWindow;
  final List<EngineAnimatedPropertyGroupSnapshot> animatedGroups;

  @override
  ConsumerState<_TimelinePropertyTrackRow> createState() =>
      _TimelinePropertyTrackRowState();
}

class _TimelinePropertyTrackRowState
    extends ConsumerState<_TimelinePropertyTrackRow> {
  double? _dragStartGlobalDx;
  int _dragFrameDelta = 0;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final active = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => state.activeLayerId == widget.layer.id,
      ),
    );
    final selected = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => state.selectedLayerIds.contains(widget.layer.id),
      ),
    );
    final propertySelected = ref.watch(
      timelineSelectionControllerProvider.select(
        (state) =>
            state.primaryProperty?.layerId == widget.layer.id &&
            state.primaryProperty?.propertyId == widget.propertyId,
      ),
    );
    final selectedKeyframes = ref.watch(
      timelineSelectionControllerProvider.select(
        (state) => state.selectedKeyframes,
      ),
    );
    final keyedFrames = timelineKeyframesByTimeUnits(
      groups: widget.animatedGroups,
      propertyId: widget.propertyId,
    );
    return GestureDetector(
      key: ValueKey(
        'timeline-property-track-row-${widget.layer.id}-${widget.propertyId.keyName}',
      ),
      behavior: HitTestBehavior.opaque,
      onTap: () {
        final controller = ref.read(timelinePanelControllerProvider.notifier);
        unawaited(controller.selectLayer(widget.layer));
        ref
            .read(timelineSelectionControllerProvider.notifier)
            .selectProperty(
              layerId: widget.layer.id,
              propertyId: widget.propertyId,
            );
      },
      child: Container(
        height: AppDims.timelineTransformTreeRowHeight,
        color: colors.trackItem.withValues(
          alpha: propertySelected
              ? 0.78
              : active
              ? 0.7
              : selected
              ? 0.6
              : 0.46,
        ),
        child: Stack(
          children: [
            Positioned(
              left: AppDims.timelineFrameStartGutter,
              right: 0,
              top: (AppDims.timelineTransformTreeRowHeight / 2) - 0.5,
              child: Container(
                height: 1,
                color: colors.border.withValues(alpha: 0.55),
              ),
            ),
            for (final entry in keyedFrames.entries)
              if (timelineFrameRangeIntersects(
                startFrame: entry.key ~/ engineAnimationTimeUnitsPerFrame,
                endFrameExclusive:
                    (entry.key ~/ engineAnimationTimeUnitsPerFrame) + 1,
                window: widget.visibleFrameWindow,
              )) ...[
                Builder(
                  builder: (context) {
                    final keySelection = TimelineKeyframeSelection(
                      layerId: widget.layer.id,
                      propertyId: widget.propertyId,
                      timeUnits: entry.key,
                    );
                    final selectedKey = selectedKeyframes.contains(
                      keySelection,
                    );
                    final previewFrameTime = _previewFrameTimeFor(
                      timeUnits: entry.key,
                      selected: selectedKey,
                    );
                    return Positioned(
                      left:
                          AppDims.timelineFrameStartGutter +
                          (previewFrameTime * widget.pixelsPerFrame) -
                          (_diamondSize(entry.value.length) / 2),
                      top:
                          (AppDims.timelineTransformTreeRowHeight -
                              _diamondSize(entry.value.length)) /
                          2,
                      child: GestureDetector(
                        behavior: HitTestBehavior.opaque,
                        onTap: () {
                          unawaited(
                            ref
                                .read(
                                  timelineSelectionControllerProvider.notifier,
                                )
                                .selectKeyframe(
                                  layer: widget.layer,
                                  propertyId: widget.propertyId,
                                  timeUnits: entry.key,
                                  toggle: _isControlPressed(),
                                  range: _isShiftPressed(),
                                ),
                          );
                        },
                        onPanStart: (details) =>
                            _beginKeyDrag(details.globalPosition.dx),
                        onPanUpdate: (details) =>
                            _updateKeyDrag(details.globalPosition.dx),
                        onPanEnd: (_) => _commitKeyDrag(),
                        onPanCancel: _cancelKeyDrag,
                        child: _TimelinePropertyKeyDiamond(
                          key: ValueKey(
                            'timeline-keyframe-${widget.layer.id}-${widget.propertyId.keyName}-${entry.key}',
                          ),
                          selected: selectedKey,
                          stacked: entry.value.length > 1,
                          size: _diamondSize(entry.value.length),
                        ),
                      ),
                    );
                  },
                ),
              ],
          ],
        ),
      ),
    );
  }

  double _diamondSize(int keyCount) => keyCount > 1 ? 10 : 8;

  double _previewFrameTimeFor({
    required int timeUnits,
    required bool selected,
  }) {
    if (_dragStartGlobalDx == null || !selected) {
      return timeUnits / engineAnimationTimeUnitsPerFrame;
    }
    return timeUnits / engineAnimationTimeUnitsPerFrame + _dragFrameDelta;
  }

  void _beginKeyDrag(double globalDx) {
    _dragStartGlobalDx = globalDx;
    _dragFrameDelta = 0;
  }

  void _updateKeyDrag(double globalDx) {
    final startDx = _dragStartGlobalDx;
    if (startDx == null) {
      return;
    }
    final nextDelta = ((globalDx - startDx) / widget.pixelsPerFrame).round();
    if (nextDelta == _dragFrameDelta) {
      return;
    }
    setState(() {
      _dragFrameDelta = nextDelta;
    });
  }

  void _cancelKeyDrag() {
    if (_dragStartGlobalDx == null && _dragFrameDelta == 0) {
      return;
    }
    setState(() {
      _dragStartGlobalDx = null;
      _dragFrameDelta = 0;
    });
  }

  void _commitKeyDrag() {
    final frameDelta = _dragFrameDelta;
    _cancelKeyDrag();
    if (frameDelta == 0) {
      return;
    }
    unawaited(
      ref
          .read(timelineGraphControllerProvider.notifier)
          .applyGraphEdit(
            TimelineGraphEditTransaction(
              selection: ref.read(timelineSelectionControllerProvider),
              operation: TimelineGraphMoveOperation(
                timeDeltaUnits: frameDelta * engineAnimationTimeUnitsPerFrame,
              ),
            ),
          ),
    );
  }
}

String _timelineGroupRowKey(TimelineVisibleRow row) {
  final groupKey = row.groupKey ?? 'group';
  if (groupKey == 'transform') {
    return 'timeline-track-group-row-${row.layer.id}';
  }
  return 'timeline-track-group-row-${row.layer.id}-$groupKey';
}

class _TimelinePropertyKeyDiamond extends StatelessWidget {
  const _TimelinePropertyKeyDiamond({
    required this.selected,
    required this.stacked,
    required this.size,
    super.key,
  });

  final bool selected;
  final bool stacked;
  final double size;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final fill = selected ? colors.primary : colors.background;
    final stroke = selected
        ? colors.primary
        : stacked
        ? colors.mutedForeground.withValues(alpha: 0.92)
        : colors.mutedForeground;
    return Transform.rotate(
      angle: math.pi / 4,
      child: Container(
        width: size,
        height: size,
        decoration: BoxDecoration(
          color: fill,
          border: Border.all(color: stroke, width: selected ? 1.4 : 1),
        ),
      ),
    );
  }
}

class _TimelineMarqueePainter extends CustomPainter {
  const _TimelineMarqueePainter({
    required this.marqueeRect,
    required this.colors,
  });

  final Rect? marqueeRect;
  final ColorScheme colors;

  @override
  void paint(Canvas canvas, Size size) {
    final rect = marqueeRect;
    if (rect == null || rect.isEmpty) {
      return;
    }
    final paint = Paint()
      ..color = colors.primary.withValues(alpha: 0.12)
      ..style = PaintingStyle.fill;
    final border = Paint()
      ..color = colors.primary
      ..style = PaintingStyle.stroke
      ..strokeWidth = 1;
    canvas.drawRect(rect, paint);
    canvas.drawRect(rect.deflate(0.5), border);
  }

  @override
  bool shouldRepaint(covariant _TimelineMarqueePainter oldDelegate) {
    return oldDelegate.marqueeRect != marqueeRect ||
        oldDelegate.colors != colors;
  }
}

bool _isSecondaryPointerDown(PointerDownEvent event) =>
    (event.buttons & kSecondaryMouseButton) != 0;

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

void _setActiveFrame(WidgetRef ref, int frame, int durationFrames) {
  final boundedFrame = frame.clamp(0, durationFrames - 1).toInt();
  unawaited(
    ref
        .read(timelinePanelControllerProvider.notifier)
        .setActiveFrame(boundedFrame),
  );
}

int _clippedExposureStart(
  EngineExposureSpanSnapshot exposure,
  int layerStart,
  int layerEnd,
) {
  return exposure.start.clamp(layerStart, layerEnd).toInt();
}

int _clippedExposureLength(
  EngineExposureSpanSnapshot exposure,
  int layerStart,
  int layerEnd,
) {
  final start = _clippedExposureStart(exposure, layerStart, layerEnd);
  final end = (exposure.start + exposure.length)
      .clamp(layerStart, layerEnd)
      .toInt();
  return end - start;
}

Map<int, String> _celLabelsFor(
  List<EngineExposureSpanSnapshot> exposures,
  EngineFrameLibrarySnapshot? frameLibrary,
) {
  // Cels are numbered per paint layer, not globally. Keep a separate ordinal
  // counter for each layerId so the first cel of every layer starts at 0000
  // even when other layers already have cels with higher payload indices.
  final perLayerOrdinal = <int, int>{};
  final labels = <int, String>{};
  for (final exposure in exposures) {
    if (exposure.isBlank || labels.containsKey(exposure.drawingId)) {
      continue;
    }
    final nextOrdinal = perLayerOrdinal[exposure.layerId] ?? 0;
    labels[exposure.drawingId] =
        frameLibrary?.labelForPayload(exposure.drawingId) ??
        formatEngineFrameLibraryOrdinal(nextOrdinal);
    perLayerOrdinal[exposure.layerId] = nextOrdinal + 1;
  }
  return labels;
}
