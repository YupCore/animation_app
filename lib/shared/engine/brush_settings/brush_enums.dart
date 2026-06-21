enum BrushType {
  standard(0),
  texture(1),
  smudge(2),
  blur(3),
  eraser(4),
  liquify(5),
  fill(6);

  const BrushType(this.value);
  final int value;
}

enum BrushTipColorMode {
  brushColor(0),
  sourceImage(1);

  const BrushTipColorMode(this.value);
  final int value;
}

enum SmudgeMode {
  smear(0),
  blender(2),
  kritaSmear(3),
  kritaDull(4);

  const SmudgeMode(this.value);
  final int value;
}

enum LiquifyMode {
  push(0),
  twirlClockwise(1),
  twirlCounterClockwise(2),
  pucker(3),
  bloat(4);

  const LiquifyMode(this.value);
  final int value;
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
}

enum InputSource {
  constant(0),
  pressure(1),
  speed(2),
  tilt(3),
  random(4);

  const InputSource(this.value);
  final int value;
}

enum RotationMode {
  fixed(0),
  random(1),
  strokeDirection(2),
  drawingAngle(3),
  ascension(4);

  const RotationMode(this.value);
  final int value;
}

enum DabShape {
  ellipse(0),
  rect(1),
  superellipse(2),
  spikes(3);

  const DabShape(this.value);
  final int value;
}

enum LayerSelectionMode {
  random(0),
  incremental(1),
  pressure(2),
  velocity(3),
  angular(4);

  const LayerSelectionMode(this.value);
  final int value;
}

enum AccumulationMode {
  normal(0),
  smoothAdditive(1),
  sweptSoftMask(2);

  const AccumulationMode(this.value);
  final int value;
}

enum MaskCompositeOp {
  multiply(0),
  subtract(1),
  intersect(2);

  const MaskCompositeOp(this.value);
  final int value;
}
