import 'brush_parameter.dart';
import 'brush_settings_codec.dart';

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
    'start': start,
    'end': end,
    'fadeDistance': fadeDistance,
    'forceFadeOut': forceFadeOut,
  };

  factory FadeSettings.fromDynamic(Object? value) {
    final map = asBrushMap(value);
    return FadeSettings(
      start: readDouble(map, 'start', 1.0),
      end: readDouble(map, 'end', 1.0),
      fadeDistance: readDouble(map, 'fadeDistance', 3.0),
      forceFadeOut: readBool(map, 'forceFadeOut', false),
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
    'horizontalEnabled': horizontalEnabled,
    'verticalEnabled': verticalEnabled,
    'sensor': sensor.toMap(),
  };

  factory MirrorSettings.fromDynamic(Object? value) {
    final map = asBrushMap(value);
    return MirrorSettings(
      horizontalEnabled: readBool(map, 'horizontalEnabled', false),
      verticalEnabled: readBool(map, 'verticalEnabled', false),
      sensor: readParameter(map, 'sensor', fallbackValue: 1.0),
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
    'axisX': axisX,
    'axisY': axisY,
    'amount': amount.toMap(),
  };

  factory ScatterSettings.fromDynamic(Object? value) {
    final map = asBrushMap(value);
    return ScatterSettings(
      axisX: readBool(map, 'axisX', true),
      axisY: readBool(map, 'axisY', true),
      amount: readParameter(map, 'amount', fallbackValue: 0.0),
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
    'hue': hue.toMap(),
    'saturation': saturation.toMap(),
    'value': value.toMap(),
    'pressureHue': pressureHue,
    'pressureSaturation': pressureSaturation,
    'pressureValue': pressureValue,
  };

  factory ColorDynamics.fromDynamic(Object? value) {
    final map = asBrushMap(value);
    return ColorDynamics(
      hue: readParameter(map, 'hue', fallbackValue: 0.0),
      saturation: readParameter(map, 'saturation', fallbackValue: 0.0),
      value: readParameter(map, 'value', fallbackValue: 0.0),
      pressureHue: readBool(map, 'pressureHue', false),
      pressureSaturation: readBool(map, 'pressureSaturation', false),
      pressureValue: readBool(map, 'pressureValue', false),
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
    'darken': darken.toMap(),
    'mix': mix.toMap(),
    'pressureDarken': pressureDarken,
    'pressureMix': pressureMix,
  };

  factory ColorMixSettings.fromDynamic(Object? value) {
    final map = asBrushMap(value);
    return ColorMixSettings(
      darken: readParameter(map, 'darken', fallbackValue: 0.0),
      mix: readParameter(map, 'mix', fallbackValue: 0.0),
      pressureDarken: readBool(map, 'pressureDarken', false),
      pressureMix: readBool(map, 'pressureMix', false),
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
    'enabled': enabled,
    'rate': rate,
    'ignoreSpacing': ignoreSpacing,
  };

  factory AirbrushSettings.fromDynamic(Object? value) {
    final map = asBrushMap(value);
    return AirbrushSettings(
      enabled: readBool(map, 'enabled', false),
      rate: readDouble(map, 'rate', 20.0),
      ignoreSpacing: readBool(map, 'ignoreSpacing', false),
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
    'maxPressureDelta': maxPressureDelta,
    'autoSmoothing': autoSmoothing,
    'antiAliasing': antiAliasing,
    'useWeightedSmoothing': useWeightedSmoothing,
  };

  factory PrecisionSettings.fromDynamic(Object? value) {
    final map = asBrushMap(value);
    return PrecisionSettings(
      maxPressureDelta: readDouble(map, 'maxPressureDelta', 1.0),
      autoSmoothing: readBool(map, 'autoSmoothing', false),
      antiAliasing: readDouble(map, 'antiAliasing', 0.5),
      useWeightedSmoothing: readBool(map, 'useWeightedSmoothing', false),
    );
  }
}
