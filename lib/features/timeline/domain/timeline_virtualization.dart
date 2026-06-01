import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';

const double timelineLayerDropSlotHeight = 4;
const double timelineExpandedLayerPropertiesHeight = 132;
const int timelineVerticalOverscanRows = 3;
const double timelineHorizontalOverscanPx = 64;

class TimelineVisibleRow {
  const TimelineVisibleRow({
    required this.layer,
    required this.visualIndex,
    required this.displayOrder,
    required this.expanded,
    required this.targetIndexBefore,
    required this.targetIndexAfter,
  });

  final EngineLayerSnapshot layer;
  final int visualIndex;
  final int displayOrder;
  final bool expanded;
  final int targetIndexBefore;
  final int targetIndexAfter;
}

class TimelineVisibleFrameWindow {
  const TimelineVisibleFrameWindow({
    required this.startFrame,
    required this.endFrameExclusive,
  });

  final int startFrame;
  final int endFrameExclusive;
}

List<TimelineVisibleRow> timelineVisibleRows({
  required List<EngineLayerSnapshot> layers,
  required Set<int> expandedLayerIds,
  required String searchQuery,
}) {
  final normalizedQuery = searchQuery.trim().toLowerCase();
  final visualLayers = layers.reversed.toList(growable: false);
  final rows = <TimelineVisibleRow>[];
  for (var visualIndex = 0; visualIndex < visualLayers.length; visualIndex++) {
    final layer = visualLayers[visualIndex];
    final displayOrder = visualIndex + 1;
    if (normalizedQuery.isNotEmpty &&
        !layer.name.toLowerCase().contains(normalizedQuery) &&
        !layer.id.toString().contains(normalizedQuery) &&
        !displayOrder.toString().contains(normalizedQuery)) {
      continue;
    }
    rows.add(
      TimelineVisibleRow(
        layer: layer,
        visualIndex: visualIndex,
        displayOrder: displayOrder,
        expanded: expandedLayerIds.contains(layer.id),
        targetIndexBefore: timelineNativeInsertionIndexForVisualDrop(
          visualIndex,
          layers.length,
        ),
        targetIndexAfter:
            timelineNativeInsertionIndexForVisualDrop(
              visualIndex,
              layers.length,
            ) -
            1,
      ),
    );
  }
  return rows;
}

double timelineProjectedListHeight(
  List<TimelineVisibleRow> rows, {
  double expandedHeight = timelineExpandedLayerPropertiesHeight,
  double gapHeight = timelineLayerDropSlotHeight,
}) {
  if (rows.isEmpty) {
    return 0;
  }
  var total = 0.0;
  for (var index = 0; index < rows.length; index += 1) {
    total += AppDims.timelineTrackRowHeight;
    if (rows[index].expanded) {
      total += expandedHeight;
    }
    if (index != rows.length - 1) {
      total += gapHeight;
    }
  }
  return total;
}

int timelineNativeInsertionIndexForVisualDrop(int visualIndex, int layerCount) {
  return (layerCount - visualIndex).clamp(0, layerCount);
}

TimelineVisibleFrameWindow timelineVisibleFrameWindow({
  required int durationFrames,
  required double pixelsPerFrame,
  required double viewportWidth,
  required double horizontalScrollOffset,
  double overscanPixels = timelineHorizontalOverscanPx,
}) {
  if (durationFrames <= 0 || pixelsPerFrame <= 0 || viewportWidth <= 0) {
    return const TimelineVisibleFrameWindow(
      startFrame: 0,
      endFrameExclusive: 1,
    );
  }
  final rawStart =
      (horizontalScrollOffset -
              AppDims.timelineFrameStartGutter -
              overscanPixels) /
          pixelsPerFrame;
  final rawEnd =
      (horizontalScrollOffset +
              viewportWidth -
              AppDims.timelineFrameStartGutter +
              overscanPixels) /
          pixelsPerFrame;
  final startFrame = rawStart.floor().clamp(0, durationFrames - 1).toInt();
  final endFrameExclusive = rawEnd.ceil().clamp(
    startFrame + 1,
    durationFrames,
  );
  return TimelineVisibleFrameWindow(
    startFrame: startFrame,
    endFrameExclusive: endFrameExclusive,
  );
}

bool timelineFrameRangeIntersects({
  required int startFrame,
  required int endFrameExclusive,
  required TimelineVisibleFrameWindow window,
}) {
  return endFrameExclusive > window.startFrame &&
      startFrame < window.endFrameExclusive;
}
