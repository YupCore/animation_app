import 'dart:math' as math;

import 'package:animation_app/shared/engine/engine_effect_animation.dart';
import 'package:animation_app/shared/engine/engine_effect_package.dart';
import 'package:animation_app/shared/engine/engine_layer_effect_snapshot.dart';
import 'package:animation_app/features/timeline/domain/timeline_transform_editing.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';

const double timelineLayerDropSlotHeight = 4;
const int timelineTransformPropertyRowCount = 5;
const int timelineVerticalOverscanRows = 3;
const double timelineHorizontalOverscanPx = 64;
const double timelineBezierMinimumFrameDelta = 1e-6;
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
    this.effectInstanceId,
    this.effectParameterId,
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

  factory TimelineAnimatedPropertyId.fromAudio({required int slotIndex}) {
    return TimelineAnimatedPropertyId(
      label: switch (slotIndex) {
        0 => 'Gain',
        1 => 'Pan',
        2 => 'Muted',
        3 => 'Solo',
        _ => 'Audio ${slotIndex + 1}',
      },
      domain: EngineAnimatedPropertyDomain.layerAudio,
      slotIndex: slotIndex,
      componentCount: 1,
      componentLabels: const ['Value'],
    );
  }

  factory TimelineAnimatedPropertyId.fromLayerMask({
    required int slotIndex,
    required int componentIndex,
  }) {
    return TimelineAnimatedPropertyId(
      label: switch (componentIndex) {
        0 => 'Opacity',
        1 => 'Feather',
        _ => 'Mask ${componentIndex + 1}',
      },
      domain: EngineAnimatedPropertyDomain.layerMask,
      slotIndex: slotIndex,
      componentCount: 1,
      componentLabels: const ['Value'],
      componentIndexFilter: componentIndex,
    );
  }

  factory TimelineAnimatedPropertyId.fromEffectParameter({
    required int effectInstanceId,
    required int slotIndex,
    required String label,
    required List<String> componentLabels,
    String? effectParameterId,
    int? componentIndex,
  }) {
    return TimelineAnimatedPropertyId(
      label: label,
      domain: EngineAnimatedPropertyDomain.layerEffect,
      slotIndex: slotIndex,
      componentCount: componentLabels.length,
      componentLabels: List<String>.unmodifiable(componentLabels),
      componentIndexFilter: componentIndex,
      effectInstanceId: effectInstanceId,
      effectParameterId: effectParameterId,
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
      EngineAnimatedPropertyDomain.layerAudio =>
        TimelineAnimatedPropertyId.fromAudio(slotIndex: keyframe.slotIndex),
      EngineAnimatedPropertyDomain.layerMask =>
        TimelineAnimatedPropertyId.fromLayerMask(
          slotIndex: keyframe.slotIndex,
          componentIndex: keyframe.componentIndex,
        ),
      EngineAnimatedPropertyDomain.layerEffect =>
        TimelineAnimatedPropertyId.fromEffectParameter(
          effectInstanceId: keyframe.effectInstanceId ?? 0,
          slotIndex: keyframe.slotIndex,
          label: 'Effect',
          componentLabels: const ['Value'],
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
  final int? effectInstanceId;
  final String? effectParameterId;

  String componentLabel(int componentIndex) {
    if (componentIndex < 0 || componentIndex >= componentLabels.length) {
      return 'P${componentIndex + 1}';
    }
    return componentLabels[componentIndex];
  }

  String shortLabelForComponent(int componentIndex) {
    return componentCount <= 1
        ? label
        : '$label ${componentLabel(componentIndex)}';
  }

  String get keyName {
    final transform = transformProperty;
    if (transform != null) {
      return transform.name;
    }
    final component = componentIndexFilter;
    if (domain == EngineAnimatedPropertyDomain.layerMask && component != null) {
      return 'mask_${slotIndex}_$component';
    }
    final effectId = effectInstanceId;
    if (domain == EngineAnimatedPropertyDomain.layerEffect &&
        effectId != null &&
        effectId > 0) {
      final parameterId = effectParameterId;
      return component == null
          ? 'fx_${effectId}_${parameterId ?? slotIndex}'
          : 'fx_${effectId}_${parameterId ?? slotIndex}_$component';
    }
    return '${domain.name}_$slotIndex';
  }

  @override
  bool operator ==(Object other) {
    return other is TimelineAnimatedPropertyId &&
        other.domain == domain &&
        other.slotIndex == slotIndex &&
        other.componentIndexFilter == componentIndexFilter &&
        other.effectInstanceId == effectInstanceId;
  }

  @override
  int get hashCode =>
      Object.hash(domain, slotIndex, componentIndexFilter, effectInstanceId);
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

class TimelineAnimatedPropertySelection {
  const TimelineAnimatedPropertySelection({
    required this.layerId,
    required this.propertyId,
  });

  final int layerId;
  final TimelineAnimatedPropertyId propertyId;

  @override
  bool operator ==(Object other) {
    return other is TimelineAnimatedPropertySelection &&
        other.layerId == layerId &&
        other.propertyId == propertyId;
  }

  @override
  int get hashCode => Object.hash(layerId, propertyId);
}

class TimelineKeyframeSelection {
  TimelineKeyframeSelection({
    required this.layerId,
    required this.propertyId,
    int? frameIndex,
    int? timeUnits,
  }) : assert(frameIndex != null || timeUnits != null),
       timeUnits = timeUnits ?? frameIndex! * engineAnimationTimeUnitsPerFrame;

  final int layerId;
  final TimelineAnimatedPropertyId propertyId;
  final int timeUnits;

  int get frameIndex => timeUnits ~/ engineAnimationTimeUnitsPerFrame;

  double get frameTime => timeUnits / engineAnimationTimeUnitsPerFrame;

  bool get isFrameAligned => timeUnits % engineAnimationTimeUnitsPerFrame == 0;

  @override
  bool operator ==(Object other) {
    return other is TimelineKeyframeSelection &&
        other.layerId == layerId &&
        other.propertyId == propertyId &&
        other.timeUnits == timeUnits;
  }

  @override
  int get hashCode => Object.hash(layerId, propertyId, timeUnits);
}

class TimelineLayerProperties {
  const TimelineLayerProperties({
    required this.anchorX,
    required this.anchorY,
    required this.positionX,
    required this.positionY,
    required this.scaleX,
    required this.scaleY,
    required this.rotationDegrees,
    required this.opacity,
  });

  final double anchorX;
  final double anchorY;
  final double positionX;
  final double positionY;
  final double scaleX;
  final double scaleY;
  final double rotationDegrees;
  final double opacity;

  double componentValue(TimelineTransformPropertyId propertyId, int component) {
    return switch (propertyId) {
      TimelineTransformPropertyId.anchorPoint =>
        component == 0 ? anchorX : anchorY,
      TimelineTransformPropertyId.position =>
        component == 0 ? positionX : positionY,
      TimelineTransformPropertyId.scale => component == 0 ? scaleX : scaleY,
      TimelineTransformPropertyId.rotation => rotationDegrees,
      TimelineTransformPropertyId.opacity => opacity,
    };
  }

  @override
  bool operator ==(Object other) {
    return other is TimelineLayerProperties &&
        other.anchorX == anchorX &&
        other.anchorY == anchorY &&
        other.positionX == positionX &&
        other.positionY == positionY &&
        other.scaleX == scaleX &&
        other.scaleY == scaleY &&
        other.rotationDegrees == rotationDegrees &&
        other.opacity == opacity;
  }

  @override
  int get hashCode => Object.hash(
    anchorX,
    anchorY,
    positionX,
    positionY,
    scaleX,
    scaleY,
    rotationDegrees,
    opacity,
  );

  /// Resets the layer to identity: anchored at the composition center
  /// (or the source composition center for nested comps), with no
  /// translation, no rotation, no scale, and full opacity. The anchor
  /// is resolved by [defaultTimelineLayerAnchor] when [projectSnapshot]
  /// is provided, otherwise the layer's own anchor is used.
  factory TimelineLayerProperties.identityForLayer(
    EngineLayerSnapshot layer, {
    EngineProjectSnapshot? projectSnapshot,
  }) {
    final (anchorX, anchorY) = defaultTimelineLayerAnchor(
      layer: layer,
      projectSnapshot: projectSnapshot,
    );
    return TimelineLayerProperties(
      anchorX: anchorX,
      anchorY: anchorY,
      positionX: 0,
      positionY: 0,
      scaleX: 1,
      scaleY: 1,
      rotationDegrees: 0,
      opacity: 1,
    );
  }
}

class TimelineAudioLayerProperties {
  const TimelineAudioLayerProperties({
    required this.gain,
    required this.pan,
    required this.muted,
    required this.solo,
  });

  final double gain;
  final double pan;
  final bool muted;
  final bool solo;

  TimelineAudioLayerProperties copyWith({
    double? gain,
    double? pan,
    bool? muted,
    bool? solo,
  }) {
    return TimelineAudioLayerProperties(
      gain: gain ?? this.gain,
      pan: pan ?? this.pan,
      muted: muted ?? this.muted,
      solo: solo ?? this.solo,
    );
  }

  @override
  bool operator ==(Object other) {
    return other is TimelineAudioLayerProperties &&
        other.gain == gain &&
        other.pan == pan &&
        other.muted == muted &&
        other.solo == solo;
  }

  @override
  int get hashCode => Object.hash(gain, pan, muted, solo);
}

class TimelineCelTransform {
  const TimelineCelTransform({
    required this.positionX,
    required this.positionY,
    required this.scaleX,
    required this.scaleY,
    required this.rotationDegrees,
  });

  final double positionX;
  final double positionY;
  final double scaleX;
  final double scaleY;
  final double rotationDegrees;

  TimelineCelTransform copyWith({
    double? positionX,
    double? positionY,
    double? scaleX,
    double? scaleY,
    double? rotationDegrees,
  }) {
    return TimelineCelTransform(
      positionX: positionX ?? this.positionX,
      positionY: positionY ?? this.positionY,
      scaleX: scaleX ?? this.scaleX,
      scaleY: scaleY ?? this.scaleY,
      rotationDegrees: rotationDegrees ?? this.rotationDegrees,
    );
  }

  @override
  bool operator ==(Object other) {
    return other is TimelineCelTransform &&
        other.positionX == positionX &&
        other.positionY == positionY &&
        other.scaleX == scaleX &&
        other.scaleY == scaleY &&
        other.rotationDegrees == rotationDegrees;
  }

  @override
  int get hashCode =>
      Object.hash(positionX, positionY, scaleX, scaleY, rotationDegrees);
}

class TimelineDerivedPropertyState {
  const TimelineDerivedPropertyState({
    this.animated = false,
    this.selected = false,
    this.keyAtCurrentFrame = false,
    this.canJumpToPreviousKey = false,
    this.canJumpToNextKey = false,
  });

  static const empty = TimelineDerivedPropertyState();

  final bool animated;
  final bool selected;
  final bool keyAtCurrentFrame;
  final bool canJumpToPreviousKey;
  final bool canJumpToNextKey;
}

class TimelineGraphSeriesEntry {
  const TimelineGraphSeriesEntry({
    required this.address,
    required this.label,
    required this.keyframes,
  });

  final TimelineGraphChannelAddress address;
  final String label;
  final List<EngineAnimationKeyframeSnapshot> keyframes;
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

class TimelineVisibleFrameWindow {
  const TimelineVisibleFrameWindow({
    required this.startFrame,
    required this.endFrameExclusive,
  });

  final int startFrame;
  final int endFrameExclusive;
}

double timelineEvaluateChannelValueAtFrame(
  List<EngineAnimationKeyframeSnapshot> keyframes,
  int frameIndex,
) {
  if (keyframes.isEmpty) {
    return 0;
  }
  final sampleTimeUnits = frameIndex * engineAnimationTimeUnitsPerFrame;
  var previous = keyframes.first;
  if (sampleTimeUnits <= previous.timeUnits) {
    return previous.value;
  }
  for (var index = 1; index < keyframes.length; index += 1) {
    final next = keyframes[index];
    if (sampleTimeUnits > next.timeUnits) {
      previous = next;
      continue;
    }
    if (sampleTimeUnits == next.timeUnits) {
      return next.value;
    }
    final frameDeltaUnits = next.timeUnits - previous.timeUnits;
    if (frameDeltaUnits <= 0) {
      return next.value;
    }
    if (previous.interpolation == EngineAnimationInterpolationMode.hold) {
      return previous.value;
    }
    final t = ((sampleTimeUnits - previous.timeUnits) / frameDeltaUnits).clamp(
      0.0,
      1.0,
    );
    if (previous.interpolation == EngineAnimationInterpolationMode.linear) {
      return previous.value + (next.value - previous.value) * t;
    }
    return timelineEvaluateBezierSegmentValue(
      previous,
      next,
      sampleTimeUnits / engineAnimationTimeUnitsPerFrame,
    );
  }
  return keyframes.last.value;
}

class TimelineBezierSegmentGeometry {
  const TimelineBezierSegmentGeometry({
    required this.outFrameDelta,
    required this.inFrameDelta,
  });

  final double outFrameDelta;
  final double inFrameDelta;
}

TimelineBezierSegmentGeometry timelineBezierSegmentGeometry(
  EngineAnimationKeyframeSnapshot current,
  EngineAnimationKeyframeSnapshot next,
) {
  final segmentFrameDelta = next.frameTime - current.frameTime;
  if (segmentFrameDelta <= 1e-6) {
    return const TimelineBezierSegmentGeometry(
      outFrameDelta: 1e-6,
      inFrameDelta: 1e-6,
    );
  }
  final outFrameDelta = _timelineResolveHandleFrameDelta(
    current.outTangentFrameDelta,
    segmentFrameDelta,
  );
  final inFrameDelta = _timelineResolveHandleFrameDelta(
    next.inTangentFrameDelta,
    segmentFrameDelta,
  );
  return TimelineBezierSegmentGeometry(
    outFrameDelta: outFrameDelta,
    inFrameDelta: inFrameDelta,
  );
}

double _timelineResolveHandleFrameDelta(
  double storedFrameDelta,
  double segmentFrameDelta,
) {
  if (storedFrameDelta == 0) {
    return segmentFrameDelta / 3;
  }
  return timelineClampBezierHandleFrameDelta(
    storedFrameDelta,
    segmentFrameDelta,
  );
}

double timelineClampBezierHandleFrameDelta(
  double frameDelta,
  double segmentFrameDelta, {
  double minimumFrameDelta = timelineBezierMinimumFrameDelta,
}) {
  if (segmentFrameDelta <= timelineBezierMinimumFrameDelta) {
    return timelineBezierMinimumFrameDelta;
  }
  final minFrameDelta = math.min(minimumFrameDelta, segmentFrameDelta);
  return frameDelta.abs().clamp(minFrameDelta, segmentFrameDelta).toDouble();
}

double timelineEvaluateBezierSegmentValue(
  EngineAnimationKeyframeSnapshot current,
  EngineAnimationKeyframeSnapshot next,
  double frameTime,
) {
  final u = timelineBezierSegmentParameterForFrame(current, next, frameTime);
  final geometry = timelineBezierSegmentGeometry(current, next);
  final p0 = current.value;
  final p1 = current.value + current.outTangentSlope * geometry.outFrameDelta;
  final p2 = next.value - next.inTangentSlope * geometry.inFrameDelta;
  final p3 = next.value;
  return _timelineCubic(p0, p1, p2, p3, u);
}

double timelineEvaluateBezierSegmentSpeed(
  EngineAnimationKeyframeSnapshot current,
  EngineAnimationKeyframeSnapshot next,
  double frameTime,
) {
  if (current.interpolation == EngineAnimationInterpolationMode.hold) {
    return 0.0;
  }
  final segmentFrameDelta = next.frameTime - current.frameTime;
  if (segmentFrameDelta <= 1e-6) {
    return 0.0;
  }
  if (current.interpolation == EngineAnimationInterpolationMode.linear) {
    return (next.value - current.value) / segmentFrameDelta;
  }
  final u = timelineBezierSegmentParameterForFrame(current, next, frameTime);
  final geometry = timelineBezierSegmentGeometry(current, next);
  final x0 = current.frameTime;
  final x1 = current.frameTime + geometry.outFrameDelta;
  final x2 = next.frameTime - geometry.inFrameDelta;
  final x3 = next.frameTime;
  final y0 = current.value;
  final y1 = current.value + current.outTangentSlope * geometry.outFrameDelta;
  final y2 = next.value - next.inTangentSlope * geometry.inFrameDelta;
  final y3 = next.value;
  final dx = _timelineCubicDerivative(x0, x1, x2, x3, u);
  if (dx.abs() <= 1e-6) {
    return 0.0;
  }
  final dy = _timelineCubicDerivative(y0, y1, y2, y3, u);
  return dy / dx;
}

double timelineBezierSegmentParameterForFrame(
  EngineAnimationKeyframeSnapshot current,
  EngineAnimationKeyframeSnapshot next,
  double frameTime,
) {
  final segmentFrameDelta = next.frameTime - current.frameTime;
  if (segmentFrameDelta <= 1e-6) {
    return 0.0;
  }
  final clampedFrame = frameTime
      .clamp(current.frameTime, next.frameTime)
      .toDouble();
  final linearT = ((clampedFrame - current.frameTime) / segmentFrameDelta)
      .clamp(0.0, 1.0)
      .toDouble();
  return _timelineSolveBezierParameterForFrame(
    current,
    next,
    clampedFrame,
    preferredT: linearT,
  );
}

double _timelineSolveBezierParameterForFrame(
  EngineAnimationKeyframeSnapshot current,
  EngineAnimationKeyframeSnapshot next,
  double frameTime, {
  required double preferredT,
}) {
  final geometry = timelineBezierSegmentGeometry(current, next);
  final x0 = current.frameTime;
  final x1 = current.frameTime + geometry.outFrameDelta;
  final x2 = next.frameTime - geometry.inFrameDelta;
  final x3 = next.frameTime;
  final roots = <double>[];
  var previousT = 0.0;
  var previousValue = _timelineCubic(x0, x1, x2, x3, previousT) - frameTime;
  if (previousValue.abs() <= 1e-7) {
    roots.add(previousT);
  }
  const steps = 96;
  for (var index = 1; index <= steps; index += 1) {
    final t = index / steps;
    final value = _timelineCubic(x0, x1, x2, x3, t) - frameTime;
    if (value.abs() <= 1e-7) {
      roots.add(t);
    } else if (previousValue.sign != value.sign) {
      roots.add(
        _timelineBisectBezierParameter(x0, x1, x2, x3, frameTime, previousT, t),
      );
    }
    previousT = t;
    previousValue = value;
  }
  if (roots.isEmpty) {
    return preferredT;
  }
  roots.sort();
  var best = roots.first;
  var bestDistance = (best - preferredT).abs();
  for (final root in roots.skip(1)) {
    final distance = (root - preferredT).abs();
    if (distance < bestDistance) {
      best = root;
      bestDistance = distance;
    }
  }
  return best;
}

double _timelineBisectBezierParameter(
  double x0,
  double x1,
  double x2,
  double x3,
  double frameTime,
  double low,
  double high,
) {
  var lowValue = _timelineCubic(x0, x1, x2, x3, low) - frameTime;
  var highValue = _timelineCubic(x0, x1, x2, x3, high) - frameTime;
  for (var i = 0; i < 28; i += 1) {
    final mid = (low + high) / 2;
    final value = _timelineCubic(x0, x1, x2, x3, mid) - frameTime;
    if (value.abs() <= 1e-7) {
      return mid;
    }
    if (lowValue.sign == value.sign) {
      low = mid;
      lowValue = value;
    } else {
      high = mid;
      highValue = value;
    }
  }
  return lowValue.abs() < highValue.abs() ? low : high;
}

double _timelineCubic(double p0, double p1, double p2, double p3, double t) {
  final inverse = 1 - t;
  return inverse * inverse * inverse * p0 +
      3 * inverse * inverse * t * p1 +
      3 * inverse * t * t * p2 +
      t * t * t * p3;
}

double _timelineCubicDerivative(
  double p0,
  double p1,
  double p2,
  double p3,
  double t,
) {
  final inverse = 1 - t;
  return 3 * inverse * inverse * (p1 - p0) +
      6 * inverse * t * (p2 - p1) +
      3 * t * t * (p3 - p2);
}

List<TimelineVisibleRow> timelineVisibleRows({
  required List<EngineLayerSnapshot> layers,
  required Set<int> expandedLayerIds,
  required Set<int> expandedTransformLayerIds,
  required Set<int> expandedEffectLayerIds,
  required Set<int> expandedMaskLayerIds,
  Set<String> expandedEffectInstanceKeys = const {},
  Set<String> collapsedMaskSlotKeys = const {},
  required String searchQuery,
  Map<int, List<EngineAnimatedPropertyGroupSnapshot>> groupsByLayerId =
      const {},
  Map<int, EngineLayerMaskStackSnapshot> maskStacksByTargetLayerId = const {},
  Map<int, EngineLayerEffectStackSnapshot> effectStacksByLayerId = const {},
  Map<String, EngineEffectPackageInfo> effectPackagesById = const {},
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
    final transformExpanded = expandedTransformLayerIds.contains(layer.id);
    final effectsExpanded = expandedEffectLayerIds.contains(layer.id);
    final masksExpanded = expandedMaskLayerIds.contains(layer.id);
    final effectStack = effectStacksByLayerId[layer.id];
    final hasEffects = layer.fxCount > 0;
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
    if (hasEffects) {
      rows.add(
        TimelineVisibleRow(
          kind: TimelineVisibleRowKind.group,
          layer: layer,
          visualIndex: visualIndex,
          displayOrder: displayOrder,
          expanded: effectsExpanded,
          targetIndexBefore: 0,
          targetIndexAfter: 0,
          height: AppDims.timelineTransformTreeRowHeight,
          groupKey: 'effects',
        ),
      );
      if (effectsExpanded) {
        for (final effect
            in effectStack?.effects ?? const <EngineLayerEffectSnapshot>[]) {
          final effectExpanded = expandedEffectInstanceKeys.contains(
            '${layer.id}:${effect.effectInstanceId}',
          );
          rows.add(
            TimelineVisibleRow(
              kind: TimelineVisibleRowKind.group,
              layer: layer,
              visualIndex: visualIndex,
              displayOrder: displayOrder,
              expanded: effectExpanded,
              targetIndexBefore: 0,
              targetIndexAfter: 0,
              height: AppDims.timelineTransformTreeRowHeight,
              groupKey: 'effect_${effect.effectInstanceId}',
            ),
          );
          if (!effectExpanded) {
            continue;
          }
          for (final descriptor in buildEffectAnimatedPropertyDescriptorsForEffect(
            effect: effect,
            package: effectPackagesById[effect.effectId],
          )) {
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
                propertyId: descriptor.propertyId,
              ),
            );
          }
        }
      }
    }
    if (layer.kind != EngineLayerKind.audio) {
      rows.add(
        TimelineVisibleRow(
          kind: TimelineVisibleRowKind.group,
          layer: layer,
          visualIndex: visualIndex,
          displayOrder: displayOrder,
          expanded: masksExpanded,
          targetIndexBefore: 0,
          targetIndexAfter: 0,
          height: AppDims.timelineTransformTreeRowHeight,
          groupKey: 'masks',
        ),
      );
      if (masksExpanded) {
        final slots =
            maskStacksByTargetLayerId[layer.id]?.slots ??
            const <EngineLayerMaskSlotSnapshot>[];
        for (var slotIndex = 0; slotIndex < slots.length; slotIndex += 1) {
          final slot = slots[slotIndex];
          final slotExpanded = !collapsedMaskSlotKeys.contains(
            '${layer.id}:${slot.slotId}',
          );
          rows.add(
            TimelineVisibleRow(
              kind: TimelineVisibleRowKind.group,
              layer: layer,
              visualIndex: visualIndex,
              displayOrder: displayOrder,
              expanded: slotExpanded,
              targetIndexBefore: 0,
              targetIndexAfter: 0,
              height: AppDims.timelineTransformTreeRowHeight,
              groupKey: 'mask_$slotIndex',
            ),
          );
          if (!slotExpanded) {
            continue;
          }
          for (final componentIndex in const [0, 1]) {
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
                propertyId: TimelineAnimatedPropertyId.fromLayerMask(
                  slotIndex: slotIndex,
                  componentIndex: componentIndex,
                ),
              ),
            );
          }
        }
      }
    }
    final audioLayer = layer.kind == EngineLayerKind.audio;
    rows.add(
      TimelineVisibleRow(
        kind: TimelineVisibleRowKind.group,
        layer: layer,
        visualIndex: visualIndex,
        displayOrder: displayOrder,
        targetIndexBefore: 0,
        targetIndexAfter: 0,
        height: AppDims.timelineTransformTreeRowHeight,
        groupKey: audioLayer ? 'audio' : 'transform',
        expanded: transformExpanded,
      ),
    );
    if (transformExpanded) {
      if (audioLayer) {
        for (final slotIndex in const [0, 1, 2, 3]) {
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
              propertyId: TimelineAnimatedPropertyId.fromAudio(
                slotIndex: slotIndex,
              ),
            ),
          );
        }
      } else {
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
        group.slotIndex != propertyId.slotIndex ||
        group.effectInstanceId != propertyId.effectInstanceId) {
      continue;
    }
    for (final channel in group.channels) {
      final componentFilter = propertyId.componentIndexFilter;
      if (componentFilter != null &&
          channel.componentIndex != componentFilter) {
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

bool timelinePropertyHasKeyAtTime({
  required List<EngineAnimatedPropertyGroupSnapshot> groups,
  required TimelineAnimatedPropertyId propertyId,
  required int timeUnits,
}) {
  for (final channel in timelineChannelsForProperty(
    groups: groups,
    propertyId: propertyId,
  )) {
    for (final keyframe in channel.keyframes) {
      if (keyframe.timeUnits == timeUnits) {
        return true;
      }
    }
  }
  return false;
}

Set<TimelineKeyframeSelection> timelineKeyframeSelectionsAtFrame({
  required int layerId,
  required List<EngineAnimatedPropertyGroupSnapshot> groups,
  required TimelineAnimatedPropertyId propertyId,
  required int frameIndex,
}) {
  final selections = <TimelineKeyframeSelection>{};
  for (final channel in timelineChannelsForProperty(
    groups: groups,
    propertyId: propertyId,
  )) {
    for (final keyframe in channel.keyframes) {
      if (keyframe.frameIndex != frameIndex) {
        continue;
      }
      selections.add(
        TimelineKeyframeSelection(
          layerId: layerId,
          propertyId: propertyId,
          timeUnits: keyframe.timeUnits,
        ),
      );
    }
  }
  return selections;
}

Map<int, List<EngineAnimationKeyframeSnapshot>> timelineKeyframesByTimeUnits({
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

TimelineDerivedPropertyState timelineDerivedPropertyState({
  required List<EngineAnimatedPropertyGroupSnapshot> groups,
  required TimelineAnimatedPropertyId propertyId,
  required int activeFrame,
  required bool selected,
}) {
  final keyedFrames = timelineKeyframesByFrame(
    groups: groups,
    propertyId: propertyId,
  ).keys;
  return TimelineDerivedPropertyState(
    animated: timelinePropertyIsAnimated(
      groups: groups,
      propertyId: propertyId,
    ),
    selected: selected,
    keyAtCurrentFrame: keyedFrames.contains(activeFrame),
    canJumpToPreviousKey: keyedFrames.any((frame) => frame < activeFrame),
    canJumpToNextKey: keyedFrames.any((frame) => frame > activeFrame),
  );
}

TimelineLayerProperties timelineLayerPropertiesFromLayer(
  EngineLayerSnapshot layer,
) {
  return TimelineLayerProperties(
    anchorX: layer.anchorX,
    anchorY: layer.anchorY,
    positionX: layer.positionX,
    positionY: layer.positionY,
    scaleX: layer.scaleX,
    scaleY: layer.scaleY,
    rotationDegrees: layer.rotationDegrees,
    opacity: layer.opacity,
  );
}

double timelineSamplePropertyComponentValue({
  required EngineLayerSnapshot layer,
  required List<EngineAnimatedPropertyGroupSnapshot> groups,
  required TimelineAnimatedPropertyId propertyId,
  required int componentIndex,
  required int frameIndex,
}) {
  final transformProperty = propertyId.transformProperty;
  if (transformProperty != null) {
    final base = timelineLayerPropertiesFromLayer(layer);
    final channels = timelineChannelsForProperty(
      groups: groups,
      propertyId: propertyId,
    );
    for (final channel in channels) {
      if (channel.componentIndex != componentIndex ||
          channel.keyframes.isEmpty) {
        continue;
      }
      return timelineEvaluateChannelValueAtFrame(channel.keyframes, frameIndex);
    }
    return base.componentValue(transformProperty, componentIndex);
  }
  for (final channel in timelineChannelsForProperty(
    groups: groups,
    propertyId: propertyId,
  )) {
    if (channel.componentIndex != componentIndex || channel.keyframes.isEmpty) {
      continue;
    }
    return timelineEvaluateChannelValueAtFrame(channel.keyframes, frameIndex);
  }
  if (propertyId.domain == EngineAnimatedPropertyDomain.layerAudio) {
    return switch (propertyId.slotIndex) {
      0 => layer.audioGain,
      1 => layer.audioPan,
      2 => layer.audioMuted ? 1 : 0,
      3 => layer.audioSolo ? 1 : 0,
      _ => 0,
    };
  }
  if (propertyId.domain == EngineAnimatedPropertyDomain.layerEffect) {
    return 0;
  }
  return 0;
}

TimelineLayerProperties timelineSampleLayerProperties({
  required EngineLayerSnapshot layer,
  required List<EngineAnimatedPropertyGroupSnapshot> groups,
  required int frameIndex,
}) {
  return TimelineLayerProperties(
    anchorX: timelineSamplePropertyComponentValue(
      layer: layer,
      groups: groups,
      propertyId: TimelineTransformPropertyId.anchorPoint.animatedProperty,
      componentIndex: 0,
      frameIndex: frameIndex,
    ),
    anchorY: timelineSamplePropertyComponentValue(
      layer: layer,
      groups: groups,
      propertyId: TimelineTransformPropertyId.anchorPoint.animatedProperty,
      componentIndex: 1,
      frameIndex: frameIndex,
    ),
    positionX: timelineSamplePropertyComponentValue(
      layer: layer,
      groups: groups,
      propertyId: TimelineTransformPropertyId.position.animatedProperty,
      componentIndex: 0,
      frameIndex: frameIndex,
    ),
    positionY: timelineSamplePropertyComponentValue(
      layer: layer,
      groups: groups,
      propertyId: TimelineTransformPropertyId.position.animatedProperty,
      componentIndex: 1,
      frameIndex: frameIndex,
    ),
    scaleX: timelineSamplePropertyComponentValue(
      layer: layer,
      groups: groups,
      propertyId: TimelineTransformPropertyId.scale.animatedProperty,
      componentIndex: 0,
      frameIndex: frameIndex,
    ),
    scaleY: timelineSamplePropertyComponentValue(
      layer: layer,
      groups: groups,
      propertyId: TimelineTransformPropertyId.scale.animatedProperty,
      componentIndex: 1,
      frameIndex: frameIndex,
    ),
    rotationDegrees: timelineSamplePropertyComponentValue(
      layer: layer,
      groups: groups,
      propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
      componentIndex: 0,
      frameIndex: frameIndex,
    ),
    opacity: timelineSamplePropertyComponentValue(
      layer: layer,
      groups: groups,
      propertyId: TimelineTransformPropertyId.opacity.animatedProperty,
      componentIndex: 0,
      frameIndex: frameIndex,
    ),
  );
}

TimelineAudioLayerProperties timelineSampleAudioLayerProperties({
  required EngineLayerSnapshot layer,
  required List<EngineAnimatedPropertyGroupSnapshot> groups,
  required int frameIndex,
}) {
  return TimelineAudioLayerProperties(
    gain: timelineSamplePropertyComponentValue(
      layer: layer,
      groups: groups,
      propertyId: TimelineAnimatedPropertyId.fromAudio(slotIndex: 0),
      componentIndex: 0,
      frameIndex: frameIndex,
    ),
    pan: timelineSamplePropertyComponentValue(
      layer: layer,
      groups: groups,
      propertyId: TimelineAnimatedPropertyId.fromAudio(slotIndex: 1),
      componentIndex: 0,
      frameIndex: frameIndex,
    ),
    muted:
        timelineSamplePropertyComponentValue(
          layer: layer,
          groups: groups,
          propertyId: TimelineAnimatedPropertyId.fromAudio(slotIndex: 2),
          componentIndex: 0,
          frameIndex: frameIndex,
        ) >=
        0.5,
    solo:
        timelineSamplePropertyComponentValue(
          layer: layer,
          groups: groups,
          propertyId: TimelineAnimatedPropertyId.fromAudio(slotIndex: 3),
          componentIndex: 0,
          frameIndex: frameIndex,
        ) >=
        0.5,
  );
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
  for (final slotIndex in const [0, 1, 2, 3]) {
    final propertyId = TimelineAnimatedPropertyId.fromAudio(
      slotIndex: slotIndex,
    );
    if (!timelinePropertyIsAnimated(groups: groups, propertyId: propertyId)) {
      continue;
    }
    if (seen.add(propertyId)) {
      yield propertyId;
    }
  }
  final maskGroups = <int, List<int>>{};
  for (final group in groups) {
    if (group.domain == EngineAnimatedPropertyDomain.layerEffect) {
      final componentLabels = <int, String>{};
      for (final channel in group.channels) {
        componentLabels[channel.componentIndex] = 'Value';
      }
      final orderedComponents = componentLabels.keys.toList()..sort();
      final propertyId = TimelineAnimatedPropertyId.fromEffectParameter(
        effectInstanceId: group.effectInstanceId ?? 0,
        slotIndex: group.slotIndex,
        label: 'Effect',
        componentLabels: [
          for (final componentIndex in orderedComponents)
            componentLabels[componentIndex]!,
        ],
      );
      if (seen.add(propertyId)) {
        yield propertyId;
      }
      continue;
    }
    if (group.domain != EngineAnimatedPropertyDomain.layerMask) {
      continue;
    }
    final components = maskGroups.putIfAbsent(group.slotIndex, () => <int>[]);
    for (final channel in group.channels) {
      if (!components.contains(channel.componentIndex)) {
        components.add(channel.componentIndex);
      }
    }
  }
  final orderedMaskSlots = maskGroups.keys.toList()..sort();
  for (final slotIndex in orderedMaskSlots) {
    final components = maskGroups[slotIndex]!..sort();
    for (final componentIndex in components) {
      final propertyId = TimelineAnimatedPropertyId.fromLayerMask(
        slotIndex: slotIndex,
        componentIndex: componentIndex,
      );
      if (seen.add(propertyId)) {
        yield propertyId;
      }
    }
  }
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

TimelineGraphChannelAddress? timelineFirstGraphChannelForProperty({
  required int layerId,
  required List<EngineAnimatedPropertyGroupSnapshot> groups,
  required TimelineAnimatedPropertyId propertyId,
}) {
  for (final address in timelineGraphChannelAddresses(
    layerId: layerId,
    groups: groups,
    propertyId: propertyId,
  )) {
    return address;
  }
  return null;
}

bool timelineGraphChannelExists({
  required TimelineGraphChannelAddress address,
  required Map<int, List<EngineAnimatedPropertyGroupSnapshot>> groupsByLayerId,
}) {
  final groups = groupsByLayerId[address.layerId] ?? const [];
  for (final candidate in timelineGraphChannelAddresses(
    layerId: address.layerId,
    groups: groups,
    propertyId: address.propertyId,
  )) {
    if (candidate == address) {
      return true;
    }
  }
  return false;
}

List<TimelineGraphSeriesEntry> timelineGraphSeriesForLayers({
  required List<EngineLayerSnapshot> layers,
  required Map<int, List<EngineAnimatedPropertyGroupSnapshot>> groupsByLayerId,
  TimelineAnimatedPropertySelection? selectedProperty,
  Set<TimelineAnimatedPropertySelection> selectedProperties = const {},
  Set<TimelineKeyframeSelection> selectedKeyframes = const {},
  bool selectedOnly = false,
  Set<TimelineGraphChannelAddress> hiddenChannels = const {},
}) {
  final built = <TimelineGraphSeriesEntry>[];
  for (final layer in layers.reversed) {
    final groups = groupsByLayerId[layer.id] ?? const [];
    built.addAll(
      timelineGraphSeries(
        layerId: layer.id,
        groups: groups,
        selectedProperty: selectedProperty,
        selectedProperties: selectedProperties,
        selectedKeyframes: selectedKeyframes,
        selectedOnly: selectedOnly,
        hiddenChannels: hiddenChannels,
      ),
    );
  }
  return built;
}

List<TimelineGraphSeriesEntry> timelineGraphSeries({
  required int layerId,
  required List<EngineAnimatedPropertyGroupSnapshot> groups,
  TimelineAnimatedPropertySelection? selectedProperty,
  Set<TimelineAnimatedPropertySelection> selectedProperties = const {},
  Set<TimelineKeyframeSelection> selectedKeyframes = const {},
  bool selectedOnly = false,
  Set<TimelineGraphChannelAddress> hiddenChannels = const {},
}) {
  final selectedPropertyIds = {
    for (final selection in selectedProperties)
      if (selection.layerId == layerId) selection.propertyId,
    if (selectedProperty != null && selectedProperty.layerId == layerId)
      selectedProperty.propertyId,
    for (final selection in selectedKeyframes)
      if (selection.layerId == layerId) selection.propertyId,
  };
  // "Selected properties only" mode: filter to the explicitly selected
  // properties on this layer. If nothing is selected, show no curves at
  // all (so the empty-state hint can prompt the user to pick a property
  // from the layer names panel).
  final propertyFilter = selectedOnly ? selectedPropertyIds : null;
  final built = <TimelineGraphSeriesEntry>[];
  for (final address in timelineGraphChannelAddresses(
    layerId: layerId,
    groups: groups,
  )) {
    if (propertyFilter != null &&
        !propertyFilter.contains(address.propertyId)) {
      continue;
    }
    if (hiddenChannels.contains(address)) {
      continue;
    }
    final channel = timelineChannelsForProperty(
      groups: groups,
      propertyId: address.propertyId,
    ).where((candidate) => candidate.componentIndex == address.componentIndex);
    if (channel.isEmpty || channel.first.keyframes.isEmpty) {
      continue;
    }
    built.add(
      TimelineGraphSeriesEntry(
        address: address,
        label: address.shortLabel,
        keyframes: channel.first.keyframes,
      ),
    );
  }
  return built;
}
