import 'package:animation_app/shared/engine/engine_effect_package.dart';

bool effectParameterVisible(
  EngineEffectParameter parameter,
  Map<String, Object?> parameters,
) {
  return _evaluateEnabledWhen(parameter.enabledWhen, parameters);
}

bool effectParameterEnabled(
  EngineEffectParameter parameter,
  Map<String, Object?> parameters,
) {
  return _evaluateEnabledWhen(parameter.enabledWhen, parameters);
}

bool effectParameterValueEquals(Object? left, Object? right) {
  if (left is num && right is num) {
    return (left.toDouble() - right.toDouble()).abs() < 0.000001;
  }
  if (left is List && right is List && left.length == right.length) {
    for (var index = 0; index < left.length; index += 1) {
      if (!effectParameterValueEquals(left[index], right[index])) {
        return false;
      }
    }
    return true;
  }
  return left == right;
}

bool effectParameterMapsEqual(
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
        !effectParameterValueEquals(entry.value, right[entry.key])) {
      return false;
    }
  }
  return true;
}

double effectParameterNumberValue(Object? value) {
  return value is num ? value.toDouble() : 0.0;
}

List<double> effectParameterDoubleList(Object? value, int count) {
  if (value is List && value.length == count) {
    return [for (final entry in value) entry is num ? entry.toDouble() : 0.0];
  }
  return List<double>.filled(count, 0.0);
}

List<double> effectParameterColorValue(Object? value) =>
    effectParameterDoubleList(value, 4);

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
    return effectParameterValueEquals(value, condition['eq']);
  }
  if (condition.containsKey('neq')) {
    return !effectParameterValueEquals(value, condition['neq']);
  }
  if (condition.containsKey('in')) {
    final values = condition['in'];
    return values is List &&
        values.any((entry) => effectParameterValueEquals(value, entry));
  }
  if (condition.containsKey('notIn')) {
    final values = condition['notIn'];
    return values is List &&
        !values.any((entry) => effectParameterValueEquals(value, entry));
  }
  final numericValue = effectParameterNumberValue(value);
  if (condition.containsKey('gt')) {
    return numericValue > effectParameterNumberValue(condition['gt']);
  }
  if (condition.containsKey('gte')) {
    return numericValue >= effectParameterNumberValue(condition['gte']);
  }
  if (condition.containsKey('lt')) {
    return numericValue < effectParameterNumberValue(condition['lt']);
  }
  if (condition.containsKey('lte')) {
    return numericValue <= effectParameterNumberValue(condition['lte']);
  }
  return true;
}
