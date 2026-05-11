import 'brush_decode.dart';
import 'brush_enums.dart';
import 'brush_settings_keys.dart';

class CurvePoint {
  const CurvePoint({required this.x, required this.y});

  final double x;
  final double y;

  List<double> toList() => [x, y];

  factory CurvePoint.fromDynamic(Object? value) {
    if (value is List && value.length >= 2) {
      final x = toDouble(value[0]);
      final y = toDouble(value[1]);
      if (x != null && y != null) {
        return CurvePoint(x: x, y: y);
      }
    }

    if (value is Map) {
      final map = value.cast<Object?, Object?>();
      final x = toDouble(map[ParameterKeys.x]);
      final y = toDouble(map[ParameterKeys.y]);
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
      ParameterKeys.baseValue: baseValue,
      ParameterKeys.source: source.value,
      ParameterKeys.minFactor: minFactor,
      if (curve.isNotEmpty)
        ParameterKeys.curve: curve.map((it) => it.toList()).toList(),
    };
  }

  factory ParameterSettings.fromDynamic(
    Object? value, {
    required double fallbackValue,
  }) {
    if (value is num) {
      return ParameterSettings(baseValue: value.toDouble());
    }

    final map = asBrushMap(value);
    final curveValue = map[ParameterKeys.curve];
    final curve = curveValue is List
        ? curveValue.map(CurvePoint.fromDynamic).toList(growable: false)
        : const <CurvePoint>[];

    return ParameterSettings(
      baseValue: toDouble(map[ParameterKeys.baseValue]) ?? fallbackValue,
      source:
          _readInputSource(map[ParameterKeys.source]) ?? InputSource.constant,
      minFactor: toDouble(map[ParameterKeys.minFactor]) ?? 0.0,
      curve: curve,
    );
  }
}

InputSource? _readInputSource(Object? value) {
  final parsed = toInt(value);
  if (parsed == null) {
    return null;
  }
  for (final source in InputSource.values) {
    if (source.value == parsed) {
      return source;
    }
  }
  return null;
}
