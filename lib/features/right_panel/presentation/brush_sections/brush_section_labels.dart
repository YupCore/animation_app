import 'package:animation_app/shared/engine/brush_settings.dart';

String brushTypeName(BrushType value) {
  switch (value) {
    case BrushType.standard:
      return 'Standard';
    case BrushType.texture:
      return 'Texture';
    case BrushType.smudge:
      return 'Smudge';
    case BrushType.blur:
      return 'Blur';
    case BrushType.eraser:
      return 'Eraser';
    case BrushType.liquify:
      return 'Liquify';
    case BrushType.fill:
      return 'Fill';
  }
}

String brushTipColorModeName(BrushTipColorMode value) {
  switch (value) {
    case BrushTipColorMode.brushColor:
      return 'Brush Color';
    case BrushTipColorMode.sourceImage:
      return 'Source Image';
  }
}

String smudgeModeName(SmudgeMode value) {
  switch (value) {
    case SmudgeMode.smear:
      return 'Smear';
    case SmudgeMode.blender:
      return 'Blender';
    case SmudgeMode.kritaSmear:
      return 'Smear HQ';
    case SmudgeMode.kritaDull:
      return 'Dull';
  }
}

String liquifyModeName(LiquifyMode value) {
  switch (value) {
    case LiquifyMode.push:
      return 'Push';
    case LiquifyMode.twirlClockwise:
      return 'Twirl CW';
    case LiquifyMode.twirlCounterClockwise:
      return 'Twirl CCW';
    case LiquifyMode.pucker:
      return 'Pucker';
    case LiquifyMode.bloat:
      return 'Bloat';
  }
}

String accumulationName(AccumulationMode value) {
  switch (value) {
    case AccumulationMode.normal:
      return 'Normal';
    case AccumulationMode.smoothAdditive:
      return 'Smooth Additive';
    case AccumulationMode.sweptSoftMask:
      return 'Swept Soft Mask';
  }
}

String rotationModeName(RotationMode value) {
  switch (value) {
    case RotationMode.fixed:
      return 'Fixed';
    case RotationMode.random:
      return 'Random';
    case RotationMode.strokeDirection:
      return 'Stroke Direction';
    case RotationMode.drawingAngle:
      return 'Drawing Angle';
    case RotationMode.ascension:
      return 'Ascension';
  }
}

String dabShapeName(DabShape value) {
  switch (value) {
    case DabShape.ellipse:
      return 'Ellipse';
    case DabShape.rect:
      return 'Rect';
    case DabShape.superellipse:
      return 'Superellipse';
    case DabShape.spikes:
      return 'Spikes';
  }
}

String maskCompositeName(MaskCompositeOp value) {
  switch (value) {
    case MaskCompositeOp.multiply:
      return 'Multiply';
    case MaskCompositeOp.subtract:
      return 'Subtract';
    case MaskCompositeOp.intersect:
      return 'Intersect';
  }
}

String layerSelectionName(LayerSelectionMode value) {
  switch (value) {
    case LayerSelectionMode.random:
      return 'Random';
    case LayerSelectionMode.incremental:
      return 'Incremental';
    case LayerSelectionMode.pressure:
      return 'Pressure';
    case LayerSelectionMode.velocity:
      return 'Velocity';
    case LayerSelectionMode.angular:
      return 'Angular';
  }
}

String brushBlendName(BrushBlendMode value) {
  switch (value) {
    case BrushBlendMode.normal:
      return 'Normal';
    case BrushBlendMode.dissolve:
      return 'Dissolve';
    case BrushBlendMode.darken:
      return 'Darken';
    case BrushBlendMode.multiply:
      return 'Multiply';
    case BrushBlendMode.colorBurn:
      return 'Color Burn';
    case BrushBlendMode.linearBurn:
      return 'Linear Burn';
    case BrushBlendMode.darkerColor:
      return 'Darker Color';
    case BrushBlendMode.lighten:
      return 'Lighten';
    case BrushBlendMode.screen:
      return 'Screen';
    case BrushBlendMode.colorDodge:
      return 'Color Dodge';
    case BrushBlendMode.linearDodge:
      return 'Linear Dodge';
    case BrushBlendMode.lighterColor:
      return 'Lighter Color';
    case BrushBlendMode.overlay:
      return 'Overlay';
    case BrushBlendMode.softLight:
      return 'Soft Light';
    case BrushBlendMode.hardLight:
      return 'Hard Light';
    case BrushBlendMode.vividLight:
      return 'Vivid Light';
    case BrushBlendMode.linearLight:
      return 'Linear Light';
    case BrushBlendMode.pinLight:
      return 'Pin Light';
    case BrushBlendMode.hardMix:
      return 'Hard Mix';
    case BrushBlendMode.difference:
      return 'Difference';
    case BrushBlendMode.exclusion:
      return 'Exclusion';
    case BrushBlendMode.subtract:
      return 'Subtract';
    case BrushBlendMode.divide:
      return 'Divide';
    case BrushBlendMode.hue:
      return 'Hue';
    case BrushBlendMode.saturation:
      return 'Saturation';
    case BrushBlendMode.color:
      return 'Color';
    case BrushBlendMode.luminosity:
      return 'Luminosity';
  }
}
