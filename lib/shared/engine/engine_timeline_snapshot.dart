import 'package:flutter/services.dart';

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
  });

  final int compositionId;
  final int activeLayerId;
  final int activeFrame;
  final int durationFrames;
  final int fpsNumerator;
  final int fpsDenominator;
  final EngineOnionSkinSettingsSnapshot onionSkin;
  final List<EngineRasterLayerTimelineSnapshot> rasterLayers;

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

    return EngineCompositionTimelineSnapshot(
      compositionId: compositionId,
      activeLayerId: activeLayerId,
      activeFrame: activeFrame,
      durationFrames: durationFrames,
      fpsNumerator: fpsNumerator,
      fpsDenominator: fpsDenominator,
      onionSkin: EngineOnionSkinSettingsSnapshot.fromMethodChannelMap(map),
      rasterLayers: List.unmodifiable(rasterLayers),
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
        _listEquals(other.rasterLayers, rasterLayers);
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
