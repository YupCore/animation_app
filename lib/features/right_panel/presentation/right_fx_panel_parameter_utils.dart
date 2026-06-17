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
  return _evaluateEnabledWhen(parameter.enabledWhen, parameters);
}

bool _isParameterEnabled(
  EngineEffectParameter parameter,
  Map<String, Object?> parameters,
) {
  return _evaluateEnabledWhen(parameter.enabledWhen, parameters);
}

bool _evaluateEnabledWhen(Object? condition, Map<String, Object?> parameters) {
  if (condition == null || condition is! Map) {
    return true;
  }
  final all = condition['all'];
  if (all is List) {
    return all.every((entry) => _evaluateEnabledWhen(entry, parameters));
  }
  final any = condition['any'];
  if (any is List) {
    return any.any((entry) => _evaluateEnabledWhen(entry, parameters));
  }
  final paramId = condition['param'];
  if (paramId is! String) {
    return true;
  }
  final value = parameters[paramId];
  if (condition.containsKey('eq')) {
    return _parameterValueEquals(value, condition['eq']);
  }
  if (condition.containsKey('neq')) {
    return !_parameterValueEquals(value, condition['neq']);
  }
  if (condition.containsKey('in')) {
    final values = condition['in'];
    return values is List &&
        values.any((entry) => _parameterValueEquals(value, entry));
  }
  if (condition.containsKey('notIn')) {
    final values = condition['notIn'];
    return values is List &&
        !values.any((entry) => _parameterValueEquals(value, entry));
  }
  final numericValue = _numberValue(value);
  if (condition.containsKey('gt')) {
    return numericValue > _numberValue(condition['gt']);
  }
  if (condition.containsKey('gte')) {
    return numericValue >= _numberValue(condition['gte']);
  }
  if (condition.containsKey('lt')) {
    return numericValue < _numberValue(condition['lt']);
  }
  if (condition.containsKey('lte')) {
    return numericValue <= _numberValue(condition['lte']);
  }
  return true;
}

bool _parameterValueEquals(Object? left, Object? right) {
  if (left is num && right is num) {
    return (left.toDouble() - right.toDouble()).abs() < 0.000001;
  }
  if (left is List && right is List && left.length == right.length) {
    for (var index = 0; index < left.length; index += 1) {
      if (!_parameterValueEquals(left[index], right[index])) {
        return false;
      }
    }
    return true;
  }
  return left == right;
}

bool _parameterMapsEqual(
  Map<String, Object?> left,
  Map<String, Object?> right,
) {
  if (identical(left, right)) {
    return true;
  }
  if (left.length != right.length) {
    return false;
  }
  for (final entry in left.entries) {
    if (!right.containsKey(entry.key) ||
        !_parameterValueEquals(entry.value, right[entry.key])) {
      return false;
    }
  }
  return true;
}

double _numberValue(Object? value) {
  return value is num ? value.toDouble() : 0.0;
}

List<double> _doubleList(Object? value, int count) {
  if (value is List && value.length == count) {
    return [for (final entry in value) entry is num ? entry.toDouble() : 0.0];
  }
  return List<double>.filled(count, 0.0);
}

List<double> _colorValue(Object? value) => _doubleList(value, 4);

ColorDerivative _colorDerivativeFromLinear(List<double> value) {
  int channel(double component) => (component.clamp(0.0, 1.0) * 255).round();
  return ColorDerivative.fromColor(
    Color.fromRGBO(
      channel(value[0]),
      channel(value[1]),
      channel(value[2]),
      value[3].clamp(0.0, 1.0),
    ),
  );
}

List<double> _linearFromColor(ColorDerivative color) {
  final rgba = color.toColor();
  return <double>[rgba.r, rgba.g, rgba.b, rgba.a];
}
