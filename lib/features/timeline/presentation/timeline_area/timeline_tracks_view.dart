import 'dart:async';

import 'package:animation_app/features/editor_shell/application/editor_preferences_controller.dart';
import 'package:animation_app/features/editor_shell/domain/editor_preferences_models.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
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
              (AppDims.timelineTrackRowHeight +
                      timelineExpandedLayerPropertiesHeight +
                      timelineLayerDropSlotHeight) *
                  timelineVerticalOverscanRows,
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
          delegate: widgets.SliverChildBuilderDelegate((context, index) {
            final row = visibleRows[index];
            return Column(
              key: ValueKey<int>(row.layer.id),
              crossAxisAlignment: CrossAxisAlignment.stretch,
              children: [
                TimelineTrackRow(
                  layer: row.layer,
                  durationFrames: durationFrames,
                  pixelsPerFrame: pixelsPerFrame,
                  visibleFrameWindow: visibleFrameWindow,
                ),
                if (row.expanded)
                  SizedBox(
                    key: ValueKey(
                      'timeline-track-properties-spacer-${row.layer.id}',
                    ),
                    height: timelineExpandedLayerPropertiesHeight,
                  ),
                if (index != visibleRows.length - 1)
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
        : rasterTimeline.exposures.where((exposure) {
            final start = _clippedExposureStart(exposure, layerStart, layerEnd);
            final length = _clippedExposureLength(exposure, layerStart, layerEnd);
            return length > 0 &&
                timelineFrameRangeIntersects(
                  startFrame: start,
                  endFrameExclusive: start + length,
                  window: visibleFrameWindow,
                );
          }).toList(growable: false);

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
