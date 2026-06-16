import 'dart:convert';

import 'package:flutter/services.dart';

import 'engine_effect_package.dart';

class EngineLayerEffectSnapshot {
  const EngineLayerEffectSnapshot({
    required this.compositionId,
    required this.layerId,
    required this.effectInstanceId,
    required this.orderIndex,
    required this.effectId,
    required this.effectVersion,
    required this.packageHash,
    required this.enabled,
    required this.timeDependent,
    required this.samplesPrevious,
    required this.parameters,
  });

  final int compositionId;
  final int layerId;
  final int effectInstanceId;
  final int orderIndex;
  final String effectId;
  final String effectVersion;
  final String? packageHash;
  final bool enabled;
  final bool timeDependent;
  final bool samplesPrevious;
  final Map<String, Object?> parameters;

  factory EngineLayerEffectSnapshot.fromMethodChannelMap(
    Map<dynamic, dynamic> map,
  ) {
    final parameters = map['parameters'];
    return EngineLayerEffectSnapshot(
      compositionId: _requiredPositiveInt(map, 'compositionId'),
      layerId: _requiredPositiveInt(map, 'layerId'),
      effectInstanceId: _requiredPositiveInt(map, 'effectInstanceId'),
      orderIndex: _requiredNonNegativeInt(map, 'orderIndex'),
      effectId: _requiredString(map, 'effectId'),
      effectVersion: _requiredString(map, 'effectVersion'),
      packageHash: _optionalString(map, 'packageHash'),
      enabled: _requiredBool(map, 'enabled'),
      timeDependent: _requiredBool(map, 'timeDependent'),
      samplesPrevious: _requiredBool(map, 'samplesPrevious'),
      parameters: Map.unmodifiable({
        for (final entry
            in parameters is Map ? parameters.entries : const <MapEntry>[])
          entry.key as String: decodeEffectParameterValue(entry.value),
      }),
    );
  }
}

class EngineLayerEffectStackSnapshot {
  const EngineLayerEffectStackSnapshot({
    required this.compositionId,
    required this.layerId,
    required this.effects,
  });

  final int compositionId;
  final int layerId;
  final List<EngineLayerEffectSnapshot> effects;

  factory EngineLayerEffectStackSnapshot.fromMethodChannelMap(
    Map<dynamic, dynamic> map,
  ) {
    final effects = map['effects'];
    final effectList = <EngineLayerEffectSnapshot>[];
    if (effects is! List) {
      throw const FormatException('effect stack missing effects list');
    }
    for (final entry in effects) {
      if (entry is! Map<dynamic, dynamic>) {
        throw const FormatException('invalid layer effect entry');
      }
      effectList.add(EngineLayerEffectSnapshot.fromMethodChannelMap(entry));
    }
    return EngineLayerEffectStackSnapshot(
      compositionId: _requiredPositiveInt(map, 'compositionId'),
      layerId: _requiredPositiveInt(map, 'layerId'),
      effects: List.unmodifiable(effectList),
    );
  }

  static EngineLayerEffectStackSnapshot readFromLifecycleResult(
    Object? result,
  ) {
    if (result is! Map) {
      throw PlatformException(
        code: 'BAD_ENGINE_RESPONSE',
        message: 'Layer effect stack response has unexpected shape.',
        details: result,
      );
    }
    final json = result['layerEffectStackJson'];
    if (json is! String || json.isEmpty) {
      throw PlatformException(
        code: 'BAD_ENGINE_RESPONSE',
        message: 'Layer effect stack response missing JSON payload.',
        details: result,
      );
    }
    final decoded = jsonDecode(json);
    if (decoded is! Map<String, dynamic>) {
      throw PlatformException(
        code: 'BAD_ENGINE_RESPONSE',
        message: 'Layer effect stack JSON has unexpected shape.',
        details: result,
      );
    }
    return EngineLayerEffectStackSnapshot.fromMethodChannelMap(decoded);
  }
}

int _requiredPositiveInt(Map<dynamic, dynamic> map, String key) {
  final value = map[key];
  if (value is int && value > 0) {
    return value;
  }
  throw FormatException('$key must be > 0');
}

int _requiredNonNegativeInt(Map<dynamic, dynamic> map, String key) {
  final value = map[key];
  if (value is int && value >= 0) {
    return value;
  }
  throw FormatException('$key must be >= 0');
}

String _requiredString(Map<dynamic, dynamic> map, String key) {
  final value = map[key];
  if (value is String && value.isNotEmpty) {
    return value;
  }
  throw FormatException('$key must be non-empty string');
}

String? _optionalString(Map<dynamic, dynamic> map, String key) {
  final value = map[key];
  if (value == null) {
    return null;
  }
  if (value is String) {
    return value;
  }
  throw FormatException('$key must be string or null');
}

bool _requiredBool(Map<dynamic, dynamic> map, String key) {
  final value = map[key];
  if (value is bool) {
    return value;
  }
  throw FormatException('$key must be bool');
}
