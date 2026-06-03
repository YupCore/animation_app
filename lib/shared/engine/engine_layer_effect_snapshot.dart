import 'package:flutter/services.dart';

class EngineLayerEffectSnapshot {
  const EngineLayerEffectSnapshot({
    required this.compositionId,
    required this.layerId,
    required this.effectIndex,
    required this.effectType,
    required this.enabled,
    required this.param0,
    required this.param1,
    required this.param2,
    required this.param3,
  });

  final int compositionId;
  final int layerId;
  final int effectIndex;
  final int effectType;
  final bool enabled;
  final double param0;
  final double param1;
  final double param2;
  final double param3;

  double parameterValue(int parameterIndex) {
    return switch (parameterIndex) {
      0 => param0,
      1 => param1,
      2 => param2,
      3 => param3,
      _ => throw ArgumentError.value(
        parameterIndex,
        'parameterIndex',
        'must be between 0 and 3',
      ),
    };
  }

  factory EngineLayerEffectSnapshot.fromMethodChannelMap(
    Map<dynamic, dynamic> map,
  ) {
    final compositionId = map['compositionId'];
    final layerId = map['layerId'];
    final effectIndex = map['effectIndex'];
    final effectType = map['effectType'];
    final enabled = map['enabled'];
    final param0 = map['param0'];
    final param1 = map['param1'];
    final param2 = map['param2'];
    final param3 = map['param3'];
    if (compositionId is! int || compositionId <= 0) {
      throw const FormatException('effect compositionId must be > 0');
    }
    if (layerId is! int || layerId <= 0) {
      throw const FormatException('effect layerId must be > 0');
    }
    if (effectIndex is! int || effectIndex < 0) {
      throw const FormatException('effect effectIndex must be >= 0');
    }
    if (effectType is! int || effectType < 0) {
      throw const FormatException('effect effectType must be >= 0');
    }
    if (enabled is! bool) {
      throw const FormatException('effect enabled must be bool');
    }
    if (param0 is! num || !param0.isFinite) {
      throw const FormatException('effect param0 must be finite number');
    }
    if (param1 is! num || !param1.isFinite) {
      throw const FormatException('effect param1 must be finite number');
    }
    if (param2 is! num || !param2.isFinite) {
      throw const FormatException('effect param2 must be finite number');
    }
    if (param3 is! num || !param3.isFinite) {
      throw const FormatException('effect param3 must be finite number');
    }
    return EngineLayerEffectSnapshot(
      compositionId: compositionId,
      layerId: layerId,
      effectIndex: effectIndex,
      effectType: effectType,
      enabled: enabled,
      param0: param0.toDouble(),
      param1: param1.toDouble(),
      param2: param2.toDouble(),
      param3: param3.toDouble(),
    );
  }

  @override
  bool operator ==(Object other) {
    return other is EngineLayerEffectSnapshot &&
        other.compositionId == compositionId &&
        other.layerId == layerId &&
        other.effectIndex == effectIndex &&
        other.effectType == effectType &&
        other.enabled == enabled &&
        other.param0 == param0 &&
        other.param1 == param1 &&
        other.param2 == param2 &&
        other.param3 == param3;
  }

  @override
  int get hashCode => Object.hash(
    compositionId,
    layerId,
    effectIndex,
    effectType,
    enabled,
    param0,
    param1,
    param2,
    param3,
  );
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
    final compositionId = map['compositionId'];
    final layerId = map['layerId'];
    final effectCount = map['effectCount'];
    final effectList = map['effects'];
    if (compositionId is! int || compositionId <= 0) {
      throw const FormatException('effect stack compositionId must be > 0');
    }
    if (layerId is! int || layerId <= 0) {
      throw const FormatException('effect stack layerId must be > 0');
    }
    if (effectList is! List) {
      throw const FormatException('effect stack missing effects');
    }
    if (effectCount is! int || effectCount != effectList.length) {
      throw const FormatException('effect stack effectCount mismatch');
    }

    final effects = <EngineLayerEffectSnapshot>[];
    for (var index = 0; index < effectList.length; index += 1) {
      final entry = effectList[index];
      if (entry is! Map<dynamic, dynamic>) {
        throw const FormatException('invalid layer effect entry');
      }
      final effect = EngineLayerEffectSnapshot.fromMethodChannelMap(entry);
      if (effect.compositionId != compositionId ||
          effect.layerId != layerId ||
          effect.effectIndex != index) {
        throw const FormatException('effect stack entry mismatch');
      }
      effects.add(effect);
    }

    return EngineLayerEffectStackSnapshot(
      compositionId: compositionId,
      layerId: layerId,
      effects: List.unmodifiable(effects),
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
    final stack = result['layerEffectStack'];
    if (stack is! Map) {
      throw PlatformException(
        code: 'BAD_ENGINE_RESPONSE',
        message: 'Layer effect stack response missing layerEffectStack.',
        details: result,
      );
    }
    return EngineLayerEffectStackSnapshot.fromMethodChannelMap(stack);
  }

  @override
  bool operator ==(Object other) {
    return other is EngineLayerEffectStackSnapshot &&
        other.compositionId == compositionId &&
        other.layerId == layerId &&
        _listEquals(other.effects, effects);
  }

  @override
  int get hashCode =>
      Object.hash(compositionId, layerId, Object.hashAll(effects));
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
