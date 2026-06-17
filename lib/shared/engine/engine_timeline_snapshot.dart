import 'package:flutter/services.dart';

const int engineAnimationTimeUnitsPerFrame = 1000000;

enum EngineOnionSkinSampling {
  byTimelineFrame(0),
  byDistinctDrawing(1);

  const EngineOnionSkinSampling(this.value);
  final int value;
}

enum EngineOnionSkinColorMode {
  color(0),
  halfColor(1),
  monochrome(2);

  const EngineOnionSkinColorMode(this.value);
  final int value;

  static EngineOnionSkinColorMode fromValue(int value) {
    for (final mode in EngineOnionSkinColorMode.values) {
      if (mode.value == value) {
        return mode;
      }
    }
    throw const FormatException('unsupported onion color mode');
  }
}

enum EngineExposureCreationMode {
  holdUntilNext(0),
  singleFrame(1),
  fixedExposure(2),
  shiftReplace(3);

  const EngineExposureCreationMode(this.value);
  final int value;

  static EngineExposureCreationMode fromValue(int value) {
    for (final mode in EngineExposureCreationMode.values) {
      if (mode.value == value) {
        return mode;
      }
    }
    throw const FormatException('unsupported exposure creation mode');
  }
}

enum EnginePrePostBehavior {
  none(0),
  hold(1),
  loop(2),
  pingPong(3);

  const EnginePrePostBehavior(this.value);
  final int value;

  static EnginePrePostBehavior fromValue(int value) {
    for (final behavior in EnginePrePostBehavior.values) {
      if (behavior.value == value) {
        return behavior;
      }
    }
    throw const FormatException('unsupported pre/post behavior');
  }
}

enum EngineAnimatedPropertyDomain {
  layerTransform(0),
  layerOpacity(1),
  layerEffect(2),
  layerAudio(3),
  layerMask(4);

  const EngineAnimatedPropertyDomain(this.value);
  final int value;

  static EngineAnimatedPropertyDomain fromValue(int value) {
    for (final domain in EngineAnimatedPropertyDomain.values) {
      if (domain.value == value) {
        return domain;
      }
    }
    throw const FormatException('unsupported animated property domain');
  }
}

enum EngineAnimationInterpolationMode {
  hold(0),
  linear(1),
  autoBezier(2),
  continuousBezier(3),
  manualBezier(4);

  const EngineAnimationInterpolationMode(this.value);
  final int value;

  static EngineAnimationInterpolationMode fromValue(int value) {
    for (final interpolation in EngineAnimationInterpolationMode.values) {
      if (interpolation.value == value) {
        return interpolation;
      }
    }
    throw const FormatException('unsupported animation interpolation');
  }
}

enum EngineAnimationTangentMode {
  auto(0),
  continuous(1),
  manual(2),
  vector(3),
  autoClamped(4);

  const EngineAnimationTangentMode(this.value);
  final int value;

  static EngineAnimationTangentMode fromValue(int value) {
    for (final mode in EngineAnimationTangentMode.values) {
      if (mode.value == value) {
        return mode;
      }
    }
    throw const FormatException('unsupported animation tangent mode');
  }
}

class EngineExposureSpanSnapshot {
  const EngineExposureSpanSnapshot({
    required this.compositionId,
    required this.layerId,
    required this.start,
    required this.length,
    required this.drawingId,
    required this.isBlank,
  });

  final int compositionId;
  final int layerId;
  final int start;
  final int length;
  final int drawingId;
  final bool isBlank;

  int get endExclusive => start + length;

  factory EngineExposureSpanSnapshot.fromMethodChannelMap(
    Map<dynamic, dynamic> map,
  ) {
    final compositionId = map['compositionId'];
    final layerId = map['layerId'];
    final start = map['start'];
    final length = map['length'];
    final drawingId = map['drawingId'];
    final isBlank = map['isBlank'];
    if (compositionId is! int || compositionId <= 0) {
      throw const FormatException('exposure compositionId must be > 0');
    }
    if (layerId is! int || layerId <= 0) {
      throw const FormatException('exposure layerId must be > 0');
    }
    if (start is! int || start < 0) {
      throw const FormatException('exposure start must be >= 0');
    }
    if (length is! int || length <= 0) {
      throw const FormatException('exposure length must be > 0');
    }
    if (isBlank is! bool) {
      throw const FormatException('exposure isBlank must be bool');
    }
    if (drawingId is! int) {
      throw const FormatException('exposure drawingId must be int');
    }
    if (!isBlank && drawingId < 0) {
      throw const FormatException('nonblank exposure drawingId must be >= 0');
    }
    return EngineExposureSpanSnapshot(
      compositionId: compositionId,
      layerId: layerId,
      start: start,
      length: length,
      drawingId: isBlank ? 0 : drawingId,
      isBlank: isBlank,
    );
  }

  @override
  bool operator ==(Object other) {
    return other is EngineExposureSpanSnapshot &&
        other.compositionId == compositionId &&
        other.layerId == layerId &&
        other.start == start &&
        other.length == length &&
        other.drawingId == drawingId &&
        other.isBlank == isBlank;
  }

  @override
  int get hashCode =>
      Object.hash(compositionId, layerId, start, length, drawingId, isBlank);
}

class EngineOnionSkinSettingsSnapshot {
  const EngineOnionSkinSettingsSnapshot({
    required this.enabled,
    required this.previousCount,
    required this.nextCount,
    required this.colorMode,
    required this.opacityLevelsEnabled,
    required this.opacityStart,
    required this.opacityStep,
    required this.previousTintRgba,
    required this.nextTintRgba,
    required this.sampling,
  });

  final bool enabled;
  final int previousCount;
  final int nextCount;
  final EngineOnionSkinColorMode colorMode;
  final bool opacityLevelsEnabled;
  final double opacityStart;
  final double opacityStep;
  final List<double> previousTintRgba;
  final List<double> nextTintRgba;
  final EngineOnionSkinSampling sampling;

  static const defaults = EngineOnionSkinSettingsSnapshot(
    enabled: false,
    previousCount: 2,
    nextCount: 2,
    colorMode: EngineOnionSkinColorMode.monochrome,
    opacityLevelsEnabled: true,
    opacityStart: 0.8,
    opacityStep: 0.4,
    previousTintRgba: <double>[0.0, 0.0, 1.0, 1.0],
    nextTintRgba: <double>[1.0, 0.0, 0.0, 1.0],
    sampling: EngineOnionSkinSampling.byDistinctDrawing,
  );

  static const neutral = EngineOnionSkinSettingsSnapshot(
    enabled: false,
    previousCount: 0,
    nextCount: 0,
    colorMode: EngineOnionSkinColorMode.monochrome,
    opacityLevelsEnabled: false,
    opacityStart: 0,
    opacityStep: 0,
    previousTintRgba: <double>[0.0, 0.0, 0.0, 0.0],
    nextTintRgba: <double>[0.0, 0.0, 0.0, 0.0],
    sampling: EngineOnionSkinSampling.byTimelineFrame,
  );

  factory EngineOnionSkinSettingsSnapshot.fromMethodChannelMap(
    Map<dynamic, dynamic> map,
  ) {
    final enabled = map['onionEnabled'];
    final previousCount = map['onionPreviousCount'];
    final nextCount = map['onionNextCount'];
    final colorMode = map['onionColorMode'];
    final opacityLevelsEnabled = map['onionOpacityLevelsEnabled'];
    final opacityStart = map['onionOpacityStart'];
    final opacityStep = map['onionOpacityStep'];
    final previousTintRgba = map['onionPreviousTintRgba'];
    final nextTintRgba = map['onionNextTintRgba'];
    final sampling = map['onionSampling'];
    if (enabled is! bool) {
      throw const FormatException('timeline onionEnabled must be bool');
    }
    if (previousCount is! int || previousCount < 0) {
      throw const FormatException('timeline onionPreviousCount must be >= 0');
    }
    if (nextCount is! int || nextCount < 0) {
      throw const FormatException('timeline onionNextCount must be >= 0');
    }
    if (colorMode is! int) {
      throw const FormatException('timeline onionColorMode must be int');
    }
    if (opacityLevelsEnabled is! bool) {
      throw const FormatException(
        'timeline onionOpacityLevelsEnabled must be bool',
      );
    }
    if (opacityStart is! num || opacityStep is! num) {
      throw const FormatException('timeline onion opacity must be numeric');
    }
    if (previousTintRgba is! List || nextTintRgba is! List) {
      throw const FormatException('timeline onion tint lists missing');
    }
    if (previousTintRgba.length != 4 || nextTintRgba.length != 4) {
      throw const FormatException('timeline onion tint lists must be rgba');
    }
    if (sampling is! int) {
      throw const FormatException('timeline onionSampling must be int');
    }
    return EngineOnionSkinSettingsSnapshot(
      enabled: enabled,
      previousCount: previousCount,
      nextCount: nextCount,
      colorMode: EngineOnionSkinColorMode.fromValue(colorMode),
      opacityLevelsEnabled: opacityLevelsEnabled,
      opacityStart: opacityStart.toDouble(),
      opacityStep: opacityStep.toDouble(),
      previousTintRgba: List<double>.unmodifiable(
        previousTintRgba.map((value) {
          if (value is! num) {
            throw const FormatException('timeline onion previous tint numeric');
          }
          return value.toDouble();
        }),
      ),
      nextTintRgba: List<double>.unmodifiable(
        nextTintRgba.map((value) {
          if (value is! num) {
            throw const FormatException('timeline onion next tint numeric');
          }
          return value.toDouble();
        }),
      ),
      sampling: EngineOnionSkinSampling.values.firstWhere(
        (entry) => entry.value == sampling,
        orElse: () {
          throw const FormatException('unsupported onion sampling');
        },
      ),
    );
  }

  @override
  bool operator ==(Object other) {
    return other is EngineOnionSkinSettingsSnapshot &&
        other.enabled == enabled &&
        other.previousCount == previousCount &&
        other.nextCount == nextCount &&
        other.colorMode == colorMode &&
        other.opacityLevelsEnabled == opacityLevelsEnabled &&
        other.opacityStart == opacityStart &&
        other.opacityStep == opacityStep &&
        _listEquals(other.previousTintRgba, previousTintRgba) &&
        _listEquals(other.nextTintRgba, nextTintRgba) &&
        other.sampling == sampling;
  }

  @override
  int get hashCode => Object.hash(
    enabled,
    previousCount,
    nextCount,
    colorMode,
    opacityLevelsEnabled,
    opacityStart,
    opacityStep,
    Object.hashAll(previousTintRgba),
    Object.hashAll(nextTintRgba),
    sampling,
  );
}

class EngineRasterLayerTimelineSnapshot {
  const EngineRasterLayerTimelineSnapshot({
    required this.compositionId,
    required this.layerId,
    required this.creationMode,
    required this.fixedExposureLength,
    required this.preBehavior,
    required this.postBehavior,
    required this.exposures,
  });

  final int compositionId;
  final int layerId;
  final EngineExposureCreationMode creationMode;
  final int fixedExposureLength;
  final EnginePrePostBehavior preBehavior;
  final EnginePrePostBehavior postBehavior;
  final List<EngineExposureSpanSnapshot> exposures;

  factory EngineRasterLayerTimelineSnapshot.fromMethodChannelMap(
    Map<dynamic, dynamic> map,
  ) {
    final compositionId = map['compositionId'];
    final layerId = map['layerId'];
    final creationMode = map['creationMode'];
    final fixedExposureLength = map['fixedExposureLength'];
    final preBehavior = map['preBehavior'];
    final postBehavior = map['postBehavior'];
    final exposureCount = map['exposureCount'];
    final exposureList = map['exposures'];
    if (compositionId is! int || compositionId <= 0) {
      throw const FormatException('raster timeline compositionId must be > 0');
    }
    if (layerId is! int || layerId <= 0) {
      throw const FormatException('raster timeline layerId must be > 0');
    }
    if (creationMode is! int) {
      throw const FormatException('raster timeline creationMode must be int');
    }
    if (fixedExposureLength is! int || fixedExposureLength <= 0) {
      throw const FormatException(
        'raster timeline fixedExposureLength must be > 0',
      );
    }
    if (preBehavior is! int || postBehavior is! int) {
      throw const FormatException('raster timeline behavior must be int');
    }
    if (exposureList is! List) {
      throw const FormatException('raster timeline exposures missing');
    }
    if (exposureCount is! int || exposureCount != exposureList.length) {
      throw const FormatException('raster timeline exposureCount mismatch');
    }

    final exposures = <EngineExposureSpanSnapshot>[];
    for (final entry in exposureList) {
      if (entry is! Map<dynamic, dynamic>) {
        throw const FormatException('invalid exposure span entry');
      }
      final exposure = EngineExposureSpanSnapshot.fromMethodChannelMap(entry);
      if (exposure.compositionId != compositionId ||
          exposure.layerId != layerId) {
        throw const FormatException('exposure span parent mismatch');
      }
      exposures.add(exposure);
    }

    return EngineRasterLayerTimelineSnapshot(
      compositionId: compositionId,
      layerId: layerId,
      creationMode: EngineExposureCreationMode.fromValue(creationMode),
      fixedExposureLength: fixedExposureLength,
      preBehavior: EnginePrePostBehavior.fromValue(preBehavior),
      postBehavior: EnginePrePostBehavior.fromValue(postBehavior),
      exposures: List.unmodifiable(exposures),
    );
  }

  @override
  bool operator ==(Object other) {
    return other is EngineRasterLayerTimelineSnapshot &&
        other.compositionId == compositionId &&
        other.layerId == layerId &&
        other.creationMode == creationMode &&
        other.fixedExposureLength == fixedExposureLength &&
        other.preBehavior == preBehavior &&
        other.postBehavior == postBehavior &&
        _listEquals(other.exposures, exposures);
  }

  @override
  int get hashCode => Object.hash(
    compositionId,
    layerId,
    creationMode,
    fixedExposureLength,
    preBehavior,
    postBehavior,
    Object.hashAll(exposures),
  );
}

class EngineAnimationKeyframeSnapshot {
  EngineAnimationKeyframeSnapshot({
    required this.compositionId,
    required this.layerId,
    required this.domain,
    required this.slotIndex,
    required this.componentIndex,
    this.effectInstanceId,
    int? frameIndex,
    int? timeUnits,
    required this.value,
    required this.interpolation,
    required this.inTangentMode,
    required this.outTangentMode,
    required this.inTangentSlope,
    required this.outTangentSlope,
    this.inTangentFrameDelta = 0.0,
    this.outTangentFrameDelta = 0.0,
  }) : assert(frameIndex != null || timeUnits != null),
       timeUnits = timeUnits ?? frameIndex! * engineAnimationTimeUnitsPerFrame;

  final int compositionId;
  final int layerId;
  final EngineAnimatedPropertyDomain domain;
  final int slotIndex;
  final int componentIndex;
  final int? effectInstanceId;
  final int timeUnits;
  int get frameIndex => timeUnits ~/ engineAnimationTimeUnitsPerFrame;
  int get subframeUnits => timeUnits % engineAnimationTimeUnitsPerFrame;
  double get frameTime => timeUnits / engineAnimationTimeUnitsPerFrame;
  bool get isFrameAligned => subframeUnits == 0;
  final double value;
  final EngineAnimationInterpolationMode interpolation;
  final EngineAnimationTangentMode inTangentMode;
  final EngineAnimationTangentMode outTangentMode;
  final double inTangentSlope;
  final double outTangentSlope;
  final double inTangentFrameDelta;
  final double outTangentFrameDelta;

  factory EngineAnimationKeyframeSnapshot.fromMethodChannelMap(
    Map<dynamic, dynamic> map,
  ) {
    final compositionId = map['compositionId'];
    final layerId = map['layerId'];
    final domain = map['domain'];
    final slotIndex = map['slotIndex'];
    final componentIndex = map['componentIndex'];
    final effectInstanceId = map['effectInstanceId'];
    final frameIndex = map['frameIndex'];
    final timeUnits = map['timeUnits'];
    final value = map['value'];
    final interpolation = map['interpolation'];
    final inTangentMode = map['inTangentMode'];
    final outTangentMode = map['outTangentMode'];
    final inTangentSlope = map['inTangentSlope'];
    final outTangentSlope = map['outTangentSlope'];
    final inTangentFrameDelta = map['inTangentFrameDelta'];
    final outTangentFrameDelta = map['outTangentFrameDelta'];
    if (compositionId is! int || compositionId <= 0) {
      throw const FormatException('keyframe compositionId must be > 0');
    }
    if (layerId is! int || layerId <= 0) {
      throw const FormatException('keyframe layerId must be > 0');
    }
    if (domain is! int) {
      throw const FormatException('keyframe domain must be int');
    }
    if (slotIndex is! int || slotIndex < 0) {
      throw const FormatException('keyframe slotIndex must be >= 0');
    }
    if (componentIndex is! int || componentIndex < 0) {
      throw const FormatException('keyframe componentIndex must be >= 0');
    }
    if (effectInstanceId != null &&
        (effectInstanceId is! int || effectInstanceId <= 0)) {
      throw const FormatException('keyframe effectInstanceId must be > 0');
    }
    if (timeUnits is! int && (frameIndex is! int || frameIndex < 0)) {
      throw const FormatException(
        'keyframe timeUnits or frameIndex must be >= 0',
      );
    }
    if (timeUnits is int && timeUnits < 0) {
      throw const FormatException('keyframe timeUnits must be >= 0');
    }
    if (value is! num ||
        interpolation is! int ||
        inTangentMode is! int ||
        outTangentMode is! int ||
        inTangentSlope is! num ||
        outTangentSlope is! num) {
      throw const FormatException('keyframe payload invalid');
    }
    if ((inTangentFrameDelta != null && inTangentFrameDelta is! num) ||
        (outTangentFrameDelta != null && outTangentFrameDelta is! num)) {
      throw const FormatException('keyframe tangent distance invalid');
    }
    if ((inTangentFrameDelta is num &&
            !inTangentFrameDelta.toDouble().isFinite) ||
        (outTangentFrameDelta is num &&
            !outTangentFrameDelta.toDouble().isFinite)) {
      throw const FormatException('keyframe tangent distance invalid');
    }
    return EngineAnimationKeyframeSnapshot(
      compositionId: compositionId,
      layerId: layerId,
      domain: EngineAnimatedPropertyDomain.fromValue(domain),
      slotIndex: slotIndex,
      componentIndex: componentIndex,
      effectInstanceId: effectInstanceId as int?,
      timeUnits: timeUnits is int
          ? timeUnits
          : frameIndex * engineAnimationTimeUnitsPerFrame,
      value: value.toDouble(),
      interpolation: EngineAnimationInterpolationMode.fromValue(interpolation),
      inTangentMode: EngineAnimationTangentMode.fromValue(inTangentMode),
      outTangentMode: EngineAnimationTangentMode.fromValue(outTangentMode),
      inTangentSlope: inTangentSlope.toDouble(),
      outTangentSlope: outTangentSlope.toDouble(),
      inTangentFrameDelta: inTangentFrameDelta is num
          ? inTangentFrameDelta.toDouble()
          : 0.0,
      outTangentFrameDelta: outTangentFrameDelta is num
          ? outTangentFrameDelta.toDouble()
          : 0.0,
    );
  }

  @override
  bool operator ==(Object other) {
    return other is EngineAnimationKeyframeSnapshot &&
        other.compositionId == compositionId &&
        other.layerId == layerId &&
        other.domain == domain &&
        other.slotIndex == slotIndex &&
        other.componentIndex == componentIndex &&
        other.effectInstanceId == effectInstanceId &&
        other.timeUnits == timeUnits &&
        other.value == value &&
        other.interpolation == interpolation &&
        other.inTangentMode == inTangentMode &&
        other.outTangentMode == outTangentMode &&
        other.inTangentSlope == inTangentSlope &&
        other.outTangentSlope == outTangentSlope &&
        other.inTangentFrameDelta == inTangentFrameDelta &&
        other.outTangentFrameDelta == outTangentFrameDelta;
  }

  @override
  int get hashCode => Object.hash(
    compositionId,
    layerId,
    domain,
    slotIndex,
    componentIndex,
    effectInstanceId,
    timeUnits,
    value,
    interpolation,
    inTangentMode,
    outTangentMode,
    inTangentSlope,
    outTangentSlope,
    inTangentFrameDelta,
    outTangentFrameDelta,
  );
}

class EngineAnimatedPropertyChannelSnapshot {
  const EngineAnimatedPropertyChannelSnapshot({
    required this.compositionId,
    required this.layerId,
    required this.domain,
    required this.slotIndex,
    required this.componentIndex,
    this.effectInstanceId,
    required this.keyframes,
  });

  final int compositionId;
  final int layerId;
  final EngineAnimatedPropertyDomain domain;
  final int slotIndex;
  final int componentIndex;
  final int? effectInstanceId;
  final List<EngineAnimationKeyframeSnapshot> keyframes;

  factory EngineAnimatedPropertyChannelSnapshot.fromMethodChannelMap(
    Map<dynamic, dynamic> map,
  ) {
    final compositionId = map['compositionId'];
    final layerId = map['layerId'];
    final domain = map['domain'];
    final slotIndex = map['slotIndex'];
    final componentIndex = map['componentIndex'];
    final effectInstanceId = map['effectInstanceId'];
    final keyframeCount = map['keyframeCount'];
    final keyframeList = map['keyframes'];
    if (compositionId is! int || compositionId <= 0) {
      throw const FormatException('animated channel compositionId must be > 0');
    }
    if (layerId is! int || layerId <= 0) {
      throw const FormatException('animated channel layerId must be > 0');
    }
    if (domain is! int ||
        slotIndex is! int ||
        slotIndex < 0 ||
        componentIndex is! int ||
        componentIndex < 0) {
      throw const FormatException('animated channel address invalid');
    }
    if (effectInstanceId != null &&
        (effectInstanceId is! int || effectInstanceId <= 0)) {
      throw const FormatException('animated channel effectInstanceId invalid');
    }
    if (keyframeList is! List) {
      throw const FormatException('animated channel keyframes missing');
    }
    if (keyframeCount is! int || keyframeCount != keyframeList.length) {
      throw const FormatException('animated channel keyframeCount mismatch');
    }
    final parsedKeyframes = <EngineAnimationKeyframeSnapshot>[];
    for (final entry in keyframeList) {
      if (entry is! Map<dynamic, dynamic>) {
        throw const FormatException('invalid animated keyframe entry');
      }
      final keyframe = EngineAnimationKeyframeSnapshot.fromMethodChannelMap(
        entry,
      );
      if (keyframe.compositionId != compositionId ||
          keyframe.layerId != layerId ||
          keyframe.domain.value != domain ||
          keyframe.slotIndex != slotIndex ||
          keyframe.componentIndex != componentIndex ||
          keyframe.effectInstanceId != effectInstanceId) {
        throw const FormatException('animated keyframe parent mismatch');
      }
      parsedKeyframes.add(keyframe);
    }
    return EngineAnimatedPropertyChannelSnapshot(
      compositionId: compositionId,
      layerId: layerId,
      domain: EngineAnimatedPropertyDomain.fromValue(domain),
      slotIndex: slotIndex,
      componentIndex: componentIndex,
      effectInstanceId: effectInstanceId as int?,
      keyframes: List.unmodifiable(parsedKeyframes),
    );
  }

  @override
  bool operator ==(Object other) {
    return other is EngineAnimatedPropertyChannelSnapshot &&
        other.compositionId == compositionId &&
        other.layerId == layerId &&
        other.domain == domain &&
        other.slotIndex == slotIndex &&
        other.componentIndex == componentIndex &&
        other.effectInstanceId == effectInstanceId &&
        _listEquals(other.keyframes, keyframes);
  }

  @override
  int get hashCode => Object.hash(
    compositionId,
    layerId,
    domain,
    slotIndex,
    componentIndex,
    effectInstanceId,
    Object.hashAll(keyframes),
  );
}

class EngineAnimatedPropertyGroupSnapshot {
  const EngineAnimatedPropertyGroupSnapshot({
    required this.compositionId,
    required this.layerId,
    required this.domain,
    required this.slotIndex,
    this.effectInstanceId,
    required this.channels,
  });

  final int compositionId;
  final int layerId;
  final EngineAnimatedPropertyDomain domain;
  final int slotIndex;
  final int? effectInstanceId;
  final List<EngineAnimatedPropertyChannelSnapshot> channels;

  factory EngineAnimatedPropertyGroupSnapshot.fromMethodChannelMap(
    Map<dynamic, dynamic> map,
  ) {
    final compositionId = map['compositionId'];
    final layerId = map['layerId'];
    final domain = map['domain'];
    final slotIndex = map['slotIndex'];
    final effectInstanceId = map['effectInstanceId'];
    final channelCount = map['channelCount'];
    final channelList = map['channels'];
    if (compositionId is! int || compositionId <= 0) {
      throw const FormatException('animated group compositionId must be > 0');
    }
    if (layerId is! int || layerId <= 0) {
      throw const FormatException('animated group layerId must be > 0');
    }
    if (domain is! int || slotIndex is! int || slotIndex < 0) {
      throw const FormatException('animated group address invalid');
    }
    if (effectInstanceId != null &&
        (effectInstanceId is! int || effectInstanceId <= 0)) {
      throw const FormatException('animated group effectInstanceId invalid');
    }
    if (channelList is! List) {
      throw const FormatException('animated group channels missing');
    }
    if (channelCount is! int || channelCount != channelList.length) {
      throw const FormatException('animated group channelCount mismatch');
    }
    final parsedChannels = <EngineAnimatedPropertyChannelSnapshot>[];
    for (final entry in channelList) {
      if (entry is! Map<dynamic, dynamic>) {
        throw const FormatException('invalid animated channel entry');
      }
      final channel =
          EngineAnimatedPropertyChannelSnapshot.fromMethodChannelMap(entry);
      if (channel.compositionId != compositionId ||
          channel.layerId != layerId ||
          channel.domain.value != domain ||
          channel.slotIndex != slotIndex ||
          channel.effectInstanceId != effectInstanceId) {
        throw const FormatException('animated channel parent mismatch');
      }
      parsedChannels.add(channel);
    }
    return EngineAnimatedPropertyGroupSnapshot(
      compositionId: compositionId,
      layerId: layerId,
      domain: EngineAnimatedPropertyDomain.fromValue(domain),
      slotIndex: slotIndex,
      effectInstanceId: effectInstanceId as int?,
      channels: List.unmodifiable(parsedChannels),
    );
  }

  @override
  bool operator ==(Object other) {
    return other is EngineAnimatedPropertyGroupSnapshot &&
        other.compositionId == compositionId &&
        other.layerId == layerId &&
        other.domain == domain &&
        other.slotIndex == slotIndex &&
        other.effectInstanceId == effectInstanceId &&
        _listEquals(other.channels, channels);
  }

  @override
  int get hashCode => Object.hash(
    compositionId,
    layerId,
    domain,
    slotIndex,
    effectInstanceId,
    Object.hashAll(channels),
  );
}

class EngineCompositionTimelineSnapshot {
  const EngineCompositionTimelineSnapshot({
    required this.compositionId,
    required this.activeLayerId,
    required this.activeFrame,
    required this.durationFrames,
    required this.fpsNumerator,
    required this.fpsDenominator,
    this.onionSkin = EngineOnionSkinSettingsSnapshot.neutral,
    required this.rasterLayers,
    this.animatedPropertyGroups = const [],
  });

  final int compositionId;
  final int activeLayerId;
  final int activeFrame;
  final int durationFrames;
  final int fpsNumerator;
  final int fpsDenominator;
  final EngineOnionSkinSettingsSnapshot onionSkin;
  final List<EngineRasterLayerTimelineSnapshot> rasterLayers;
  final List<EngineAnimatedPropertyGroupSnapshot> animatedPropertyGroups;

  Map<int, EngineRasterLayerTimelineSnapshot> get rasterLayersByLayerId => {
    for (final layer in rasterLayers) layer.layerId: layer,
  };

  factory EngineCompositionTimelineSnapshot.fromMethodChannelMap(
    Map<dynamic, dynamic> map,
  ) {
    final compositionId = map['compositionId'];
    final activeLayerId = map['activeLayerId'];
    final activeFrame = map['activeFrame'];
    final durationFrames = map['durationFrames'];
    final fpsNumerator = map['fpsNumerator'];
    final fpsDenominator = map['fpsDenominator'];
    final rasterLayerCount = map['rasterLayerCount'];
    final rasterLayerList = map['rasterLayers'];
    final animatedPropertyGroupCount = map['animatedPropertyGroupCount'];
    final animatedPropertyChannelCount = map['animatedPropertyChannelCount'];
    final keyframeCount = map['keyframeCount'];
    final animatedPropertyGroupList = map['animatedPropertyGroups'];
    if (compositionId is! int || compositionId <= 0) {
      throw const FormatException('timeline compositionId must be > 0');
    }
    if (activeLayerId is! int || activeLayerId < 0) {
      throw const FormatException('timeline activeLayerId must be >= 0');
    }
    if (activeFrame is! int || activeFrame < 0) {
      throw const FormatException('timeline activeFrame must be >= 0');
    }
    if (durationFrames is! int || durationFrames <= 0) {
      throw const FormatException('timeline durationFrames must be > 0');
    }
    if (fpsNumerator is! int || fpsNumerator <= 0) {
      throw const FormatException('timeline fpsNumerator must be > 0');
    }
    if (fpsDenominator is! int || fpsDenominator <= 0) {
      throw const FormatException('timeline fpsDenominator must be > 0');
    }
    if (rasterLayerList is! List) {
      throw const FormatException('timeline rasterLayers missing');
    }
    if (rasterLayerCount is! int ||
        rasterLayerCount != rasterLayerList.length) {
      throw const FormatException('timeline rasterLayerCount mismatch');
    }
    if (animatedPropertyGroupList is! List) {
      throw const FormatException('timeline animatedPropertyGroups missing');
    }
    if (animatedPropertyGroupCount is! int ||
        animatedPropertyGroupCount != animatedPropertyGroupList.length) {
      throw const FormatException(
        'timeline animatedPropertyGroupCount mismatch',
      );
    }
    if (animatedPropertyChannelCount is! int ||
        animatedPropertyChannelCount < 0) {
      throw const FormatException(
        'timeline animatedPropertyChannelCount invalid',
      );
    }
    if (keyframeCount is! int || keyframeCount < 0) {
      throw const FormatException('timeline keyframeCount invalid');
    }

    final rasterLayers = <EngineRasterLayerTimelineSnapshot>[];
    for (final entry in rasterLayerList) {
      if (entry is! Map<dynamic, dynamic>) {
        throw const FormatException('invalid raster timeline entry');
      }
      final layer = EngineRasterLayerTimelineSnapshot.fromMethodChannelMap(
        entry,
      );
      if (layer.compositionId != compositionId) {
        throw const FormatException('raster timeline parent mismatch');
      }
      rasterLayers.add(layer);
    }
    final animatedPropertyGroups = <EngineAnimatedPropertyGroupSnapshot>[];
    var countedChannels = 0;
    var countedKeyframes = 0;
    for (final entry in animatedPropertyGroupList) {
      if (entry is! Map<dynamic, dynamic>) {
        throw const FormatException('invalid animated property group entry');
      }
      final group = EngineAnimatedPropertyGroupSnapshot.fromMethodChannelMap(
        entry,
      );
      if (group.compositionId != compositionId) {
        throw const FormatException('animated property group parent mismatch');
      }
      countedChannels += group.channels.length;
      for (final channel in group.channels) {
        countedKeyframes += channel.keyframes.length;
      }
      animatedPropertyGroups.add(group);
    }
    if (countedChannels != animatedPropertyChannelCount) {
      throw const FormatException(
        'timeline animatedPropertyChannelCount mismatch',
      );
    }
    if (countedKeyframes != keyframeCount) {
      throw const FormatException('timeline keyframeCount mismatch');
    }

    return EngineCompositionTimelineSnapshot(
      compositionId: compositionId,
      activeLayerId: activeLayerId,
      activeFrame: activeFrame,
      durationFrames: durationFrames,
      fpsNumerator: fpsNumerator,
      fpsDenominator: fpsDenominator,
      onionSkin: EngineOnionSkinSettingsSnapshot.fromMethodChannelMap(map),
      rasterLayers: List.unmodifiable(rasterLayers),
      animatedPropertyGroups: List.unmodifiable(animatedPropertyGroups),
    );
  }

  static EngineCompositionTimelineSnapshot readFromLifecycleResult(
    Object? result,
  ) {
    if (result is! Map) {
      throw PlatformException(
        code: 'BAD_ENGINE_RESPONSE',
        message: 'Composition timeline response has unexpected shape.',
        details: result,
      );
    }
    final timeline = result['compositionTimeline'];
    if (timeline is! Map) {
      throw PlatformException(
        code: 'BAD_ENGINE_RESPONSE',
        message: 'Composition timeline response missing compositionTimeline.',
        details: result,
      );
    }
    return EngineCompositionTimelineSnapshot.fromMethodChannelMap(timeline);
  }

  @override
  bool operator ==(Object other) {
    return other is EngineCompositionTimelineSnapshot &&
        other.compositionId == compositionId &&
        other.activeLayerId == activeLayerId &&
        other.activeFrame == activeFrame &&
        other.durationFrames == durationFrames &&
        other.fpsNumerator == fpsNumerator &&
        other.fpsDenominator == fpsDenominator &&
        other.onionSkin == onionSkin &&
        _listEquals(other.rasterLayers, rasterLayers) &&
        _listEquals(other.animatedPropertyGroups, animatedPropertyGroups);
  }

  @override
  int get hashCode => Object.hash(
    compositionId,
    activeLayerId,
    activeFrame,
    durationFrames,
    fpsNumerator,
    fpsDenominator,
    onionSkin,
    Object.hashAll(rasterLayers),
    Object.hashAll(animatedPropertyGroups),
  );
}

bool _listEquals<T>(List<T> left, List<T> right) {
  if (identical(left, right)) {
    return true;
  }
  if (left.length != right.length) {
    return false;
  }
  for (var index = 0; index < left.length; index += 1) {
    if (left[index] != right[index]) {
      return false;
    }
  }
  return true;
}
