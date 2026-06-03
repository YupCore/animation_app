import 'dart:math' as math;

import 'dart:async';

import 'package:animation_app/features/editor_shell/application/editor_preferences_controller.dart';
import 'package:animation_app/features/editor_shell/domain/editor_preferences_models.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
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

class TimelineTrackViewport extends StatelessWidget {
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
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return widgets.RawScrollbar(
      controller: controller,
      thumbVisibility: true,
      trackVisibility: true,
      thickness: 8,
      radius: const widgets.Radius.circular(20),
      thumbColor: colors.scrollbarThumb,
      trackColor: colors.scrollbarBg,
      child: LayoutBuilder(
        builder: (context, constraints) {
          return widgets.CustomScrollView(
            key: const ValueKey('timeline-tracks-v-scroll'),
            controller: controller,
            scrollCacheExtent: ScrollCacheExtent.pixels(
              timelineExpandedLayerSectionExtent * timelineVerticalOverscanRows,
            ),
            slivers: [
              TimelineTracks(
                minHeight: constraints.maxHeight,
                searchQuery: searchQuery,
                visibleFrameWindow: visibleFrameWindow,
              ),
            ],
          );
        },
      ),
    );
  }
}

class TimelineTracks extends ConsumerWidget {
  const TimelineTracks({
    required this.minHeight,
    required this.searchQuery,
    required this.visibleFrameWindow,
    super.key,
  });

  final double minHeight;
  final String searchQuery;
  final TimelineVisibleFrameWindow visibleFrameWindow;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final layers = ref.watch(
      timelinePanelControllerProvider.select((state) => state.layers),
    );
    final durationFrames = ref.watch(
      timelinePanelControllerProvider.select((state) => state.durationFrames),
    );
    final pixelsPerFrame = ref.watch(
      timelinePanelControllerProvider.select((state) => state.pixelsPerFrame),
    );
    final expandedLayerIds = ref.watch(
      timelinePanelControllerProvider.select((state) => state.expandedLayerIds),
    );
    final animatedPropertyGroupsByLayerId = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => state.animatedPropertyGroupsByLayerId,
      ),
    );
    final visibleRows = timelineVisibleRows(
      layers: layers,
      expandedLayerIds: expandedLayerIds,
      searchQuery: searchQuery,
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
                  'timeline-track-row-${row.layer.id}-${row.kind.name}-${row.propertyId?.name ?? 'root'}',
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
                    TimelineVisibleRowKind.propertyGroup =>
                      _TimelinePropertyGroupTrackRow(layer: row.layer),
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
            findChildIndexCallback: (key) {
              if (key is! ValueKey<int>) {
                return null;
              }
              for (var index = 0; index < visibleRows.length; index += 1) {
                if (visibleRows[index].layer.id == key.value) {
                  return index;
                }
              }
              return null;
            },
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
                ),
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
      onWillAcceptWithDetails: (_) => layer.kind == EngineLayerKind.raster,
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

class _TimelinePropertyGroupTrackRow extends ConsumerWidget {
  const _TimelinePropertyGroupTrackRow({required this.layer});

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
      key: ValueKey('timeline-track-group-row-${layer.id}'),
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
  final TimelineTransformPropertyId propertyId;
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
      timelinePanelControllerProvider.select(
        (state) =>
            state.selectedProperty?.layerId == widget.layer.id &&
            state.selectedProperty?.propertyId ==
                widget.propertyId.animatedProperty,
      ),
    );
    final selectedKeyframes = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => state.selectedKeyframes,
      ),
    );
    final keyedFrames = _keyframesByTime(
      timelineChannelsForProperty(
        groups: widget.animatedGroups,
        propertyId: widget.propertyId.animatedProperty,
      ),
    );
    return GestureDetector(
      key: ValueKey(
        'timeline-property-track-row-${widget.layer.id}-${widget.propertyId.name}',
      ),
      behavior: HitTestBehavior.opaque,
      onTapDown: (details) {
        final controller = ref.read(timelinePanelControllerProvider.notifier);
        unawaited(controller.selectLayer(widget.layer));
        controller.selectProperty(
          layerId: widget.layer.id,
          propertyId: widget.propertyId.animatedProperty,
        );
        final frame =
            ((details.localPosition.dx - AppDims.timelineFrameStartGutter) /
                    widget.pixelsPerFrame)
                .floor()
                .clamp(0, widget.durationFrames - 1)
                .toInt();
        _setActiveFrame(ref, frame, widget.durationFrames);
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
                      propertyId: widget.propertyId.animatedProperty,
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
                        onTapDown: (_) {
                          unawaited(
                            ref
                                .read(timelinePanelControllerProvider.notifier)
                                .selectKeyframe(
                                  layer: widget.layer,
                                  propertyId:
                                      widget.propertyId.animatedProperty,
                                  timeUnits: entry.key,
                                  toggle: _isControlPressed(),
                                  additive: _isShiftPressed(),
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
                            'timeline-keyframe-${widget.layer.id}-${widget.propertyId.name}-${entry.key}',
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

  Map<int, List<EngineAnimationKeyframeSnapshot>> _keyframesByTime(
    Iterable<EngineAnimatedPropertyChannelSnapshot> channels,
  ) {
    final frames = <int, List<EngineAnimationKeyframeSnapshot>>{};
    for (final channel in channels) {
      for (final keyframe in channel.keyframes) {
        frames
            .putIfAbsent(
              keyframe.timeUnits,
              () => <EngineAnimationKeyframeSnapshot>[],
            )
            .add(keyframe);
      }
    }
    return Map<int, List<EngineAnimationKeyframeSnapshot>>.fromEntries(
      frames.entries.toList()
        ..sort((left, right) => left.key.compareTo(right.key)),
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
          .read(timelinePanelControllerProvider.notifier)
          .moveSelectedKeyframesBy(frameDelta),
    );
  }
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
    final fill = selected
        ? colors.primary
        : stacked
        ? colors.foreground
        : colors.background;
    final stroke = selected
        ? colors.primary
        : stacked
        ? colors.foreground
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
  final labels = <int, String>{};
  for (final exposure in exposures) {
    if (exposure.isBlank || labels.containsKey(exposure.drawingId)) {
      continue;
    }
    labels[exposure.drawingId] =
        frameLibrary?.labelForPayload(exposure.drawingId) ??
        formatEngineFrameLibraryOrdinal(labels.length);
  }
  return labels;
}
