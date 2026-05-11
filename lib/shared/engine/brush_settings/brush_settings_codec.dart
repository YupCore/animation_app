import 'brush_parameter.dart';

class BrushSettingsBridgeKeys {
  const BrushSettingsBridgeKeys._();

  static const name = 'name';
  static const blendMode = 'blend_mode';
  static const type = 'type';
  static const textureScale = 'textureScale';
  static const brushTipUri = 'brushTipURI';
  static const maskUri = 'maskURI';
  static const size = 'size';
  static const opacity = 'opacity';
  static const flow = 'flow';
  static const hardness = 'hardness';
  static const sharpness = 'sharpness';
  static const spacing = 'spacing';
  static const ratio = 'ratio';
  static const softness = 'softness';
  static const sharpnessThreshold = 'sharpnessThreshold';
  static const angle = 'angle';
  static const rotationMode = 'rotation_mode';
  static const rotationAmount = 'rotationAmount';
  static const scatter = 'scatter';
  static const mirror = 'mirror';
  static const accumulationMode = 'accumulation_mode';
  static const maskingBrush = 'maskingBrush';
  static const colorDynamics = 'colorDynamics';
  static const colorMix = 'colorMix';
  static const airbrush = 'airbrush';
  static const precision = 'precision';
  static const color = 'color';
  static const smoothing = 'smoothing';
  static const sizeFade = 'size_fade';
  static const opacityFade = 'opacity_fade';
}

Map<Object?, Object?> asBrushMap(Object? value) {
  return value is Map ? value.cast<Object?, Object?>() : const {};
}

double readDouble(Map<Object?, Object?> map, Object key, double fallback) {
  return toDouble(map[key]) ?? fallback;
}

bool readBool(Map<Object?, Object?> map, Object key, bool fallback) {
  return toBool(map[key]) ?? fallback;
}

T readEnumIndex<T>(List<T> values, Object? index, T fallback) {
  final parsed = toInt(index);
  if (parsed == null || parsed < 0 || parsed >= values.length) {
    return fallback;
  }
  return values[parsed];
}

ParameterSettings readParameter(
  Map<Object?, Object?> map,
  Object key, {
  required double fallbackValue,
}) {
  return ParameterSettings.fromDynamic(map[key], fallbackValue: fallbackValue);
}

String readString(Map<Object?, Object?> map, Object key, String fallback) {
  final value = map[key];
  return value is String ? value : fallback;
}

double? toDouble(Object? value) {
  if (value is num) {
    return value.toDouble();
  }
  if (value is String) {
    return double.tryParse(value);
  }
  return null;
}

bool? toBool(Object? value) {
  if (value is bool) {
    return value;
  }
  return null;
}

int? toInt(Object? value) {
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
