import 'dart:math' as math;

class NumericFieldSpec {
  const NumericFieldSpec({
    required this.min,
    required this.max,
    this.divisions,
    this.decimals = 3,
  });

  final double min;
  final double max;
  final int? divisions;
  final int decimals;
}

class BrushControlSpecs {
  BrushControlSpecs._();

  static const NumericFieldSpec minFactor = NumericFieldSpec(min: 0, max: 1);

  static const Map<String, NumericFieldSpec> numeric = {
    // General
    'textureScale': NumericFieldSpec(min: 0.1, max: 10, divisions: 99),
    'smoothing': NumericFieldSpec(min: 0, max: 1),

    // Tip & shape
    'size.baseValue': NumericFieldSpec(min: 1, max: 500, divisions: 499),
    'opacity.baseValue': NumericFieldSpec(min: 0, max: 1),
    'flow.baseValue': NumericFieldSpec(min: 0, max: 1),
    'hardness.baseValue': NumericFieldSpec(min: 0, max: 1),
    'sharpness.baseValue': NumericFieldSpec(min: 0, max: 32),
    'spacing.baseValue': NumericFieldSpec(min: 0.01, max: 5),
    'ratio.baseValue': NumericFieldSpec(min: 0.1, max: 5),
    'softness.baseValue': NumericFieldSpec(min: 0, max: 1),
    'hfade': NumericFieldSpec(min: 0, max: 1),
    'vfade': NumericFieldSpec(min: 0, max: 1),
    'density': NumericFieldSpec(min: 0, max: 1),
    'randomness': NumericFieldSpec(min: 0, max: 1),
    'superellipsePower': NumericFieldSpec(min: 0.2, max: 12),
    'spikeCount': NumericFieldSpec(min: 2, max: 32, decimals: 0),
    'spikeDepth': NumericFieldSpec(min: 0, max: 1),
    'dabsPerBasicRadius': NumericFieldSpec(min: 0, max: 20),
    'dabsPerActualRadius': NumericFieldSpec(min: 0, max: 20),
    'dabsPerSecond': NumericFieldSpec(min: 0, max: 240),
    'sharpnessThreshold': NumericFieldSpec(min: 0, max: 100),

    // Rotation/scatter/mirror
    'angle': NumericFieldSpec(min: -math.pi, max: math.pi),
    'rotationSmoothingSeconds': NumericFieldSpec(min: 0, max: 1.5),
    'rotationAmount.baseValue': NumericFieldSpec(min: 0, max: 4),
    'scatter.amount.baseValue': NumericFieldSpec(min: 0, max: 3),
    'mirror.sensor.baseValue': NumericFieldSpec(min: 0, max: 1),

    // Color
    'color.r': NumericFieldSpec(min: 0, max: 1),
    'color.g': NumericFieldSpec(min: 0, max: 1),
    'color.b': NumericFieldSpec(min: 0, max: 1),
    'color.a': NumericFieldSpec(min: 0, max: 1),
    'colorDynamics.hue.baseValue': NumericFieldSpec(min: -1, max: 1),
    'colorDynamics.saturation.baseValue': NumericFieldSpec(min: -1, max: 1),
    'colorDynamics.value.baseValue': NumericFieldSpec(min: -1, max: 1),
    'colorMix.darken.baseValue': NumericFieldSpec(min: 0, max: 1),
    'colorMix.mix.baseValue': NumericFieldSpec(min: 0, max: 1),
    'smudge.pickup.baseValue': NumericFieldSpec(min: 0, max: 1),
    'smudge.length.baseValue': NumericFieldSpec(min: 0, max: 1),
    'smudge.radius.baseValue': NumericFieldSpec(min: 0, max: 1),
    'smudge.colorBlend.baseValue': NumericFieldSpec(min: 0, max: 1),
    'blur.strength.baseValue': NumericFieldSpec(min: 0, max: 1),
    'blur.radius.baseValue': NumericFieldSpec(min: 0, max: 1),
    'liquify.strength.baseValue': NumericFieldSpec(min: 0, max: 1),
    'liquify.radius.baseValue': NumericFieldSpec(min: 0, max: 1),

    // Fill
    'fill.tolerance': NumericFieldSpec(min: 0, max: 1),

    // Fade
    'sizeFade.start': NumericFieldSpec(min: 0.01, max: 2),
    'sizeFade.end': NumericFieldSpec(min: 0.01, max: 2),
    'sizeFade.fadeDistance': NumericFieldSpec(min: 0.1, max: 20),
    'opacityFade.start': NumericFieldSpec(min: 0.01, max: 2),
    'opacityFade.end': NumericFieldSpec(min: 0.01, max: 2),
    'opacityFade.fadeDistance': NumericFieldSpec(min: 0.1, max: 20),

    // Masking
    'masking.masterSizeCoeff': NumericFieldSpec(min: 0.1, max: 5),
    'masking.maskSize.baseValue': NumericFieldSpec(min: 0.1, max: 5),
    'masking.maskOpacity.baseValue': NumericFieldSpec(min: 0, max: 1),
    'masking.maskFlow.baseValue': NumericFieldSpec(min: 0, max: 1),
    'masking.maskRotation.baseValue': NumericFieldSpec(min: -2, max: 2),
    'masking.maskScatter.baseValue': NumericFieldSpec(min: 0, max: 3),
    'masking.maskRatio.baseValue': NumericFieldSpec(min: 0.1, max: 5),
    'masking.maskAngle': NumericFieldSpec(min: -math.pi, max: math.pi),
    'masking.maskSpacing': NumericFieldSpec(min: 0.01, max: 5),
    'masking.maskMirror.sensor.baseValue': NumericFieldSpec(min: 0, max: 1),

    // Precision/airbrush
    'precision.maxPressureDelta': NumericFieldSpec(min: 0, max: 1),
    'precision.antiAliasing': NumericFieldSpec(min: 0, max: 1),
    'airbrush.rate': NumericFieldSpec(min: 1, max: 120),
  };

  static NumericFieldSpec resolve(String id) =>
      numeric[id] ?? const NumericFieldSpec(min: -1000, max: 1000);
}
