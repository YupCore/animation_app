import 'brush_color.dart';
import 'brush_dynamics.dart';
import 'brush_enums.dart';
import 'brush_masking.dart';
import 'brush_parameter.dart';
import 'brush_settings_codec.dart';
import '../binary/binary_reader.dart';
import '../binary/binary_writer.dart';

class BrushSettings {
  const BrushSettings({
    this.name = 'Default Brush',
    this.blendMode = BrushBlendMode.normal,
    this.type = BrushType.standard,
    this.textureScale = 1.0,
    this.brushTipUri = '',
    this.maskUri = '',
    this.tipColorMode = BrushTipColorMode.brushColor,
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
    this.dabShape = DabShape.ellipse,
    this.hfade = 1.0,
    this.vfade = 1.0,
    this.density = 1.0,
    this.randomness = 0.0,
    this.superellipsePower = 2.0,
    this.spikeCount = 5.0,
    this.spikeDepth = 0.5,
    this.dabsPerBasicRadius = 0.0,
    this.dabsPerActualRadius = 0.0,
    this.dabsPerSecond = 0.0,
    this.rotationSmoothingSeconds = 0.0,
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
    this.smudge = const SmudgeSettings(),
    this.blur = const BlurSettings(),
    this.liquify = const LiquifySettings(),
    this.airbrush = const AirbrushSettings(),
    this.precision = const PrecisionSettings(),
    this.color = const BrushColor(r: 0.0, g: 0.0, b: 0.0, a: 1.0),
    this.smoothing = 0.0,
    this.sizeFade = const FadeSettings(),
    this.opacityFade = const FadeSettings(),
    this.fill = const FillSettings(),
  });

  final String name;
  final BrushBlendMode blendMode;
  final BrushType type;
  final double textureScale;
  final String brushTipUri;
  final String maskUri;
  final BrushTipColorMode tipColorMode;
  final ParameterSettings size;
  final ParameterSettings opacity;
  final ParameterSettings flow;
  final ParameterSettings hardness;
  final ParameterSettings sharpness;
  final ParameterSettings spacing;
  final ParameterSettings ratio;
  final ParameterSettings softness;
  final DabShape dabShape;
  final double hfade;
  final double vfade;
  final double density;
  final double randomness;
  final double superellipsePower;
  final double spikeCount;
  final double spikeDepth;
  final double dabsPerBasicRadius;
  final double dabsPerActualRadius;
  final double dabsPerSecond;
  final double rotationSmoothingSeconds;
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
  final SmudgeSettings smudge;
  final BlurSettings blur;
  final LiquifySettings liquify;
  final AirbrushSettings airbrush;
  final PrecisionSettings precision;
  final BrushColor color;
  final double smoothing;
  final FadeSettings sizeFade;
  final FadeSettings opacityFade;
  final FillSettings fill;

  BrushSettings copyWith({
    String? name,
    BrushBlendMode? blendMode,
    BrushType? type,
    double? textureScale,
    String? brushTipUri,
    String? maskUri,
    BrushTipColorMode? tipColorMode,
    ParameterSettings? size,
    ParameterSettings? opacity,
    ParameterSettings? flow,
    ParameterSettings? hardness,
    ParameterSettings? sharpness,
    ParameterSettings? spacing,
    ParameterSettings? ratio,
    ParameterSettings? softness,
    DabShape? dabShape,
    double? hfade,
    double? vfade,
    double? density,
    double? randomness,
    double? superellipsePower,
    double? spikeCount,
    double? spikeDepth,
    double? dabsPerBasicRadius,
    double? dabsPerActualRadius,
    double? dabsPerSecond,
    double? rotationSmoothingSeconds,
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
    SmudgeSettings? smudge,
    BlurSettings? blur,
    LiquifySettings? liquify,
    AirbrushSettings? airbrush,
    PrecisionSettings? precision,
    BrushColor? color,
    double? smoothing,
    FadeSettings? sizeFade,
    FadeSettings? opacityFade,
    FillSettings? fill,
  }) {
    return BrushSettings(
      name: name ?? this.name,
      blendMode: blendMode ?? this.blendMode,
      type: type ?? this.type,
      textureScale: textureScale ?? this.textureScale,
      brushTipUri: brushTipUri ?? this.brushTipUri,
      maskUri: maskUri ?? this.maskUri,
      tipColorMode: tipColorMode ?? this.tipColorMode,
      size: size ?? this.size,
      opacity: opacity ?? this.opacity,
      flow: flow ?? this.flow,
      hardness: hardness ?? this.hardness,
      sharpness: sharpness ?? this.sharpness,
      spacing: spacing ?? this.spacing,
      ratio: ratio ?? this.ratio,
      softness: softness ?? this.softness,
      dabShape: dabShape ?? this.dabShape,
      hfade: hfade ?? this.hfade,
      vfade: vfade ?? this.vfade,
      density: density ?? this.density,
      randomness: randomness ?? this.randomness,
      superellipsePower: superellipsePower ?? this.superellipsePower,
      spikeCount: spikeCount ?? this.spikeCount,
      spikeDepth: spikeDepth ?? this.spikeDepth,
      dabsPerBasicRadius: dabsPerBasicRadius ?? this.dabsPerBasicRadius,
      dabsPerActualRadius: dabsPerActualRadius ?? this.dabsPerActualRadius,
      dabsPerSecond: dabsPerSecond ?? this.dabsPerSecond,
      rotationSmoothingSeconds:
          rotationSmoothingSeconds ?? this.rotationSmoothingSeconds,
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
      smudge: smudge ?? this.smudge,
      blur: blur ?? this.blur,
      liquify: liquify ?? this.liquify,
      airbrush: airbrush ?? this.airbrush,
      precision: precision ?? this.precision,
      color: color ?? this.color,
      smoothing: smoothing ?? this.smoothing,
      sizeFade: sizeFade ?? this.sizeFade,
      opacityFade: opacityFade ?? this.opacityFade,
      fill: fill ?? this.fill,
    );
  }

  Map<String, Object> toMap() => {
    BrushSettingsBridgeKeys.name: name,
    BrushSettingsBridgeKeys.blendMode: blendMode.value,
    BrushSettingsBridgeKeys.type: type.value,
    BrushSettingsBridgeKeys.textureScale: textureScale,
    BrushSettingsBridgeKeys.brushTipUri: brushTipUri,
    BrushSettingsBridgeKeys.maskUri: maskUri,
    BrushSettingsBridgeKeys.tipColorMode: tipColorMode.value,
    BrushSettingsBridgeKeys.size: size.toMap(),
    BrushSettingsBridgeKeys.opacity: opacity.toMap(),
    BrushSettingsBridgeKeys.flow: flow.toMap(),
    BrushSettingsBridgeKeys.hardness: hardness.toMap(),
    BrushSettingsBridgeKeys.sharpness: sharpness.toMap(),
    BrushSettingsBridgeKeys.spacing: spacing.toMap(),
    BrushSettingsBridgeKeys.ratio: ratio.toMap(),
    BrushSettingsBridgeKeys.softness: softness.toMap(),
    BrushSettingsBridgeKeys.dabShape: dabShape.value,
    BrushSettingsBridgeKeys.hfade: hfade,
    BrushSettingsBridgeKeys.vfade: vfade,
    BrushSettingsBridgeKeys.density: density,
    BrushSettingsBridgeKeys.randomness: randomness,
    BrushSettingsBridgeKeys.superellipsePower: superellipsePower,
    BrushSettingsBridgeKeys.spikeCount: spikeCount,
    BrushSettingsBridgeKeys.spikeDepth: spikeDepth,
    BrushSettingsBridgeKeys.dabsPerBasicRadius: dabsPerBasicRadius,
    BrushSettingsBridgeKeys.dabsPerActualRadius: dabsPerActualRadius,
    BrushSettingsBridgeKeys.dabsPerSecond: dabsPerSecond,
    BrushSettingsBridgeKeys.rotationSmoothingSeconds: rotationSmoothingSeconds,
    BrushSettingsBridgeKeys.sharpnessThreshold: sharpnessThreshold,
    BrushSettingsBridgeKeys.angle: angle,
    BrushSettingsBridgeKeys.rotationMode: rotationMode.value,
    BrushSettingsBridgeKeys.rotationAmount: rotationAmount.toMap(),
    BrushSettingsBridgeKeys.scatter: scatter.toMap(),
    BrushSettingsBridgeKeys.mirror: mirror.toMap(),
    BrushSettingsBridgeKeys.accumulationMode: accumulationMode.value,
    BrushSettingsBridgeKeys.maskingBrush: maskingBrush.toMap(),
    BrushSettingsBridgeKeys.colorDynamics: colorDynamics.toMap(),
    BrushSettingsBridgeKeys.colorMix: colorMix.toMap(),
    BrushSettingsBridgeKeys.smudge: smudge.toMap(),
    BrushSettingsBridgeKeys.blur: blur.toMap(),
    BrushSettingsBridgeKeys.liquify: liquify.toMap(),
    BrushSettingsBridgeKeys.airbrush: airbrush.toMap(),
    BrushSettingsBridgeKeys.precision: precision.toMap(),
    BrushSettingsBridgeKeys.color: color.toList(),
    BrushSettingsBridgeKeys.smoothing: smoothing,
    BrushSettingsBridgeKeys.sizeFade: sizeFade.toMap(),
    BrushSettingsBridgeKeys.opacityFade: opacityFade.toMap(),
    BrushSettingsBridgeKeys.fill: fill.toMap(),
  };

  void writeTo(BinaryWriter writer) {
    writer.writeStringUtf8(name);
    writer.writeU32(blendMode.value);
    writer.writeU32(type.value);
    writer.writeF32(textureScale);
    writer.writeStringUtf8(brushTipUri);
    writer.writeStringUtf8(maskUri);
    writer.writeU32(tipColorMode.value);
    size.writeTo(writer);
    opacity.writeTo(writer);
    flow.writeTo(writer);
    hardness.writeTo(writer);
    sharpness.writeTo(writer);
    spacing.writeTo(writer);
    ratio.writeTo(writer);
    softness.writeTo(writer);
    writer.writeU32(dabShape.value);
    writer.writeF32(hfade);
    writer.writeF32(vfade);
    writer.writeF32(density);
    writer.writeF32(randomness);
    writer.writeF32(superellipsePower);
    writer.writeF32(spikeCount);
    writer.writeF32(spikeDepth);
    writer.writeF32(dabsPerBasicRadius);
    writer.writeF32(dabsPerActualRadius);
    writer.writeF32(dabsPerSecond);
    writer.writeF32(rotationSmoothingSeconds);
    writer.writeF32(sharpnessThreshold);
    writer.writeF32(angle);
    writer.writeU32(rotationMode.value);
    rotationAmount.writeTo(writer);
    scatter.writeTo(writer);
    mirror.writeTo(writer);
    writer.writeU32(accumulationMode.value);
    maskingBrush.writeTo(writer);
    colorDynamics.writeTo(writer);
    colorMix.writeTo(writer);
    smudge.writeTo(writer);
    blur.writeTo(writer);
    liquify.writeTo(writer);
    airbrush.writeTo(writer);
    precision.writeTo(writer);
    color.writeTo(writer);
    writer.writeF32(smoothing);
    sizeFade.writeTo(writer);
    opacityFade.writeTo(writer);
    fill.writeTo(writer);
  }

  factory BrushSettings.readFrom(BinaryReader reader) {
    final settings = BrushSettings(
      name: reader.readStringUtf8(),
      blendMode: _blendModeFromValue(reader.readU32()),
      type: _brushTypeFromValue(reader.readU32()),
      textureScale: reader.readF32(),
      brushTipUri: reader.readStringUtf8(),
      maskUri: reader.readStringUtf8(),
      tipColorMode: _tipColorModeFromValue(reader.readU32()),
      size: ParameterSettings.readFrom(reader),
      opacity: ParameterSettings.readFrom(reader),
      flow: ParameterSettings.readFrom(reader),
      hardness: ParameterSettings.readFrom(reader),
      sharpness: ParameterSettings.readFrom(reader),
      spacing: ParameterSettings.readFrom(reader),
      ratio: ParameterSettings.readFrom(reader),
      softness: ParameterSettings.readFrom(reader),
      dabShape: _dabShapeFromValue(reader.readU32()),
      hfade: reader.readF32(),
      vfade: reader.readF32(),
      density: reader.readF32(),
      randomness: reader.readF32(),
      superellipsePower: reader.readF32(),
      spikeCount: reader.readF32(),
      spikeDepth: reader.readF32(),
      dabsPerBasicRadius: reader.readF32(),
      dabsPerActualRadius: reader.readF32(),
      dabsPerSecond: reader.readF32(),
      rotationSmoothingSeconds: reader.readF32(),
      sharpnessThreshold: reader.readF32(),
      angle: reader.readF32(),
      rotationMode: _rotationModeFromValue(reader.readU32()),
      rotationAmount: ParameterSettings.readFrom(reader),
      scatter: ScatterSettings.readFrom(reader),
      mirror: MirrorSettings.readFrom(reader),
      accumulationMode: _accumulationModeFromValue(reader.readU32()),
      maskingBrush: MaskingBrushSettings.readFrom(reader),
      colorDynamics: ColorDynamics.readFrom(reader),
      colorMix: ColorMixSettings.readFrom(reader),
      smudge: SmudgeSettings.readFrom(reader),
      blur: BlurSettings.readFrom(reader),
      liquify: LiquifySettings.readFrom(reader),
      airbrush: AirbrushSettings.readFrom(reader),
      precision: PrecisionSettings.readFrom(reader),
      color: BrushColor.readFrom(reader),
      smoothing: reader.readF32(),
      sizeFade: FadeSettings.readFrom(reader),
      opacityFade: FadeSettings.readFrom(reader),
      fill: FillSettings.readFrom(reader),
    );
    return settings;
  }

  factory BrushSettings.fromMap(Map<String, dynamic> map) {
    final source = map.cast<Object?, Object?>();
    final fallback = BrushSettings.defaults();
    ParameterSettings readBrushParameter(
      Object key,
      ParameterSettings fallbackParameter,
    ) {
      return ParameterSettings.fromDynamic(
        source[key],
        fallbackValue: fallbackParameter.baseValue,
      );
    }

    return BrushSettings(
      name: readString(source, BrushSettingsBridgeKeys.name, fallback.name),
      blendMode: readEnumValue(
        BrushBlendMode.values,
        source[BrushSettingsBridgeKeys.blendMode],
        (value) => value.value,
        fallback.blendMode,
      ),
      type: readEnumValue(
        BrushType.values,
        source[BrushSettingsBridgeKeys.type],
        (value) => value.value,
        fallback.type,
      ),
      textureScale: readDouble(
        source,
        BrushSettingsBridgeKeys.textureScale,
        fallback.textureScale,
      ),
      brushTipUri: readString(
        source,
        BrushSettingsBridgeKeys.brushTipUri,
        fallback.brushTipUri,
      ),
      maskUri: readString(
        source,
        BrushSettingsBridgeKeys.maskUri,
        fallback.maskUri,
      ),
      tipColorMode: readEnumValue(
        BrushTipColorMode.values,
        source[BrushSettingsBridgeKeys.tipColorMode],
        (value) => value.value,
        fallback.tipColorMode,
      ),
      size: readBrushParameter(BrushSettingsBridgeKeys.size, fallback.size),
      opacity: readBrushParameter(
        BrushSettingsBridgeKeys.opacity,
        fallback.opacity,
      ),
      flow: readBrushParameter(BrushSettingsBridgeKeys.flow, fallback.flow),
      hardness: readBrushParameter(
        BrushSettingsBridgeKeys.hardness,
        fallback.hardness,
      ),
      sharpness: readBrushParameter(
        BrushSettingsBridgeKeys.sharpness,
        fallback.sharpness,
      ),
      spacing: readBrushParameter(
        BrushSettingsBridgeKeys.spacing,
        fallback.spacing,
      ),
      ratio: readBrushParameter(BrushSettingsBridgeKeys.ratio, fallback.ratio),
      softness: readBrushParameter(
        BrushSettingsBridgeKeys.softness,
        fallback.softness,
      ),
      dabShape: readEnumValue(
        DabShape.values,
        source[BrushSettingsBridgeKeys.dabShape],
        (value) => value.value,
        fallback.dabShape,
      ),
      hfade: readDouble(source, BrushSettingsBridgeKeys.hfade, fallback.hfade),
      vfade: readDouble(source, BrushSettingsBridgeKeys.vfade, fallback.vfade),
      density: readDouble(
        source,
        BrushSettingsBridgeKeys.density,
        fallback.density,
      ),
      randomness: readDouble(
        source,
        BrushSettingsBridgeKeys.randomness,
        fallback.randomness,
      ),
      superellipsePower: readDouble(
        source,
        BrushSettingsBridgeKeys.superellipsePower,
        fallback.superellipsePower,
      ),
      spikeCount: readDouble(
        source,
        BrushSettingsBridgeKeys.spikeCount,
        fallback.spikeCount,
      ),
      spikeDepth: readDouble(
        source,
        BrushSettingsBridgeKeys.spikeDepth,
        fallback.spikeDepth,
      ),
      dabsPerBasicRadius: readDouble(
        source,
        BrushSettingsBridgeKeys.dabsPerBasicRadius,
        fallback.dabsPerBasicRadius,
      ),
      dabsPerActualRadius: readDouble(
        source,
        BrushSettingsBridgeKeys.dabsPerActualRadius,
        fallback.dabsPerActualRadius,
      ),
      dabsPerSecond: readDouble(
        source,
        BrushSettingsBridgeKeys.dabsPerSecond,
        fallback.dabsPerSecond,
      ),
      rotationSmoothingSeconds: readDouble(
        source,
        BrushSettingsBridgeKeys.rotationSmoothingSeconds,
        fallback.rotationSmoothingSeconds,
      ),
      sharpnessThreshold: readDouble(
        source,
        BrushSettingsBridgeKeys.sharpnessThreshold,
        fallback.sharpnessThreshold,
      ),
      angle: readDouble(source, BrushSettingsBridgeKeys.angle, fallback.angle),
      rotationMode: readEnumValue(
        RotationMode.values,
        source[BrushSettingsBridgeKeys.rotationMode],
        (value) => value.value,
        fallback.rotationMode,
      ),
      rotationAmount: readBrushParameter(
        BrushSettingsBridgeKeys.rotationAmount,
        fallback.rotationAmount,
      ),
      scatter: ScatterSettings.fromDynamic(
        source[BrushSettingsBridgeKeys.scatter],
      ),
      mirror: MirrorSettings.fromDynamic(
        source[BrushSettingsBridgeKeys.mirror],
      ),
      accumulationMode: readEnumValue(
        AccumulationMode.values,
        source[BrushSettingsBridgeKeys.accumulationMode],
        (value) => value.value,
        AccumulationMode.normal,
      ),
      maskingBrush: MaskingBrushSettings.fromDynamic(
        source[BrushSettingsBridgeKeys.maskingBrush],
      ),
      colorDynamics: ColorDynamics.fromDynamic(
        source[BrushSettingsBridgeKeys.colorDynamics],
      ),
      colorMix: ColorMixSettings.fromDynamic(
        source[BrushSettingsBridgeKeys.colorMix],
      ),
      smudge: SmudgeSettings.fromDynamic(
        source[BrushSettingsBridgeKeys.smudge],
      ),
      blur: BlurSettings.fromDynamic(source[BrushSettingsBridgeKeys.blur]),
      liquify: LiquifySettings.fromDynamic(
        source[BrushSettingsBridgeKeys.liquify],
      ),
      airbrush: AirbrushSettings.fromDynamic(
        source[BrushSettingsBridgeKeys.airbrush],
      ),
      precision: PrecisionSettings.fromDynamic(
        source[BrushSettingsBridgeKeys.precision],
      ),
      color: BrushColor.fromDynamic(source[BrushSettingsBridgeKeys.color]),
      smoothing: readDouble(
        source,
        BrushSettingsBridgeKeys.smoothing,
        fallback.smoothing,
      ),
      sizeFade: FadeSettings.fromDynamic(
        source[BrushSettingsBridgeKeys.sizeFade],
      ),
      opacityFade: FadeSettings.fromDynamic(
        source[BrushSettingsBridgeKeys.opacityFade],
      ),
      fill: FillSettings.fromDynamic(source[BrushSettingsBridgeKeys.fill]),
    );
  }

  /// Codec/UI placeholder only. Product brush defaults come from the native
  /// brush state via `brushSettingsGet`.
  factory BrushSettings.defaults() => const BrushSettings();
}

BrushType _brushTypeFromValue(int value) {
  for (final type in BrushType.values) {
    if (type.value == value) {
      return type;
    }
  }
  return BrushType.standard;
}

BrushTipColorMode _tipColorModeFromValue(int value) {
  for (final mode in BrushTipColorMode.values) {
    if (mode.value == value) {
      return mode;
    }
  }
  return BrushTipColorMode.brushColor;
}

BrushBlendMode _blendModeFromValue(int value) {
  for (final mode in BrushBlendMode.values) {
    if (mode.value == value) {
      return mode;
    }
  }
  return BrushBlendMode.normal;
}

RotationMode _rotationModeFromValue(int value) {
  for (final mode in RotationMode.values) {
    if (mode.value == value) {
      return mode;
    }
  }
  return RotationMode.fixed;
}

AccumulationMode _accumulationModeFromValue(int value) {
  for (final mode in AccumulationMode.values) {
    if (mode.value == value) {
      return mode;
    }
  }
  return AccumulationMode.normal;
}

DabShape _dabShapeFromValue(int value) {
  for (final shape in DabShape.values) {
    if (shape.value == value) {
      return shape;
    }
  }
  return DabShape.ellipse;
}
