class ParameterKeys {
  const ParameterKeys._();

  static const baseValue = 'baseValue';
  static const source = 'source';
  static const minFactor = 'minFactor';
  static const interpolation = 'interpolation';
  static const curve = 'curve';
  static const x = 'x';
  static const y = 'y';
}

class FadeKeys {
  const FadeKeys._();

  static const start = 'start';
  static const end = 'end';
  static const fadeDistance = 'fadeDistance';
  static const forceFadeOut = 'forceFadeOut';
}

class MirrorKeys {
  const MirrorKeys._();

  static const horizontalEnabled = 'horizontalEnabled';
  static const verticalEnabled = 'verticalEnabled';
  static const sensor = 'sensor';
}

class ScatterKeys {
  const ScatterKeys._();

  static const axisX = 'axisX';
  static const axisY = 'axisY';
  static const amount = 'amount';
}

class ColorDynamicsKeys {
  const ColorDynamicsKeys._();

  static const hue = 'hue';
  static const saturation = 'saturation';
  static const value = 'value';
  static const pressureHue = 'pressureHue';
  static const pressureSaturation = 'pressureSaturation';
  static const pressureValue = 'pressureValue';
}

class ColorMixKeys {
  const ColorMixKeys._();

  static const darken = 'darken';
  static const mix = 'mix';
  static const pressureDarken = 'pressureDarken';
  static const pressureMix = 'pressureMix';
}

class SmudgeKeys {
  const SmudgeKeys._();

  static const mode = 'mode';
  static const pickup = 'pickup';
  static const length = 'length';
  static const radius = 'radius';
  static const colorBlend = 'colorBlend';
}

class LiquifyKeys {
  const LiquifyKeys._();

  static const mode = 'mode';
  static const strength = 'strength';
  static const radius = 'radius';
}

class BlurKeys {
  const BlurKeys._();

  static const strength = 'strength';
  static const radius = 'radius';
}

class FillKeys {
  const FillKeys._();

  static const tolerance = 'tolerance';
  static const contiguous = 'contiguous';
}

class AirbrushKeys {
  const AirbrushKeys._();

  static const enabled = 'enabled';
  static const rate = 'rate';
  static const ignoreSpacing = 'ignoreSpacing';
}

class PrecisionKeys {
  const PrecisionKeys._();

  static const maxPressureDelta = 'maxPressureDelta';
  static const autoSmoothing = 'autoSmoothing';
  static const antiAliasing = 'antiAliasing';
  static const useWeightedSmoothing = 'useWeightedSmoothing';
}

class MaskingKeys {
  const MaskingKeys._();

  static const enabled = 'enabled';
  static const compositeOp = 'compositeOp';
  static const masterSizeCoeff = 'masterSizeCoeff';
  static const useMasterSize = 'useMasterSize';
  static const maskLayerSelection = 'maskLayerSelection';
  static const maskSize = 'maskSize';
  static const maskOpacity = 'maskOpacity';
  static const maskFlow = 'maskFlow';
  static const maskRotation = 'maskRotation';
  static const maskScatter = 'maskScatter';
  static const maskRatio = 'maskRatio';
  static const maskAngle = 'maskAngle';
  static const maskSpacing = 'maskSpacing';
  static const pressureSize = 'pressureSize';
  static const pressureRotation = 'pressureRotation';
  static const pressureScatter = 'pressureScatter';
  static const pressureRatio = 'pressureRatio';
  static const pressureMirror = 'pressureMirror';
  static const maskMirror = 'maskMirror';
}
