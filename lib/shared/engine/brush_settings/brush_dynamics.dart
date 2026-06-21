import 'brush_decode.dart';
import 'brush_enums.dart';
import 'brush_parameter.dart';
import 'brush_settings_codec.dart';
import 'brush_settings_keys.dart';
import '../binary/binary_reader.dart';
import '../binary/binary_writer.dart';

class FadeSettings {
  const FadeSettings({
    this.start = 1.0,
    this.end = 1.0,
    this.fadeDistance = 3.0,
    this.forceFadeOut = false,
  });

  final double start;
  final double end;
  final double fadeDistance;
  final bool forceFadeOut;

  FadeSettings copyWith({
    double? start,
    double? end,
    double? fadeDistance,
    bool? forceFadeOut,
  }) {
    return FadeSettings(
      start: start ?? this.start,
      end: end ?? this.end,
      fadeDistance: fadeDistance ?? this.fadeDistance,
      forceFadeOut: forceFadeOut ?? this.forceFadeOut,
    );
  }

  Map<String, Object> toMap() => {
    FadeKeys.start: start,
    FadeKeys.end: end,
    FadeKeys.fadeDistance: fadeDistance,
    FadeKeys.forceFadeOut: forceFadeOut,
  };

  void writeTo(BinaryWriter writer) {
    writer.writeF32(start);
    writer.writeF32(end);
    writer.writeF32(fadeDistance);
    writer.writeBoolU8(forceFadeOut);
  }

  factory FadeSettings.readFrom(BinaryReader reader) {
    return FadeSettings(
      start: reader.readF32(),
      end: reader.readF32(),
      fadeDistance: reader.readF32(),
      forceFadeOut: reader.readBoolU8(),
    );
  }

  factory FadeSettings.fromDynamic(Object? value) {
    final map = asBrushMap(value);
    return FadeSettings(
      start: readDouble(map, FadeKeys.start, 1.0),
      end: readDouble(map, FadeKeys.end, 1.0),
      fadeDistance: readDouble(map, FadeKeys.fadeDistance, 3.0),
      forceFadeOut: readBool(map, FadeKeys.forceFadeOut, false),
    );
  }
}

class MirrorSettings {
  const MirrorSettings({
    this.horizontalEnabled = false,
    this.verticalEnabled = false,
    this.sensor = const ParameterSettings(baseValue: 1.0),
  });

  final bool horizontalEnabled;
  final bool verticalEnabled;
  final ParameterSettings sensor;

  MirrorSettings copyWith({
    bool? horizontalEnabled,
    bool? verticalEnabled,
    ParameterSettings? sensor,
  }) {
    return MirrorSettings(
      horizontalEnabled: horizontalEnabled ?? this.horizontalEnabled,
      verticalEnabled: verticalEnabled ?? this.verticalEnabled,
      sensor: sensor ?? this.sensor,
    );
  }

  Map<String, Object> toMap() => {
    MirrorKeys.horizontalEnabled: horizontalEnabled,
    MirrorKeys.verticalEnabled: verticalEnabled,
    MirrorKeys.sensor: sensor.toMap(),
  };

  void writeTo(BinaryWriter writer) {
    writer.writeBoolU8(horizontalEnabled);
    writer.writeBoolU8(verticalEnabled);
    sensor.writeTo(writer);
  }

  factory MirrorSettings.readFrom(BinaryReader reader) {
    return MirrorSettings(
      horizontalEnabled: reader.readBoolU8(),
      verticalEnabled: reader.readBoolU8(),
      sensor: ParameterSettings.readFrom(reader),
    );
  }

  factory MirrorSettings.fromDynamic(Object? value) {
    final map = asBrushMap(value);
    return MirrorSettings(
      horizontalEnabled: readBool(map, MirrorKeys.horizontalEnabled, false),
      verticalEnabled: readBool(map, MirrorKeys.verticalEnabled, false),
      sensor: readParameter(map, MirrorKeys.sensor, fallbackValue: 1.0),
    );
  }
}

class ScatterSettings {
  const ScatterSettings({
    this.axisX = true,
    this.axisY = true,
    this.amount = const ParameterSettings(baseValue: 0.0),
  });

  final bool axisX;
  final bool axisY;
  final ParameterSettings amount;

  ScatterSettings copyWith({
    bool? axisX,
    bool? axisY,
    ParameterSettings? amount,
  }) {
    return ScatterSettings(
      axisX: axisX ?? this.axisX,
      axisY: axisY ?? this.axisY,
      amount: amount ?? this.amount,
    );
  }

  Map<String, Object> toMap() => {
    ScatterKeys.axisX: axisX,
    ScatterKeys.axisY: axisY,
    ScatterKeys.amount: amount.toMap(),
  };

  void writeTo(BinaryWriter writer) {
    writer.writeBoolU8(axisX);
    writer.writeBoolU8(axisY);
    amount.writeTo(writer);
  }

  factory ScatterSettings.readFrom(BinaryReader reader) {
    return ScatterSettings(
      axisX: reader.readBoolU8(),
      axisY: reader.readBoolU8(),
      amount: ParameterSettings.readFrom(reader),
    );
  }

  factory ScatterSettings.fromDynamic(Object? value) {
    final map = asBrushMap(value);
    return ScatterSettings(
      axisX: readBool(map, ScatterKeys.axisX, true),
      axisY: readBool(map, ScatterKeys.axisY, true),
      amount: readParameter(map, ScatterKeys.amount, fallbackValue: 0.0),
    );
  }
}

class ColorDynamics {
  const ColorDynamics({
    this.hue = const ParameterSettings(baseValue: 0.0),
    this.saturation = const ParameterSettings(baseValue: 0.0),
    this.value = const ParameterSettings(baseValue: 0.0),
    this.pressureHue = false,
    this.pressureSaturation = false,
    this.pressureValue = false,
  });

  final ParameterSettings hue;
  final ParameterSettings saturation;
  final ParameterSettings value;
  final bool pressureHue;
  final bool pressureSaturation;
  final bool pressureValue;

  ColorDynamics copyWith({
    ParameterSettings? hue,
    ParameterSettings? saturation,
    ParameterSettings? value,
    bool? pressureHue,
    bool? pressureSaturation,
    bool? pressureValue,
  }) {
    return ColorDynamics(
      hue: hue ?? this.hue,
      saturation: saturation ?? this.saturation,
      value: value ?? this.value,
      pressureHue: pressureHue ?? this.pressureHue,
      pressureSaturation: pressureSaturation ?? this.pressureSaturation,
      pressureValue: pressureValue ?? this.pressureValue,
    );
  }

  Map<String, Object> toMap() => {
    ColorDynamicsKeys.hue: hue.toMap(),
    ColorDynamicsKeys.saturation: saturation.toMap(),
    ColorDynamicsKeys.value: value.toMap(),
    ColorDynamicsKeys.pressureHue: pressureHue,
    ColorDynamicsKeys.pressureSaturation: pressureSaturation,
    ColorDynamicsKeys.pressureValue: pressureValue,
  };

  void writeTo(BinaryWriter writer) {
    hue.writeTo(writer);
    saturation.writeTo(writer);
    value.writeTo(writer);
    writer.writeBoolU8(pressureHue);
    writer.writeBoolU8(pressureSaturation);
    writer.writeBoolU8(pressureValue);
  }

  factory ColorDynamics.readFrom(BinaryReader reader) {
    return ColorDynamics(
      hue: ParameterSettings.readFrom(reader),
      saturation: ParameterSettings.readFrom(reader),
      value: ParameterSettings.readFrom(reader),
      pressureHue: reader.readBoolU8(),
      pressureSaturation: reader.readBoolU8(),
      pressureValue: reader.readBoolU8(),
    );
  }

  factory ColorDynamics.fromDynamic(Object? value) {
    final map = asBrushMap(value);
    return ColorDynamics(
      hue: readParameter(map, ColorDynamicsKeys.hue, fallbackValue: 0.0),
      saturation: readParameter(
        map,
        ColorDynamicsKeys.saturation,
        fallbackValue: 0.0,
      ),
      value: readParameter(map, ColorDynamicsKeys.value, fallbackValue: 0.0),
      pressureHue: readBool(map, ColorDynamicsKeys.pressureHue, false),
      pressureSaturation: readBool(
        map,
        ColorDynamicsKeys.pressureSaturation,
        false,
      ),
      pressureValue: readBool(map, ColorDynamicsKeys.pressureValue, false),
    );
  }
}

class ColorMixSettings {
  const ColorMixSettings({
    this.darken = const ParameterSettings(baseValue: 0.0),
    this.mix = const ParameterSettings(baseValue: 0.0),
    this.pressureDarken = false,
    this.pressureMix = false,
  });

  final ParameterSettings darken;
  final ParameterSettings mix;
  final bool pressureDarken;
  final bool pressureMix;

  ColorMixSettings copyWith({
    ParameterSettings? darken,
    ParameterSettings? mix,
    bool? pressureDarken,
    bool? pressureMix,
  }) {
    return ColorMixSettings(
      darken: darken ?? this.darken,
      mix: mix ?? this.mix,
      pressureDarken: pressureDarken ?? this.pressureDarken,
      pressureMix: pressureMix ?? this.pressureMix,
    );
  }

  Map<String, Object> toMap() => {
    ColorMixKeys.darken: darken.toMap(),
    ColorMixKeys.mix: mix.toMap(),
    ColorMixKeys.pressureDarken: pressureDarken,
    ColorMixKeys.pressureMix: pressureMix,
  };

  void writeTo(BinaryWriter writer) {
    darken.writeTo(writer);
    mix.writeTo(writer);
    writer.writeBoolU8(pressureDarken);
    writer.writeBoolU8(pressureMix);
  }

  factory ColorMixSettings.readFrom(BinaryReader reader) {
    return ColorMixSettings(
      darken: ParameterSettings.readFrom(reader),
      mix: ParameterSettings.readFrom(reader),
      pressureDarken: reader.readBoolU8(),
      pressureMix: reader.readBoolU8(),
    );
  }

  factory ColorMixSettings.fromDynamic(Object? value) {
    final map = asBrushMap(value);
    return ColorMixSettings(
      darken: readParameter(map, ColorMixKeys.darken, fallbackValue: 0.0),
      mix: readParameter(map, ColorMixKeys.mix, fallbackValue: 0.0),
      pressureDarken: readBool(map, ColorMixKeys.pressureDarken, false),
      pressureMix: readBool(map, ColorMixKeys.pressureMix, false),
    );
  }
}

class SmudgeSettings {
  const SmudgeSettings({
    this.mode = SmudgeMode.smear,
    this.pickup = const ParameterSettings(baseValue: 0.0),
    this.length = const ParameterSettings(baseValue: 0.35),
    this.radius = const ParameterSettings(baseValue: 0.45),
    this.colorBlend = const ParameterSettings(baseValue: 0.0),
  });

  final SmudgeMode mode;
  final ParameterSettings pickup;
  final ParameterSettings length;
  final ParameterSettings radius;
  final ParameterSettings colorBlend;

  SmudgeSettings copyWith({
    SmudgeMode? mode,
    ParameterSettings? pickup,
    ParameterSettings? length,
    ParameterSettings? radius,
    ParameterSettings? colorBlend,
  }) {
    return SmudgeSettings(
      mode: mode ?? this.mode,
      pickup: pickup ?? this.pickup,
      length: length ?? this.length,
      radius: radius ?? this.radius,
      colorBlend: colorBlend ?? this.colorBlend,
    );
  }

  Map<String, Object> toMap() => {
    SmudgeKeys.mode: mode.value,
    SmudgeKeys.pickup: pickup.toMap(),
    SmudgeKeys.length: length.toMap(),
    SmudgeKeys.radius: radius.toMap(),
    SmudgeKeys.colorBlend: colorBlend.toMap(),
  };

  void writeTo(BinaryWriter writer) {
    writer.writeU32(mode.value);
    pickup.writeTo(writer);
    length.writeTo(writer);
    radius.writeTo(writer);
    colorBlend.writeTo(writer);
  }

  factory SmudgeSettings.readFrom(BinaryReader reader) {
    return SmudgeSettings(
      mode: _smudgeModeFromValue(reader.readU32()),
      pickup: ParameterSettings.readFrom(reader),
      length: ParameterSettings.readFrom(reader),
      radius: ParameterSettings.readFrom(reader),
      colorBlend: ParameterSettings.readFrom(reader),
    );
  }

  factory SmudgeSettings.fromDynamic(Object? value) {
    final map = asBrushMap(value);
    return SmudgeSettings(
      mode: readEnumValue(
        SmudgeMode.values,
        map[SmudgeKeys.mode],
        (value) => value.value,
        SmudgeMode.smear,
      ),
      pickup: readParameter(map, SmudgeKeys.pickup, fallbackValue: 0.0),
      length: readParameter(map, SmudgeKeys.length, fallbackValue: 0.35),
      radius: readParameter(map, SmudgeKeys.radius, fallbackValue: 0.45),
      colorBlend: readParameter(map, SmudgeKeys.colorBlend, fallbackValue: 0.0),
    );
  }
}

class LiquifySettings {
  const LiquifySettings({
    this.mode = LiquifyMode.push,
    this.strength = const ParameterSettings(baseValue: 0.75),
    this.radius = const ParameterSettings(baseValue: 0.45),
  });

  final LiquifyMode mode;
  final ParameterSettings strength;
  final ParameterSettings radius;

  LiquifySettings copyWith({
    LiquifyMode? mode,
    ParameterSettings? strength,
    ParameterSettings? radius,
  }) {
    return LiquifySettings(
      mode: mode ?? this.mode,
      strength: strength ?? this.strength,
      radius: radius ?? this.radius,
    );
  }

  Map<String, Object> toMap() => {
    LiquifyKeys.mode: mode.value,
    LiquifyKeys.strength: strength.toMap(),
    LiquifyKeys.radius: radius.toMap(),
  };

  void writeTo(BinaryWriter writer) {
    writer.writeU32(mode.value);
    strength.writeTo(writer);
    radius.writeTo(writer);
  }

  factory LiquifySettings.readFrom(BinaryReader reader) {
    return LiquifySettings(
      mode: _liquifyModeFromValue(reader.readU32()),
      strength: ParameterSettings.readFrom(reader),
      radius: ParameterSettings.readFrom(reader),
    );
  }

  factory LiquifySettings.fromDynamic(Object? value) {
    final map = asBrushMap(value);
    return LiquifySettings(
      mode: readEnumValue(
        LiquifyMode.values,
        map[LiquifyKeys.mode],
        (value) => value.value,
        LiquifyMode.push,
      ),
      strength: readParameter(map, LiquifyKeys.strength, fallbackValue: 0.75),
      radius: readParameter(map, LiquifyKeys.radius, fallbackValue: 0.45),
    );
  }
}

SmudgeMode _smudgeModeFromValue(int value) {
  for (final mode in SmudgeMode.values) {
    if (mode.value == value) {
      return mode;
    }
  }
  return SmudgeMode.smear;
}

LiquifyMode _liquifyModeFromValue(int value) {
  for (final mode in LiquifyMode.values) {
    if (mode.value == value) {
      return mode;
    }
  }
  return LiquifyMode.push;
}

class BlurSettings {
  const BlurSettings({
    this.strength = const ParameterSettings(baseValue: 0.75),
    this.radius = const ParameterSettings(baseValue: 0.45),
  });

  final ParameterSettings strength;
  final ParameterSettings radius;

  BlurSettings copyWith({
    ParameterSettings? strength,
    ParameterSettings? radius,
  }) {
    return BlurSettings(
      strength: strength ?? this.strength,
      radius: radius ?? this.radius,
    );
  }

  Map<String, Object> toMap() => {
    BlurKeys.strength: strength.toMap(),
    BlurKeys.radius: radius.toMap(),
  };

  void writeTo(BinaryWriter writer) {
    strength.writeTo(writer);
    radius.writeTo(writer);
  }

  factory BlurSettings.readFrom(BinaryReader reader) {
    return BlurSettings(
      strength: ParameterSettings.readFrom(reader),
      radius: ParameterSettings.readFrom(reader),
    );
  }

  factory BlurSettings.fromDynamic(Object? value) {
    final map = asBrushMap(value);
    return BlurSettings(
      strength: readParameter(map, BlurKeys.strength, fallbackValue: 0.75),
      radius: readParameter(map, BlurKeys.radius, fallbackValue: 0.45),
    );
  }
}

/// Bucket fill tool settings. Matches the C++ `FillSettings` in
/// `EngineCore/include/brush_engine/brush.h`.
class FillSettings {
  const FillSettings({
    this.tolerance = 0.0,
    this.contiguous = true,
  });

  final double tolerance;
  final bool contiguous;

  FillSettings copyWith({
    double? tolerance,
    bool? contiguous,
  }) {
    return FillSettings(
      tolerance: tolerance ?? this.tolerance,
      contiguous: contiguous ?? this.contiguous,
    );
  }

  Map<String, Object> toMap() => {
    FillKeys.tolerance: tolerance,
    FillKeys.contiguous: contiguous,
  };

  void writeTo(BinaryWriter writer) {
    writer.writeF32(tolerance);
    writer.writeBoolU8(contiguous);
  }

  factory FillSettings.readFrom(BinaryReader reader) {
    return FillSettings(
      tolerance: reader.readF32(),
      contiguous: reader.readBoolU8(),
    );
  }

  factory FillSettings.fromDynamic(Object? value) {
    final map = asBrushMap(value);
    return FillSettings(
      tolerance: readDouble(map, FillKeys.tolerance, 0.0),
      contiguous: readBool(map, FillKeys.contiguous, true),
    );
  }
}

class AirbrushSettings {
  const AirbrushSettings({
    this.enabled = false,
    this.rate = 20.0,
    this.ignoreSpacing = false,
  });

  final bool enabled;
  final double rate;
  final bool ignoreSpacing;

  AirbrushSettings copyWith({
    bool? enabled,
    double? rate,
    bool? ignoreSpacing,
  }) {
    return AirbrushSettings(
      enabled: enabled ?? this.enabled,
      rate: rate ?? this.rate,
      ignoreSpacing: ignoreSpacing ?? this.ignoreSpacing,
    );
  }

  Map<String, Object> toMap() => {
    AirbrushKeys.enabled: enabled,
    AirbrushKeys.rate: rate,
    AirbrushKeys.ignoreSpacing: ignoreSpacing,
  };

  void writeTo(BinaryWriter writer) {
    writer.writeBoolU8(enabled);
    writer.writeF32(rate);
    writer.writeBoolU8(ignoreSpacing);
  }

  factory AirbrushSettings.readFrom(BinaryReader reader) {
    return AirbrushSettings(
      enabled: reader.readBoolU8(),
      rate: reader.readF32(),
      ignoreSpacing: reader.readBoolU8(),
    );
  }

  factory AirbrushSettings.fromDynamic(Object? value) {
    final map = asBrushMap(value);
    return AirbrushSettings(
      enabled: readBool(map, AirbrushKeys.enabled, false),
      rate: readDouble(map, AirbrushKeys.rate, 20.0),
      ignoreSpacing: readBool(map, AirbrushKeys.ignoreSpacing, false),
    );
  }
}

class PrecisionSettings {
  const PrecisionSettings({
    this.maxPressureDelta = 1.0,
    this.autoSmoothing = false,
    this.antiAliasing = 0.5,
    this.useWeightedSmoothing = false,
  });

  final double maxPressureDelta;
  final bool autoSmoothing;
  final double antiAliasing;
  final bool useWeightedSmoothing;

  PrecisionSettings copyWith({
    double? maxPressureDelta,
    bool? autoSmoothing,
    double? antiAliasing,
    bool? useWeightedSmoothing,
  }) {
    return PrecisionSettings(
      maxPressureDelta: maxPressureDelta ?? this.maxPressureDelta,
      autoSmoothing: autoSmoothing ?? this.autoSmoothing,
      antiAliasing: antiAliasing ?? this.antiAliasing,
      useWeightedSmoothing: useWeightedSmoothing ?? this.useWeightedSmoothing,
    );
  }

  Map<String, Object> toMap() => {
    PrecisionKeys.maxPressureDelta: maxPressureDelta,
    PrecisionKeys.autoSmoothing: autoSmoothing,
    PrecisionKeys.antiAliasing: antiAliasing,
    PrecisionKeys.useWeightedSmoothing: useWeightedSmoothing,
  };

  void writeTo(BinaryWriter writer) {
    writer.writeF32(maxPressureDelta);
    writer.writeBoolU8(autoSmoothing);
    writer.writeF32(antiAliasing);
    writer.writeBoolU8(useWeightedSmoothing);
  }

  factory PrecisionSettings.readFrom(BinaryReader reader) {
    return PrecisionSettings(
      maxPressureDelta: reader.readF32(),
      autoSmoothing: reader.readBoolU8(),
      antiAliasing: reader.readF32(),
      useWeightedSmoothing: reader.readBoolU8(),
    );
  }

  factory PrecisionSettings.fromDynamic(Object? value) {
    final map = asBrushMap(value);
    return PrecisionSettings(
      maxPressureDelta: readDouble(map, PrecisionKeys.maxPressureDelta, 1.0),
      autoSmoothing: readBool(map, PrecisionKeys.autoSmoothing, false),
      antiAliasing: readDouble(map, PrecisionKeys.antiAliasing, 0.5),
      useWeightedSmoothing: readBool(
        map,
        PrecisionKeys.useWeightedSmoothing,
        false,
      ),
    );
  }
}
