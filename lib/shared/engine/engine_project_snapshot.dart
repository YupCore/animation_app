import 'package:flutter/services.dart';

import 'engine_composition_settings.dart';
import 'engine_media_models.dart';

class EngineCompositionSnapshot {
  const EngineCompositionSnapshot({
    required this.id,
    required this.name,
    required this.width,
    required this.height,
    required this.fpsNumerator,
    required this.fpsDenominator,
    required this.durationFrames,
    required this.backgroundR,
    required this.backgroundG,
    required this.backgroundB,
    required this.backgroundA,
  });

  final int id;
  final String name;
  final int width;
  final int height;
  final int fpsNumerator;
  final int fpsDenominator;
  final int durationFrames;
  final double backgroundR;
  final double backgroundG;
  final double backgroundB;
  final double backgroundA;

  factory EngineCompositionSnapshot.fromMethodChannelMap(
    Map<dynamic, dynamic> map,
  ) {
    final settings = EngineCompositionSettings.fromMethodChannelMap(map);
    final id = map['id'];
    final name = map['name'];
    if (id is! int || id <= 0) {
      throw const FormatException('composition snapshot id must be > 0');
    }
    if (name is! String || name.trim().isEmpty) {
      throw const FormatException('composition snapshot missing name');
    }
    return EngineCompositionSnapshot(
      id: id,
      name: name,
      width: settings.width,
      height: settings.height,
      fpsNumerator: settings.fpsNumerator,
      fpsDenominator: settings.fpsDenominator,
      durationFrames: settings.durationFrames,
      backgroundR: settings.backgroundR,
      backgroundG: settings.backgroundG,
      backgroundB: settings.backgroundB,
      backgroundA: settings.backgroundA,
    );
  }

  @override
  bool operator ==(Object other) {
    return other is EngineCompositionSnapshot &&
        other.id == id &&
        other.name == name &&
        other.width == width &&
        other.height == height &&
        other.fpsNumerator == fpsNumerator &&
        other.fpsDenominator == fpsDenominator &&
        other.durationFrames == durationFrames &&
        other.backgroundR == backgroundR &&
        other.backgroundG == backgroundG &&
        other.backgroundB == backgroundB &&
        other.backgroundA == backgroundA;
  }

  @override
  int get hashCode => Object.hash(
    id,
    name,
    width,
    height,
    fpsNumerator,
    fpsDenominator,
    durationFrames,
    backgroundR,
    backgroundG,
    backgroundB,
    backgroundA,
  );
}

class EngineProjectSnapshot {
  const EngineProjectSnapshot({
    required this.defaultCompositionId,
    required this.activeCompositionId,
    required this.compositions,
    this.importedMedia = const <EngineImportedMediaSource>[],
    this.missingMediaLayers = const <EngineMissingMediaLayer>[],
  });

  final int defaultCompositionId;
  final int activeCompositionId;
  final List<EngineCompositionSnapshot> compositions;
  final List<EngineImportedMediaSource> importedMedia;
  final List<EngineMissingMediaLayer> missingMediaLayers;

  factory EngineProjectSnapshot.fromMethodChannelMap(
    Map<dynamic, dynamic> map,
  ) {
    final defaultCompositionId = map['defaultCompositionId'];
    final activeCompositionId = map['activeCompositionId'];
    final compositionCount = map['compositionCount'];
    final compositionList = map['compositions'];
    final importedMediaList = map['importedMedia'];
    final missingMediaList = map['missingMediaLayers'];
    if (defaultCompositionId is! int || defaultCompositionId <= 0) {
      throw const FormatException(
        'project snapshot defaultCompositionId must be > 0',
      );
    }
    if (activeCompositionId is! int || activeCompositionId <= 0) {
      throw const FormatException(
        'project snapshot activeCompositionId must be > 0',
      );
    }
    if (compositionList is! List) {
      throw const FormatException('project snapshot missing compositions');
    }
    if (compositionCount is! int ||
        compositionCount != compositionList.length) {
      throw const FormatException('project snapshot compositionCount mismatch');
    }
    final compositions = <EngineCompositionSnapshot>[];
    for (final composition in compositionList) {
      if (composition is! Map<dynamic, dynamic>) {
        throw const FormatException('invalid composition snapshot entry');
      }
      compositions.add(
        EngineCompositionSnapshot.fromMethodChannelMap(composition),
      );
    }
    if (!compositions.any((entry) => entry.id == defaultCompositionId) ||
        !compositions.any((entry) => entry.id == activeCompositionId)) {
      throw const FormatException('project snapshot active/default id missing');
    }
    if (importedMediaList != null && importedMediaList is! List) {
      throw const FormatException(
        'project snapshot importedMedia must be list',
      );
    }
    if (missingMediaList != null && missingMediaList is! List) {
      throw const FormatException(
        'project snapshot missingMediaLayers must be list',
      );
    }
    return EngineProjectSnapshot(
      defaultCompositionId: defaultCompositionId,
      activeCompositionId: activeCompositionId,
      compositions: List.unmodifiable(compositions),
      importedMedia: List.unmodifiable([
        for (final imported in importedMediaList ?? const <Object?>[])
          if (imported is Map<dynamic, dynamic>)
            EngineImportedMediaSource.fromMethodChannelMap(imported)
          else
            throw const FormatException('invalid imported media entry'),
      ]),
      missingMediaLayers: List.unmodifiable([
        for (final layer in missingMediaList ?? const <Object?>[])
          if (layer is Map<dynamic, dynamic>)
            EngineMissingMediaLayer.fromMethodChannelMap(layer)
          else
            throw const FormatException('invalid missing media entry'),
      ]),
    );
  }

  static EngineProjectSnapshot? tryReadFromLifecycleResult(Object? result) {
    if (result is! Map) {
      return null;
    }
    final snapshot = result['projectSnapshot'];
    if (snapshot is! Map) {
      return null;
    }
    return EngineProjectSnapshot.fromMethodChannelMap(snapshot);
  }

  static EngineProjectSnapshot readFromLifecycleResult(Object? result) {
    if (result is! Map) {
      throw PlatformException(
        code: 'BAD_ENGINE_RESPONSE',
        message: 'Project snapshot response has unexpected shape.',
        details: result,
      );
    }
    final snapshot = result['projectSnapshot'];
    if (snapshot is! Map) {
      throw PlatformException(
        code: 'BAD_ENGINE_RESPONSE',
        message: 'Project snapshot response missing projectSnapshot.',
        details: result,
      );
    }
    return EngineProjectSnapshot.fromMethodChannelMap(snapshot);
  }

  @override
  bool operator ==(Object other) {
    return other is EngineProjectSnapshot &&
        other.defaultCompositionId == defaultCompositionId &&
        other.activeCompositionId == activeCompositionId &&
        _listEquals(other.compositions, compositions) &&
        _listEquals(other.importedMedia, importedMedia) &&
        _listEquals(other.missingMediaLayers, missingMediaLayers);
  }

  @override
  int get hashCode => Object.hash(
    defaultCompositionId,
    activeCompositionId,
    Object.hashAll(compositions),
    Object.hashAll(importedMedia),
    Object.hashAll(missingMediaLayers),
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
