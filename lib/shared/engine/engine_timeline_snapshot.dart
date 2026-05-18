import 'package:flutter/services.dart';

enum EngineExposureCreationMode {
  holdUntilNext(0),
  singleFrame(1),
  fixedExposure(2);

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
    if (drawingId is! int || drawingId < 0) {
      throw const FormatException('exposure drawingId must be >= 0');
    }
    if (isBlank is! bool) {
      throw const FormatException('exposure isBlank must be bool');
    }
    return EngineExposureSpanSnapshot(
      compositionId: compositionId,
      layerId: layerId,
      start: start,
      length: length,
      drawingId: drawingId,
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
    required this.rasterLayers,
  });

  final int compositionId;
  final int activeLayerId;
  final int activeFrame;
  final int durationFrames;
  final int fpsNumerator;
  final int fpsDenominator;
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
