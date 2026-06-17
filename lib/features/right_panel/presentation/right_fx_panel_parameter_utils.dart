part of 'right_fx_panel.dart';

EngineLayerEffectStackSnapshot _copyStackWithEffectParameters(
  EngineLayerEffectStackSnapshot stack,
  int effectInstanceId,
  Map<String, Object?> parameters,
) {
  return EngineLayerEffectStackSnapshot(
    compositionId: stack.compositionId,
    layerId: stack.layerId,
    effects: List<EngineLayerEffectSnapshot>.unmodifiable([
      for (final effect in stack.effects)
        if (effect.effectInstanceId == effectInstanceId)
          EngineLayerEffectSnapshot(
            compositionId: effect.compositionId,
            layerId: effect.layerId,
            effectInstanceId: effect.effectInstanceId,
            orderIndex: effect.orderIndex,
            effectId: effect.effectId,
            effectVersion: effect.effectVersion,
            enabled: effect.enabled,
            parameters: Map<String, Object?>.unmodifiable(parameters),
          )
        else
          effect,
    ]),
  );
}

bool _isParameterVisible(
  EngineEffectParameter parameter,
  Map<String, Object?> parameters,
) {
  return effectParameterVisible(parameter, parameters);
}

bool _isParameterEnabled(
  EngineEffectParameter parameter,
  Map<String, Object?> parameters,
) {
  return effectParameterEnabled(parameter, parameters);
}

bool _parameterValueEquals(Object? left, Object? right) {
  return effectParameterValueEquals(left, right);
}

bool _parameterMapsEqual(
  Map<String, Object?> left,
  Map<String, Object?> right,
) {
  return effectParameterMapsEqual(left, right);
}

double _numberValue(Object? value) {
  return effectParameterNumberValue(value);
}

List<double> _doubleList(Object? value, int count) {
  return effectParameterDoubleList(value, count);
}
