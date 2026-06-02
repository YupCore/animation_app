import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';

const double timelineLayerDropSlotHeight = 4;
const int timelineTransformPropertyRowCount = 5;
const int timelineVerticalOverscanRows = 3;
const double timelineHorizontalOverscanPx = 64;
const double timelineExpandedLayerSectionExtent =
    AppDims.timelineTrackRowHeight +
    (AppDims.timelineTransformTreeRowHeight *
        (1 + timelineTransformPropertyRowCount)) +
    timelineLayerDropSlotHeight;

enum TimelineVisibleRowKind { layer, propertyGroup, property }

class TimelineGraphChannelAddress {
  const TimelineGraphChannelAddress({
    required this.layerId,
    required this.propertyId,
    required this.componentIndex,
  });

  final int layerId;
  final TimelineTransformPropertyId propertyId;
  final int componentIndex;

  String get componentLabel {
    return switch (propertyId) {
      TimelineTransformPropertyId.anchorPoint ||
      TimelineTransformPropertyId.position ||
      TimelineTransformPropertyId.scale => componentIndex == 0 ? 'X' : 'Y',
      TimelineTransformPropertyId.rotation => 'Rot',
      TimelineTransformPropertyId.opacity => 'Opacity',
    };
  }

  String get shortLabel {
    return switch (propertyId) {
      TimelineTransformPropertyId.anchorPoint => 'Anchor $componentLabel',
      TimelineTransformPropertyId.position => 'Position $componentLabel',
      TimelineTransformPropertyId.scale => 'Scale $componentLabel',
      TimelineTransformPropertyId.rotation => 'Rotation',
      TimelineTransformPropertyId.opacity => 'Opacity',
    };
  }

  @override
  bool operator ==(Object other) {
    return other is TimelineGraphChannelAddress &&
        other.layerId == layerId &&
        other.propertyId == propertyId &&
        other.componentIndex == componentIndex;
  }

  @override
  int get hashCode => Object.hash(layerId, propertyId, componentIndex);
}

enum TimelineTransformPropertyId {
  anchorPoint(
    label: 'Anchor Point',
    domain: EngineAnimatedPropertyDomain.layerTransform,
    slotIndex: 0,
    componentCount: 2,
  ),
  position(
    label: 'Position',
    domain: EngineAnimatedPropertyDomain.layerTransform,
    slotIndex: 1,
    componentCount: 2,
  ),
  scale(
    label: 'Scale',
    domain: EngineAnimatedPropertyDomain.layerTransform,
    slotIndex: 2,
    componentCount: 2,
  ),
  rotation(
    label: 'Rotation',
    domain: EngineAnimatedPropertyDomain.layerTransform,
    slotIndex: 3,
    componentCount: 1,
  ),
  opacity(
    label: 'Opacity',
    domain: EngineAnimatedPropertyDomain.layerOpacity,
    slotIndex: 0,
    componentCount: 1,
  );

  const TimelineTransformPropertyId({
    required this.label,
    required this.domain,
    required this.slotIndex,
    required this.componentCount,
  });

  final String label;
  final EngineAnimatedPropertyDomain domain;
  final int slotIndex;
  final int componentCount;
}

class TimelineVisibleRow {
  const TimelineVisibleRow({
    required this.kind,
    required this.layer,
    required this.visualIndex,
    required this.displayOrder,
    required this.expanded,
    required this.targetIndexBefore,
    required this.targetIndexAfter,
    required this.height,
    this.propertyId,
  });

  final TimelineVisibleRowKind kind;
  final EngineLayerSnapshot layer;
  final int visualIndex;
  final int displayOrder;
  final bool expanded;
  final int targetIndexBefore;
  final int targetIndexAfter;
  final double height;
  final TimelineTransformPropertyId? propertyId;

  bool get isLayerRow => kind == TimelineVisibleRowKind.layer;

  bool get isPropertyGroupRow => kind == TimelineVisibleRowKind.propertyGroup;

  bool get isPropertyRow => kind == TimelineVisibleRowKind.property;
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
    final expanded = expandedLayerIds.contains(layer.id);
    rows.add(
      TimelineVisibleRow(
        kind: TimelineVisibleRowKind.layer,
        layer: layer,
        visualIndex: visualIndex,
        displayOrder: displayOrder,
        expanded: expanded,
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
        height: AppDims.timelineTrackRowHeight,
      ),
    );
    if (!expanded) {
      continue;
    }
    rows.add(
      TimelineVisibleRow(
        kind: TimelineVisibleRowKind.propertyGroup,
        layer: layer,
        visualIndex: visualIndex,
        displayOrder: displayOrder,
        expanded: true,
        targetIndexBefore: 0,
        targetIndexAfter: 0,
        height: AppDims.timelineTransformTreeRowHeight,
      ),
    );
    for (final propertyId in TimelineTransformPropertyId.values) {
      rows.add(
        TimelineVisibleRow(
          kind: TimelineVisibleRowKind.property,
          layer: layer,
          visualIndex: visualIndex,
          displayOrder: displayOrder,
          expanded: true,
          targetIndexBefore: 0,
          targetIndexAfter: 0,
          height: AppDims.timelineTransformTreeRowHeight,
          propertyId: propertyId,
        ),
      );
    }
  }
  return rows;
}

bool timelineRowEndsLayerSection(List<TimelineVisibleRow> rows, int index) {
  return index >= rows.length - 1 || rows[index + 1].isLayerRow;
}

double timelineProjectedListHeight(
  List<TimelineVisibleRow> rows, {
  double gapHeight = timelineLayerDropSlotHeight,
}) {
  if (rows.isEmpty) {
    return 0;
  }
  var total = 0.0;
  for (var index = 0; index < rows.length; index += 1) {
    total += rows[index].height;
    if (timelineRowEndsLayerSection(rows, index) && index != rows.length - 1) {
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
  final endFrameExclusive = rawEnd.ceil().clamp(startFrame + 1, durationFrames);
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

Iterable<EngineAnimatedPropertyChannelSnapshot> timelineChannelsForProperty({
  required List<EngineAnimatedPropertyGroupSnapshot> groups,
  required TimelineTransformPropertyId propertyId,
}) sync* {
  for (final group in groups) {
    if (group.domain != propertyId.domain ||
        group.slotIndex != propertyId.slotIndex) {
      continue;
    }
    for (final channel in group.channels) {
      if (channel.componentIndex < propertyId.componentCount) {
        yield channel;
      }
    }
  }
}

bool timelinePropertyIsAnimated({
  required List<EngineAnimatedPropertyGroupSnapshot> groups,
  required TimelineTransformPropertyId propertyId,
}) {
  return timelineChannelsForProperty(
    groups: groups,
    propertyId: propertyId,
  ).isNotEmpty;
}

Map<int, List<EngineAnimationKeyframeSnapshot>> timelineKeyframesByFrame({
  required List<EngineAnimatedPropertyGroupSnapshot> groups,
  required TimelineTransformPropertyId propertyId,
}) {
  final frames = <int, List<EngineAnimationKeyframeSnapshot>>{};
  for (final channel in timelineChannelsForProperty(
    groups: groups,
    propertyId: propertyId,
  )) {
    for (final keyframe in channel.keyframes) {
      frames
          .putIfAbsent(
            keyframe.frameIndex,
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

bool timelinePropertyHasKeyAtFrame({
  required List<EngineAnimatedPropertyGroupSnapshot> groups,
  required TimelineTransformPropertyId propertyId,
  required int frameIndex,
}) {
  return timelineKeyframesByFrame(
    groups: groups,
    propertyId: propertyId,
  ).containsKey(frameIndex);
}

Iterable<TimelineGraphChannelAddress> timelineGraphChannelAddresses({
  required int layerId,
  required List<EngineAnimatedPropertyGroupSnapshot> groups,
  TimelineTransformPropertyId? propertyId,
}) sync* {
  for (final candidate in TimelineTransformPropertyId.values) {
    if (propertyId != null && candidate != propertyId) {
      continue;
    }
    for (final channel in timelineChannelsForProperty(
      groups: groups,
      propertyId: candidate,
    )) {
      yield TimelineGraphChannelAddress(
        layerId: layerId,
        propertyId: candidate,
        componentIndex: channel.componentIndex,
      );
    }
  }
}
