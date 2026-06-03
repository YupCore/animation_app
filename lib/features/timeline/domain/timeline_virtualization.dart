import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';

const double timelineLayerDropSlotHeight = 4;
const int timelineTransformPropertyRowCount = 5;
const int timelineVerticalOverscanRows = 3;
const double timelineHorizontalOverscanPx = 64;
const double timelineExpandedLayerSectionExtent =
    AppDims.timelineTrackRowHeight +
    (AppDims.timelineTransformTreeRowHeight * 11) +
    timelineLayerDropSlotHeight;

enum TimelineVisibleRowKind { layer, group, property }

class TimelineAnimatedPropertyId {
  const TimelineAnimatedPropertyId({
    required this.label,
    required this.domain,
    required this.slotIndex,
    required this.componentCount,
    required this.componentLabels,
    this.transformProperty,
    this.componentIndexFilter,
  });

  factory TimelineAnimatedPropertyId.fromTransform(
    TimelineTransformPropertyId property,
  ) {
    return TimelineAnimatedPropertyId(
      label: property.label,
      domain: property.domain,
      slotIndex: property.slotIndex,
      componentCount: property.componentCount,
      componentLabels: switch (property) {
        TimelineTransformPropertyId.anchorPoint => const ['X', 'Y'],
        TimelineTransformPropertyId.position => const ['X', 'Y'],
        TimelineTransformPropertyId.scale => const ['X', 'Y'],
        TimelineTransformPropertyId.rotation => const ['Rot'],
        TimelineTransformPropertyId.opacity => const ['Opacity'],
      },
      transformProperty: property,
    );
  }

  factory TimelineAnimatedPropertyId.fromEffectParameter({
    required int slotIndex,
    required int componentIndex,
  }) {
    return TimelineAnimatedPropertyId(
      label: timelineEffectParameterLabel(componentIndex),
      domain: EngineAnimatedPropertyDomain.layerEffectParameter,
      slotIndex: slotIndex,
      componentCount: 1,
      componentLabels: const ['Value'],
      componentIndexFilter: componentIndex,
    );
  }

  factory TimelineAnimatedPropertyId.fromKeyframe(
    EngineAnimationKeyframeSnapshot keyframe,
  ) {
    for (final property in TimelineTransformPropertyId.values) {
      if (property.domain == keyframe.domain &&
          property.slotIndex == keyframe.slotIndex) {
        return property.animatedProperty;
      }
    }
    return switch (keyframe.domain) {
      EngineAnimatedPropertyDomain.layerEffectParameter =>
        TimelineAnimatedPropertyId.fromEffectParameter(
          slotIndex: keyframe.slotIndex,
          componentIndex: keyframe.componentIndex,
        ),
      EngineAnimatedPropertyDomain.layerTransform => TimelineAnimatedPropertyId(
        label: 'Property ${keyframe.slotIndex + 1}',
        domain: keyframe.domain,
        slotIndex: keyframe.slotIndex,
        componentCount: 1,
        componentLabels: const ['Value'],
      ),
      EngineAnimatedPropertyDomain.layerOpacity =>
        TimelineTransformPropertyId.opacity.animatedProperty,
    };
  }

  final String label;
  final EngineAnimatedPropertyDomain domain;
  final int slotIndex;
  final int componentCount;
  final List<String> componentLabels;
  final TimelineTransformPropertyId? transformProperty;
  final int? componentIndexFilter;

  String componentLabel(int componentIndex) {
    if (componentIndex < 0 || componentIndex >= componentLabels.length) {
      return 'P${componentIndex + 1}';
    }
    return componentLabels[componentIndex];
  }

  String shortLabelForComponent(int componentIndex) {
    return componentCount <= 1 ? label : '$label ${componentLabel(componentIndex)}';
  }

  String get keyName {
    final transform = transformProperty;
    if (transform != null) {
      return transform.name;
    }
    final component = componentIndexFilter;
    if (domain == EngineAnimatedPropertyDomain.layerEffectParameter &&
        component != null) {
      return 'effect_${slotIndex}_$component';
    }
    return '${domain.name}_$slotIndex';
  }

  @override
  bool operator ==(Object other) {
    return other is TimelineAnimatedPropertyId &&
        other.domain == domain &&
        other.slotIndex == slotIndex &&
        other.componentIndexFilter == componentIndexFilter;
  }

  @override
  int get hashCode => Object.hash(domain, slotIndex, componentIndexFilter);
}

extension TimelineTransformAnimatedPropertyId on TimelineTransformPropertyId {
  TimelineAnimatedPropertyId get animatedProperty =>
      TimelineAnimatedPropertyId.fromTransform(this);
}

class TimelineGraphChannelAddress {
  const TimelineGraphChannelAddress({
    required this.layerId,
    required this.propertyId,
    required this.componentIndex,
  });

  final int layerId;
  final TimelineAnimatedPropertyId propertyId;
  final int componentIndex;

  String get componentLabel => propertyId.componentLabel(componentIndex);

  String get shortLabel => propertyId.shortLabelForComponent(componentIndex);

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
    this.groupKey,
  });

  final TimelineVisibleRowKind kind;
  final EngineLayerSnapshot layer;
  final int visualIndex;
  final int displayOrder;
  final bool expanded;
  final int targetIndexBefore;
  final int targetIndexAfter;
  final double height;
  final TimelineAnimatedPropertyId? propertyId;
  final String? groupKey;

  bool get isLayerRow => kind == TimelineVisibleRowKind.layer;

  bool get isGroupRow => kind == TimelineVisibleRowKind.group;

  bool get isPropertyRow => kind == TimelineVisibleRowKind.property;
}

class TimelineEffectStackEntry {
  const TimelineEffectStackEntry({
    required this.slotIndex,
    required this.label,
    required this.properties,
  });

  final int slotIndex;
  final String label;
  final List<TimelineAnimatedPropertyId> properties;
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
  Map<int, List<EngineAnimatedPropertyGroupSnapshot>> groupsByLayerId = const {},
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
    final groups = groupsByLayerId[layer.id] ?? const [];
    final effectEntries = timelineEffectStackEntries(groups: groups);
    if (effectEntries.isNotEmpty) {
      rows.add(
        TimelineVisibleRow(
          kind: TimelineVisibleRowKind.group,
          layer: layer,
          visualIndex: visualIndex,
          displayOrder: displayOrder,
          expanded: true,
          targetIndexBefore: 0,
          targetIndexAfter: 0,
          height: AppDims.timelineTransformTreeRowHeight,
          groupKey: 'effects',
        ),
      );
      for (final effect in effectEntries) {
        rows.add(
          TimelineVisibleRow(
            kind: TimelineVisibleRowKind.group,
            layer: layer,
            visualIndex: visualIndex,
            displayOrder: displayOrder,
            expanded: true,
            targetIndexBefore: 0,
            targetIndexAfter: 0,
            height: AppDims.timelineTransformTreeRowHeight,
            groupKey: 'effect_${effect.slotIndex}',
          ),
        );
        for (final propertyId in effect.properties) {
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
    }
    rows.add(
      TimelineVisibleRow(
        kind: TimelineVisibleRowKind.group,
        layer: layer,
        visualIndex: visualIndex,
        displayOrder: displayOrder,
        expanded: true,
        targetIndexBefore: 0,
        targetIndexAfter: 0,
        height: AppDims.timelineTransformTreeRowHeight,
        groupKey: 'transform',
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
          propertyId: propertyId.animatedProperty,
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
  required TimelineAnimatedPropertyId propertyId,
}) sync* {
  for (final group in groups) {
    if (group.domain != propertyId.domain ||
        group.slotIndex != propertyId.slotIndex) {
      continue;
    }
    for (final channel in group.channels) {
      final componentFilter = propertyId.componentIndexFilter;
      if (componentFilter != null && channel.componentIndex != componentFilter) {
        continue;
      }
      if (componentFilter != null ||
          channel.componentIndex < propertyId.componentCount) {
        yield channel;
      }
    }
  }
}

bool timelinePropertyIsAnimated({
  required List<EngineAnimatedPropertyGroupSnapshot> groups,
  required TimelineAnimatedPropertyId propertyId,
}) {
  return timelineChannelsForProperty(
    groups: groups,
    propertyId: propertyId,
  ).isNotEmpty;
}

Map<int, List<EngineAnimationKeyframeSnapshot>> timelineKeyframesByFrame({
  required List<EngineAnimatedPropertyGroupSnapshot> groups,
  required TimelineAnimatedPropertyId propertyId,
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
  required TimelineAnimatedPropertyId propertyId,
  required int frameIndex,
}) {
  return timelineKeyframesByFrame(
    groups: groups,
    propertyId: propertyId,
  ).containsKey(frameIndex);
}

Iterable<TimelineAnimatedPropertyId> timelineAnimatedPropertiesForGroups({
  required List<EngineAnimatedPropertyGroupSnapshot> groups,
}) sync* {
  final seen = <TimelineAnimatedPropertyId>{};
  for (final propertyId in TimelineTransformPropertyId.values) {
    if (!timelinePropertyIsAnimated(
      groups: groups,
      propertyId: propertyId.animatedProperty,
    )) {
      continue;
    }
    if (seen.add(propertyId.animatedProperty)) {
      yield propertyId.animatedProperty;
    }
  }
  for (final effect in timelineEffectStackEntries(groups: groups)) {
    for (final propertyId in effect.properties) {
      if (seen.add(propertyId)) {
        yield propertyId;
      }
    }
  }
}

List<TimelineEffectStackEntry> timelineEffectStackEntries({
  required List<EngineAnimatedPropertyGroupSnapshot> groups,
}) {
  final effectGroups = <int, List<int>>{};
  for (final group in groups) {
    if (group.domain != EngineAnimatedPropertyDomain.layerEffectParameter) {
      continue;
    }
    final components = effectGroups.putIfAbsent(group.slotIndex, () => <int>[]);
    for (final channel in group.channels) {
      if (!components.contains(channel.componentIndex)) {
        components.add(channel.componentIndex);
      }
    }
  }
  final orderedSlots = effectGroups.keys.toList()..sort();
  return [
    for (final slotIndex in orderedSlots)
      TimelineEffectStackEntry(
        slotIndex: slotIndex,
        label: timelineEffectLabel(slotIndex),
        properties: [
          for (final componentIndex in (effectGroups[slotIndex]!..sort()))
            TimelineAnimatedPropertyId.fromEffectParameter(
              slotIndex: slotIndex,
              componentIndex: componentIndex,
            ),
        ],
      ),
  ];
}

String timelineEffectLabel(int slotIndex) {
  return slotIndex == 0 ? 'Fast Blur' : 'Fast Blur ${slotIndex + 1}';
}

String timelineEffectParameterLabel(int componentIndex) {
  return switch (componentIndex) {
    0 => 'Radius X',
    1 => 'Radius Y',
    2 => 'Repeat Edge Pixels',
    3 => 'Blend Opacity',
    _ => 'Param ${componentIndex + 1}',
  };
}


Iterable<TimelineGraphChannelAddress> timelineGraphChannelAddresses({
  required int layerId,
  required List<EngineAnimatedPropertyGroupSnapshot> groups,
  TimelineAnimatedPropertyId? propertyId,
}) sync* {
  for (final candidate in timelineAnimatedPropertiesForGroups(groups: groups)) {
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
