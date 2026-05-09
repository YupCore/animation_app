class BrushColor {
  const BrushColor({
    required this.r,
    required this.g,
    required this.b,
    this.a = 1.0,
  });

  final double r;
  final double g;
  final double b;
  final double a;

  BrushColor copyWith({double? r, double? g, double? b, double? a}) {
    return BrushColor(
      r: r ?? this.r,
      g: g ?? this.g,
      b: b ?? this.b,
      a: a ?? this.a,
    );
  }

  List<double> toList() => [r, g, b, a];

  factory BrushColor.fromDynamic(Object? value) {
    if (value is List && value.length >= 3) {
      return BrushColor(
        r: (value[0] as num).toDouble(),
        g: (value[1] as num).toDouble(),
        b: (value[2] as num).toDouble(),
        a: value.length >= 4 ? (value[3] as num).toDouble() : 1.0,
      );
    }

    final map = value is Map ? value.cast<Object?, Object?>() : const {};
    return BrushColor(
      r: (map['r'] as num?)?.toDouble() ?? 0.0,
      g: (map['g'] as num?)?.toDouble() ?? 0.0,
      b: (map['b'] as num?)?.toDouble() ?? 0.0,
      a: (map['a'] as num?)?.toDouble() ?? 1.0,
    );
  }
}

enum BrushType {
  standard(0),
  texture(1);

  const BrushType(this.value);
  final int value;

  static BrushType fromInt(int value) {
    return BrushType.values.firstWhere(
      (it) => it.value == value,
      orElse: () => BrushType.standard,
    );
  }
}

enum BrushBlendMode {
  normal(0),
  dissolve(1),
  darken(2),
  multiply(3),
  colorBurn(4),
  linearBurn(5),
  darkerColor(6),
  lighten(7),
  screen(8),
  colorDodge(9),
  linearDodge(10),
  lighterColor(11),
  overlay(12),
  softLight(13),
  hardLight(14),
  vividLight(15),
  linearLight(16),
  pinLight(17),
  hardMix(18),
  difference(19),
  exclusion(20),
  subtract(21),
  divide(22),
  hue(23),
  saturation(24),
  color(25),
  luminosity(26);

  const BrushBlendMode(this.value);
  final int value;

  static BrushBlendMode fromInt(int value) {
    return BrushBlendMode.values.firstWhere(
      (it) => it.value == value,
      orElse: () => BrushBlendMode.normal,
    );
  }
}

enum InputSource {
  constant(0),
  pressure(1),
  speed(2),
  tilt(3),
  random(4);

  const InputSource(this.value);
  final int value;

  static InputSource fromInt(int value) {
    return InputSource.values.firstWhere(
      (it) => it.value == value,
      orElse: () => InputSource.constant,
    );
  }
}

enum RotationMode {
  fixed(0),
  random(1),
  strokeDirection(2);

  const RotationMode(this.value);
  final int value;

  static RotationMode fromInt(int value) {
    return RotationMode.values.firstWhere(
      (it) => it.value == value,
      orElse: () => RotationMode.fixed,
    );
  }
}

enum LayerSelectionMode {
  random(0),
  incremental(1),
  pressure(2),
  velocity(3),
  angular(4);

  const LayerSelectionMode(this.value);
  final int value;

  static LayerSelectionMode fromInt(int value) {
    return LayerSelectionMode.values.firstWhere(
      (it) => it.value == value,
      orElse: () => LayerSelectionMode.random,
    );
  }
}

enum AccumulationMode {
  normal(0),
  smoothAdditive(1);

  const AccumulationMode(this.value);
  final int value;

  static AccumulationMode fromInt(int value) {
    return AccumulationMode.values.firstWhere(
      (it) => it.value == value,
      orElse: () => AccumulationMode.normal,
    );
  }
}

enum MaskCompositeOp {
  multiply(0),
  subtract(1),
  intersect(2);

  const MaskCompositeOp(this.value);
  final int value;

  static MaskCompositeOp fromInt(int value) {
    return MaskCompositeOp.values.firstWhere(
      (it) => it.value == value,
      orElse: () => MaskCompositeOp.multiply,
    );
  }
}

class CurvePoint {
  const CurvePoint({required this.x, required this.y});

  final double x;
  final double y;

  List<double> toList() => [x, y];

  factory CurvePoint.fromDynamic(Object? value) {
    if (value is List && value.length >= 2) {
      return CurvePoint(
        x: (value[0] as num).toDouble(),
        y: (value[1] as num).toDouble(),
      );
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
        ? curveValue.map(CurvePoint.fromDynamic).toList()
        : const <CurvePoint>[];

    return ParameterSettings(
      baseValue: (map['baseValue'] as num?)?.toDouble() ?? fallbackValue,
      source: InputSource.fromInt((map['source'] as int?) ?? 0),
      minFactor: (map['minFactor'] as num?)?.toDouble() ?? 0.0,
      curve: curve,
    );
  }
}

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
    final map = value is Map ? value.cast<Object?, Object?>() : const {};
    return FadeSettings(
      start: (map['start'] as num?)?.toDouble() ?? 1.0,
      end: (map['end'] as num?)?.toDouble() ?? 1.0,
      fadeDistance: (map['fadeDistance'] as num?)?.toDouble() ?? 3.0,
      forceFadeOut: (map['forceFadeOut'] as bool?) ?? false,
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
    final map = value is Map ? value.cast<Object?, Object?>() : const {};
    return MirrorSettings(
      horizontalEnabled: (map['horizontalEnabled'] as bool?) ?? false,
      verticalEnabled: (map['verticalEnabled'] as bool?) ?? false,
      sensor: ParameterSettings.fromDynamic(map['sensor'], fallbackValue: 1.0),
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
    final map = value is Map ? value.cast<Object?, Object?>() : const {};
    return ScatterSettings(
      axisX: (map['axisX'] as bool?) ?? true,
      axisY: (map['axisY'] as bool?) ?? true,
      amount: ParameterSettings.fromDynamic(map['amount'], fallbackValue: 0.0),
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
    final map = value is Map ? value.cast<Object?, Object?>() : const {};
    return ColorDynamics(
      hue: ParameterSettings.fromDynamic(map['hue'], fallbackValue: 0.0),
      saturation: ParameterSettings.fromDynamic(
        map['saturation'],
        fallbackValue: 0.0,
      ),
      value: ParameterSettings.fromDynamic(map['value'], fallbackValue: 0.0),
      pressureHue: (map['pressureHue'] as bool?) ?? false,
      pressureSaturation: (map['pressureSaturation'] as bool?) ?? false,
      pressureValue: (map['pressureValue'] as bool?) ?? false,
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
    final map = value is Map ? value.cast<Object?, Object?>() : const {};
    return ColorMixSettings(
      darken: ParameterSettings.fromDynamic(map['darken'], fallbackValue: 0.0),
      mix: ParameterSettings.fromDynamic(map['mix'], fallbackValue: 0.0),
      pressureDarken: (map['pressureDarken'] as bool?) ?? false,
      pressureMix: (map['pressureMix'] as bool?) ?? false,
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
    final map = value is Map ? value.cast<Object?, Object?>() : const {};
    return AirbrushSettings(
      enabled: (map['enabled'] as bool?) ?? false,
      rate: (map['rate'] as num?)?.toDouble() ?? 20.0,
      ignoreSpacing: (map['ignoreSpacing'] as bool?) ?? false,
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
    final map = value is Map ? value.cast<Object?, Object?>() : const {};
    return PrecisionSettings(
      maxPressureDelta: (map['maxPressureDelta'] as num?)?.toDouble() ?? 1.0,
      autoSmoothing: (map['autoSmoothing'] as bool?) ?? false,
      antiAliasing: (map['antiAliasing'] as num?)?.toDouble() ?? 0.5,
      useWeightedSmoothing: (map['useWeightedSmoothing'] as bool?) ?? false,
    );
  }
}

class MaskingBrushSettings {
  const MaskingBrushSettings({
    this.enabled = false,
    this.compositeOp = MaskCompositeOp.multiply,
    this.masterSizeCoeff = 1.0,
    this.useMasterSize = true,
    this.maskLayerSelection = LayerSelectionMode.random,
    this.maskSize = const ParameterSettings(baseValue: 1.0),
    this.maskOpacity = const ParameterSettings(baseValue: 1.0),
    this.maskFlow = const ParameterSettings(baseValue: 1.0),
    this.maskRotation = const ParameterSettings(baseValue: 0.0),
    this.maskScatter = const ParameterSettings(baseValue: 0.0),
    this.maskRatio = const ParameterSettings(baseValue: 1.0),
    this.maskAngle = 0.0,
    this.maskSpacing = 0.25,
    this.pressureSize = false,
    this.pressureRotation = false,
    this.pressureScatter = false,
    this.pressureRatio = false,
    this.pressureMirror = false,
    this.maskMirror = const MirrorSettings(),
  });

  final bool enabled;
  final MaskCompositeOp compositeOp;
  final double masterSizeCoeff;
  final bool useMasterSize;
  final LayerSelectionMode maskLayerSelection;
  final ParameterSettings maskSize;
  final ParameterSettings maskOpacity;
  final ParameterSettings maskFlow;
  final ParameterSettings maskRotation;
  final ParameterSettings maskScatter;
  final ParameterSettings maskRatio;
  final double maskAngle;
  final double maskSpacing;
  final bool pressureSize;
  final bool pressureRotation;
  final bool pressureScatter;
  final bool pressureRatio;
  final bool pressureMirror;
  final MirrorSettings maskMirror;

  MaskingBrushSettings copyWith({
    bool? enabled,
    MaskCompositeOp? compositeOp,
    double? masterSizeCoeff,
    bool? useMasterSize,
    LayerSelectionMode? maskLayerSelection,
    ParameterSettings? maskSize,
    ParameterSettings? maskOpacity,
    ParameterSettings? maskFlow,
    ParameterSettings? maskRotation,
    ParameterSettings? maskScatter,
    ParameterSettings? maskRatio,
    double? maskAngle,
    double? maskSpacing,
    bool? pressureSize,
    bool? pressureRotation,
    bool? pressureScatter,
    bool? pressureRatio,
    bool? pressureMirror,
    MirrorSettings? maskMirror,
  }) {
    return MaskingBrushSettings(
      enabled: enabled ?? this.enabled,
      compositeOp: compositeOp ?? this.compositeOp,
      masterSizeCoeff: masterSizeCoeff ?? this.masterSizeCoeff,
      useMasterSize: useMasterSize ?? this.useMasterSize,
      maskLayerSelection: maskLayerSelection ?? this.maskLayerSelection,
      maskSize: maskSize ?? this.maskSize,
      maskOpacity: maskOpacity ?? this.maskOpacity,
      maskFlow: maskFlow ?? this.maskFlow,
      maskRotation: maskRotation ?? this.maskRotation,
      maskScatter: maskScatter ?? this.maskScatter,
      maskRatio: maskRatio ?? this.maskRatio,
      maskAngle: maskAngle ?? this.maskAngle,
      maskSpacing: maskSpacing ?? this.maskSpacing,
      pressureSize: pressureSize ?? this.pressureSize,
      pressureRotation: pressureRotation ?? this.pressureRotation,
      pressureScatter: pressureScatter ?? this.pressureScatter,
      pressureRatio: pressureRatio ?? this.pressureRatio,
      pressureMirror: pressureMirror ?? this.pressureMirror,
      maskMirror: maskMirror ?? this.maskMirror,
    );
  }

  Map<String, Object> toMap() => {
    'enabled': enabled,
    'compositeOp': compositeOp.value,
    'masterSizeCoeff': masterSizeCoeff,
    'useMasterSize': useMasterSize,
    'maskLayerSelection': maskLayerSelection.value,
    'maskSize': maskSize.toMap(),
    'maskOpacity': maskOpacity.toMap(),
    'maskFlow': maskFlow.toMap(),
    'maskRotation': maskRotation.toMap(),
    'maskScatter': maskScatter.toMap(),
    'maskRatio': maskRatio.toMap(),
    'maskAngle': maskAngle,
    'maskSpacing': maskSpacing,
    'pressureSize': pressureSize,
    'pressureRotation': pressureRotation,
    'pressureScatter': pressureScatter,
    'pressureRatio': pressureRatio,
    'pressureMirror': pressureMirror,
    'maskMirror': maskMirror.toMap(),
  };

  factory MaskingBrushSettings.fromDynamic(Object? value) {
    final map = value is Map ? value.cast<Object?, Object?>() : const {};
    return MaskingBrushSettings(
      enabled: (map['enabled'] as bool?) ?? false,
      compositeOp: MaskCompositeOp.fromInt((map['compositeOp'] as int?) ?? 0),
      masterSizeCoeff: (map['masterSizeCoeff'] as num?)?.toDouble() ?? 1.0,
      useMasterSize: (map['useMasterSize'] as bool?) ?? true,
      maskLayerSelection: LayerSelectionMode.fromInt(
        (map['maskLayerSelection'] as int?) ?? 0,
      ),
      maskSize: ParameterSettings.fromDynamic(
        map['maskSize'],
        fallbackValue: 1.0,
      ),
      maskOpacity: ParameterSettings.fromDynamic(
        map['maskOpacity'],
        fallbackValue: 1.0,
      ),
      maskFlow: ParameterSettings.fromDynamic(
        map['maskFlow'],
        fallbackValue: 1.0,
      ),
      maskRotation: ParameterSettings.fromDynamic(
        map['maskRotation'],
        fallbackValue: 0.0,
      ),
      maskScatter: ParameterSettings.fromDynamic(
        map['maskScatter'],
        fallbackValue: 0.0,
      ),
      maskRatio: ParameterSettings.fromDynamic(
        map['maskRatio'],
        fallbackValue: 1.0,
      ),
      maskAngle: (map['maskAngle'] as num?)?.toDouble() ?? 0.0,
      maskSpacing: (map['maskSpacing'] as num?)?.toDouble() ?? 0.25,
      pressureSize: (map['pressureSize'] as bool?) ?? false,
      pressureRotation: (map['pressureRotation'] as bool?) ?? false,
      pressureScatter: (map['pressureScatter'] as bool?) ?? false,
      pressureRatio: (map['pressureRatio'] as bool?) ?? false,
      pressureMirror: (map['pressureMirror'] as bool?) ?? false,
      maskMirror: MirrorSettings.fromDynamic(map['maskMirror']),
    );
  }
}

class BrushSettings {
  const BrushSettings({
    this.name = 'Default Brush',
    this.blendMode = BrushBlendMode.normal,
    this.type = BrushType.standard,
    this.textureScale = 1.0,
    this.brushTipUri = '',
    this.maskUri = '',
    this.size = const ParameterSettings(
      baseValue: 20.0,
      source: InputSource.pressure,
    ),
    this.opacity = const ParameterSettings(baseValue: 1.0),
    this.flow = const ParameterSettings(baseValue: 1.0),
    this.hardness = const ParameterSettings(baseValue: 1.0),
    this.sharpness = const ParameterSettings(baseValue: 8.0),
    this.spacing = const ParameterSettings(baseValue: 0.1),
    this.ratio = const ParameterSettings(baseValue: 1.0),
    this.softness = const ParameterSettings(baseValue: 0.0),
    this.sharpnessThreshold = 0.0,
    this.angle = 0.0,
    this.rotationMode = RotationMode.fixed,
    this.rotationAmount = const ParameterSettings(baseValue: 1.0),
    this.scatter = const ScatterSettings(),
    this.mirror = const MirrorSettings(),
    this.accumulationMode = AccumulationMode.normal,
    this.maskingBrush = const MaskingBrushSettings(),
    this.colorDynamics = const ColorDynamics(),
    this.colorMix = const ColorMixSettings(),
    this.airbrush = const AirbrushSettings(),
    this.precision = const PrecisionSettings(),
    this.color = const BrushColor(r: 0.0, g: 0.0, b: 0.0, a: 1.0),
    this.smoothing = 0.0,
    this.sizeFade = const FadeSettings(),
    this.opacityFade = const FadeSettings(),
  });

  final String name;
  final BrushBlendMode blendMode;
  final BrushType type;
  final double textureScale;
  final String brushTipUri;
  final String maskUri;
  final ParameterSettings size;
  final ParameterSettings opacity;
  final ParameterSettings flow;
  final ParameterSettings hardness;
  final ParameterSettings sharpness;
  final ParameterSettings spacing;
  final ParameterSettings ratio;
  final ParameterSettings softness;
  final double sharpnessThreshold;
  final double angle;
  final RotationMode rotationMode;
  final ParameterSettings rotationAmount;
  final ScatterSettings scatter;
  final MirrorSettings mirror;
  final AccumulationMode accumulationMode;
  final MaskingBrushSettings maskingBrush;
  final ColorDynamics colorDynamics;
  final ColorMixSettings colorMix;
  final AirbrushSettings airbrush;
  final PrecisionSettings precision;
  final BrushColor color;
  final double smoothing;
  final FadeSettings sizeFade;
  final FadeSettings opacityFade;

  BrushSettings copyWith({
    String? name,
    BrushBlendMode? blendMode,
    BrushType? type,
    double? textureScale,
    String? brushTipUri,
    String? maskUri,
    ParameterSettings? size,
    ParameterSettings? opacity,
    ParameterSettings? flow,
    ParameterSettings? hardness,
    ParameterSettings? sharpness,
    ParameterSettings? spacing,
    ParameterSettings? ratio,
    ParameterSettings? softness,
    double? sharpnessThreshold,
    double? angle,
    RotationMode? rotationMode,
    ParameterSettings? rotationAmount,
    ScatterSettings? scatter,
    MirrorSettings? mirror,
    AccumulationMode? accumulationMode,
    MaskingBrushSettings? maskingBrush,
    ColorDynamics? colorDynamics,
    ColorMixSettings? colorMix,
    AirbrushSettings? airbrush,
    PrecisionSettings? precision,
    BrushColor? color,
    double? smoothing,
    FadeSettings? sizeFade,
    FadeSettings? opacityFade,
  }) {
    return BrushSettings(
      name: name ?? this.name,
      blendMode: blendMode ?? this.blendMode,
      type: type ?? this.type,
      textureScale: textureScale ?? this.textureScale,
      brushTipUri: brushTipUri ?? this.brushTipUri,
      maskUri: maskUri ?? this.maskUri,
      size: size ?? this.size,
      opacity: opacity ?? this.opacity,
      flow: flow ?? this.flow,
      hardness: hardness ?? this.hardness,
      sharpness: sharpness ?? this.sharpness,
      spacing: spacing ?? this.spacing,
      ratio: ratio ?? this.ratio,
      softness: softness ?? this.softness,
      sharpnessThreshold: sharpnessThreshold ?? this.sharpnessThreshold,
      angle: angle ?? this.angle,
      rotationMode: rotationMode ?? this.rotationMode,
      rotationAmount: rotationAmount ?? this.rotationAmount,
      scatter: scatter ?? this.scatter,
      mirror: mirror ?? this.mirror,
      accumulationMode: accumulationMode ?? this.accumulationMode,
      maskingBrush: maskingBrush ?? this.maskingBrush,
      colorDynamics: colorDynamics ?? this.colorDynamics,
      colorMix: colorMix ?? this.colorMix,
      airbrush: airbrush ?? this.airbrush,
      precision: precision ?? this.precision,
      color: color ?? this.color,
      smoothing: smoothing ?? this.smoothing,
      sizeFade: sizeFade ?? this.sizeFade,
      opacityFade: opacityFade ?? this.opacityFade,
    );
  }

  Map<String, Object> toMap() => {
    'name': name,
    'blend_mode': blendMode.value,
    'type': type.value,
    'textureScale': textureScale,
    'brushTipURI': brushTipUri,
    'maskURI': maskUri,
    'size': size.toMap(),
    'opacity': opacity.toMap(),
    'flow': flow.toMap(),
    'hardness': hardness.toMap(),
    'sharpness': sharpness.toMap(),
    'spacing': spacing.toMap(),
    'ratio': ratio.toMap(),
    'softness': softness.toMap(),
    'sharpnessThreshold': sharpnessThreshold,
    'angle': angle,
    'rotation_mode': rotationMode.value,
    'rotationAmount': rotationAmount.toMap(),
    'scatter': scatter.toMap(),
    'mirror': mirror.toMap(),
    'accumulation_mode': accumulationMode.value,
    'maskingBrush': maskingBrush.toMap(),
    'colorDynamics': colorDynamics.toMap(),
    'colorMix': colorMix.toMap(),
    'airbrush': airbrush.toMap(),
    'precision': precision.toMap(),
    'color': color.toList(),
    'smoothing': smoothing,
    'size_fade': sizeFade.toMap(),
    'opacity_fade': opacityFade.toMap(),
  };

  factory BrushSettings.fromMap(Map<String, dynamic> map) => BrushSettings(
    name: map['name'] as String? ?? 'Default Brush',
    blendMode: BrushBlendMode.fromInt((map['blend_mode'] as int?) ?? 0),
    type: BrushType.fromInt((map['type'] as int?) ?? 0),
    textureScale: (map['textureScale'] as num?)?.toDouble() ?? 1.0,
    brushTipUri: map['brushTipURI'] as String? ?? '',
    maskUri: map['maskURI'] as String? ?? '',
    size: ParameterSettings.fromDynamic(map['size'], fallbackValue: 20.0),
    opacity: ParameterSettings.fromDynamic(map['opacity'], fallbackValue: 1.0),
    flow: ParameterSettings.fromDynamic(map['flow'], fallbackValue: 1.0),
    hardness: ParameterSettings.fromDynamic(
      map['hardness'],
      fallbackValue: 1.0,
    ),
    sharpness: ParameterSettings.fromDynamic(
      map['sharpness'],
      fallbackValue: 8.0,
    ),
    spacing: ParameterSettings.fromDynamic(map['spacing'], fallbackValue: 0.1),
    ratio: ParameterSettings.fromDynamic(map['ratio'], fallbackValue: 1.0),
    softness: ParameterSettings.fromDynamic(
      map['softness'],
      fallbackValue: 0.0,
    ),
    sharpnessThreshold: (map['sharpnessThreshold'] as num?)?.toDouble() ?? 0.0,
    angle: (map['angle'] as num?)?.toDouble() ?? 0.0,
    rotationMode: RotationMode.fromInt((map['rotation_mode'] as int?) ?? 0),
    rotationAmount: ParameterSettings.fromDynamic(
      map['rotationAmount'],
      fallbackValue: 1.0,
    ),
    scatter: ScatterSettings.fromDynamic(map['scatter']),
    mirror: MirrorSettings.fromDynamic(map['mirror']),
    accumulationMode: AccumulationMode.fromInt(
      (map['accumulation_mode'] as int?) ?? 0,
    ),
    maskingBrush: MaskingBrushSettings.fromDynamic(map['maskingBrush']),
    colorDynamics: ColorDynamics.fromDynamic(map['colorDynamics']),
    colorMix: ColorMixSettings.fromDynamic(map['colorMix']),
    airbrush: AirbrushSettings.fromDynamic(map['airbrush']),
    precision: PrecisionSettings.fromDynamic(map['precision']),
    color: BrushColor.fromDynamic(map['color']),
    smoothing: (map['smoothing'] as num?)?.toDouble() ?? 0.0,
    sizeFade: FadeSettings.fromDynamic(map['size_fade']),
    opacityFade: FadeSettings.fromDynamic(map['opacity_fade']),
  );

  factory BrushSettings.defaults() => const BrushSettings();
}
