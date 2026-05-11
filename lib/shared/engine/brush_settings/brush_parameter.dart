import 'brush_enums.dart';

class CurvePoint {
  const CurvePoint({required this.x, required this.y});

  final double x;
  final double y;

  List<double> toList() => [x, y];

  factory CurvePoint.fromDynamic(Object? value) {
    if (value is List && value.length >= 2) {
      final x = _readDouble(value[0]);
      final y = _readDouble(value[1]);
      if (x != null && y != null) {
        return CurvePoint(x: x, y: y);
      }
    }

    if (value is Map) {
      final map = value.cast<Object?, Object?>();
      final x = _readDouble(map['x']);
      final y = _readDouble(map['y']);
      if (x != null && y != null) {
        return CurvePoint(x: x, y: y);
      }
    }

    return const CurvePoint(x: 0.0, y: 0.0);
  }
}

class ParameterSettings {
  const ParameterSettings({
    required this.baseValue,
    this.source = InputSource.constant,
    this.minFactor = 0.0,
    this.curve = const [],
  });

  final double baseValue;
  final InputSource source;
  final double minFactor;
  final List<CurvePoint> curve;

  ParameterSettings copyWith({
    double? baseValue,
    InputSource? source,
    double? minFactor,
    List<CurvePoint>? curve,
  }) {
    return ParameterSettings(
      baseValue: baseValue ?? this.baseValue,
      source: source ?? this.source,
      minFactor: minFactor ?? this.minFactor,
      curve: curve ?? this.curve,
    );
  }

  Map<String, Object> toMap() {
    return {
      'baseValue': baseValue,
      'source': source.value,
      'minFactor': minFactor,
      if (curve.isNotEmpty) 'curve': curve.map((it) => it.toList()).toList(),
    };
  }

  factory ParameterSettings.fromDynamic(
    Object? value, {
    required double fallbackValue,
  }) {
    if (value is num) {
      return ParameterSettings(baseValue: value.toDouble());
    }

    final map = value is Map ? value.cast<Object?, Object?>() : const {};
    final curveValue = map['curve'];
    final curve = curveValue is List
        ? curveValue.map(CurvePoint.fromDynamic).toList(growable: false)
        : const <CurvePoint>[];

    return ParameterSettings(
      baseValue: _readDouble(map['baseValue']) ?? fallbackValue,
      source: _readInputSource(map['source']) ?? InputSource.constant,
      minFactor: _readDouble(map['minFactor']) ?? 0.0,
      curve: curve,
    );
  }
}

InputSource? _readInputSource(Object? value) {
  final index = _readInt(value);
  if (index == null || index < 0 || index >= InputSource.values.length) {
    return null;
  }
  return InputSource.values[index];
}

double? _readDouble(Object? value) {
  if (value is num) {
    return value.toDouble();
  }
  if (value is String) {
    return double.tryParse(value);
  }
  return null;
}

int? _readInt(Object? value) {
  if (value is int) {
    return value;
  }
  if (value is num) {
    return value.toInt();
  }
  if (value is String) {
    return int.tryParse(value);
  }
  return null;
}
