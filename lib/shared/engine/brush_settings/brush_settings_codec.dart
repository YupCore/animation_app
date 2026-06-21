import 'brush_decode.dart';
import 'brush_parameter.dart';

class BrushSettingsBridgeKeys {
  const BrushSettingsBridgeKeys._();

  static const name = 'name';
  static const blendMode = 'blend_mode';
  static const type = 'type';
  static const textureScale = 'textureScale';
  static const brushTipUri = 'brushTipURI';
  static const maskUri = 'maskURI';
  static const tipColorMode = 'tipColorMode';
  static const size = 'size';
  static const opacity = 'opacity';
  static const flow = 'flow';
  static const hardness = 'hardness';
  static const sharpness = 'sharpness';
  static const spacing = 'spacing';
  static const ratio = 'ratio';
  static const softness = 'softness';
  static const dabShape = 'dabShape';
  static const hfade = 'hfade';
  static const vfade = 'vfade';
  static const density = 'density';
  static const randomness = 'randomness';
  static const superellipsePower = 'superellipsePower';
  static const spikeCount = 'spikeCount';
  static const spikeDepth = 'spikeDepth';
  static const dabsPerBasicRadius = 'dabsPerBasicRadius';
  static const dabsPerActualRadius = 'dabsPerActualRadius';
  static const dabsPerSecond = 'dabsPerSecond';
  static const rotationSmoothingSeconds = 'rotationSmoothingSeconds';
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
  static const smudge = 'smudge';
  static const blur = 'blur';
  static const liquify = 'liquify';
  static const airbrush = 'airbrush';
  static const precision = 'precision';
  static const color = 'color';
  static const smoothing = 'smoothing';
  static const sizeFade = 'size_fade';
  static const opacityFade = 'opacity_fade';
  static const fill = 'fill';
}

double readDouble(Map<Object?, Object?> map, Object key, double fallback) {
  return toDouble(map[key]) ?? fallback;
}

bool readBool(Map<Object?, Object?> map, Object key, bool fallback) {
  return toBool(map[key]) ?? fallback;
}

T readEnumValue<T>(
  Iterable<T> values,
  Object? raw,
  int Function(T value) code,
  T fallback,
) {
  final parsed = toInt(raw);
  if (parsed == null) {
    return fallback;
  }
  for (final value in values) {
    if (code(value) == parsed) {
      return value;
    }
  }
  return fallback;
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
