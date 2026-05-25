import 'brush_decode.dart';
import 'brush_enums.dart';
import 'brush_settings_keys.dart';
import '../binary/binary_reader.dart';
import '../binary/binary_writer.dart';

enum CurveInterpolation {
  off(0),
  linear(1),
  smooth(2),
  easeIn(3),
  easeOut(4),
  easeInOut(5);

  const CurveInterpolation(this.value);

  final int value;
}

class CurvePoint {
  const CurvePoint({
    required this.x,
    required this.y,
    this.interpolation = CurveInterpolation.smooth,
  });

  final double x;
  final double y;
  final CurveInterpolation interpolation;

  CurvePoint copyWith({
    double? x,
    double? y,
    CurveInterpolation? interpolation,
  }) {
    return CurvePoint(
      x: x ?? this.x,
      y: y ?? this.y,
      interpolation: interpolation ?? this.interpolation,
    );
  }

  List<Object> toList() => [x, y, interpolation.value];

  void writeTo(BinaryWriter writer) {
    writer.writeF32(x);
    writer.writeF32(y);
    writer.writeU32(interpolation.value);
  }

  factory CurvePoint.readFrom(BinaryReader reader) {
    return CurvePoint(
      x: reader.readF32(),
      y: reader.readF32(),
      interpolation: _interpolationFromValue(reader.readU32()),
    );
  }

  factory CurvePoint.fromDynamic(
    Object? value, {
    CurveInterpolation fallbackInterpolation = CurveInterpolation.smooth,
  }) {
    if (value is List && value.length >= 2) {
      final x = toDouble(value[0]);
      final y = toDouble(value[1]);
      if (x != null && y != null) {
        return CurvePoint(
          x: x,
          y: y,
          interpolation:
              _readCurveInterpolation(value.length >= 3 ? value[2] : null) ??
              fallbackInterpolation,
        );
      }
    }

    if (value is Map) {
      final map = value.cast<Object?, Object?>();
      final x = toDouble(map[ParameterKeys.x]);
      final y = toDouble(map[ParameterKeys.y]);
      if (x != null && y != null) {
        return CurvePoint(
          x: x,
          y: y,
          interpolation:
              _readCurveInterpolation(map[ParameterKeys.interpolation]) ??
              fallbackInterpolation,
        );
      }
    }

    return CurvePoint(x: 0.0, y: 0.0, interpolation: fallbackInterpolation);
  }
}

class ParameterSettings {
  const ParameterSettings({
    required this.baseValue,
    this.source = InputSource.constant,
    this.minFactor = 0.0,
    this.interpolation = CurveInterpolation.smooth,
    this.curve = const [],
  });

  final double baseValue;
  final InputSource source;
  final double minFactor;
  final CurveInterpolation interpolation;
  final List<CurvePoint> curve;

  ParameterSettings copyWith({
    double? baseValue,
    InputSource? source,
    double? minFactor,
    CurveInterpolation? interpolation,
    List<CurvePoint>? curve,
  }) {
    return ParameterSettings(
      baseValue: baseValue ?? this.baseValue,
      source: source ?? this.source,
      minFactor: minFactor ?? this.minFactor,
      interpolation: interpolation ?? this.interpolation,
      curve: curve ?? this.curve,
    );
  }

  Map<String, Object> toMap() {
    return {
      ParameterKeys.baseValue: baseValue,
      ParameterKeys.source: source.value,
      ParameterKeys.minFactor: minFactor,
      ParameterKeys.interpolation: interpolation.value,
      if (curve.isNotEmpty)
        ParameterKeys.curve: curve.map((it) => it.toList()).toList(),
    };
  }

  void writeTo(BinaryWriter writer) {
    writer.writeF32(baseValue);
    writer.writeU32(source.value);
    writer.writeF32(minFactor);
    writer.writeU32(interpolation.value);
    writer.writeList(curve, (point) => point.writeTo(writer));
  }

  factory ParameterSettings.readFrom(BinaryReader reader) {
    final baseValue = reader.readF32();
    final sourceValue = reader.readU32();
    final minFactor = reader.readF32();
    final interpolationValue = reader.readU32();
    final curve = reader.readList(() => CurvePoint.readFrom(reader));
    return ParameterSettings(
      baseValue: baseValue,
      source: _inputSourceFromValue(sourceValue),
      minFactor: minFactor,
      interpolation: _interpolationFromValue(interpolationValue),
      curve: curve,
    );
  }

  factory ParameterSettings.fromDynamic(
    Object? value, {
    required double fallbackValue,
  }) {
    if (value is num) {
      return ParameterSettings(baseValue: value.toDouble());
    }

    final map = asBrushMap(value);
    final interpolation =
        _readCurveInterpolation(map[ParameterKeys.interpolation]) ??
        CurveInterpolation.smooth;
    final curveValue = map[ParameterKeys.curve];
    final curve = curveValue is List
        ? curveValue
              .map(
                (value) => CurvePoint.fromDynamic(
                  value,
                  fallbackInterpolation: interpolation,
                ),
              )
              .toList(growable: false)
        : const <CurvePoint>[];

    return ParameterSettings(
      baseValue: toDouble(map[ParameterKeys.baseValue]) ?? fallbackValue,
      source:
          _readInputSource(map[ParameterKeys.source]) ?? InputSource.constant,
      minFactor: toDouble(map[ParameterKeys.minFactor]) ?? 0.0,
      interpolation: interpolation,
      curve: curve,
    );
  }
}

CurveInterpolation? _readCurveInterpolation(Object? value) {
  final parsed = toInt(value);
  if (parsed == null) {
    return null;
  }
  return _interpolationFromValue(parsed);
}

CurveInterpolation _interpolationFromValue(int value) {
  for (final interpolation in CurveInterpolation.values) {
    if (interpolation.value == value) {
      return interpolation;
    }
  }
  return CurveInterpolation.smooth;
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

InputSource _inputSourceFromValue(int value) {
  for (final source in InputSource.values) {
    if (source.value == value) {
      return source;
    }
  }
  return InputSource.constant;
}
