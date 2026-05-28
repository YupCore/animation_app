import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:animation_app/shared/engine/brush_settings/brush_settings_codec.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test('BrushType values stay bridge-stable', () {
    expect(BrushType.standard.value, 0);
    expect(BrushType.texture.value, 1);
    expect(BrushType.smudge.value, 2);
    expect(BrushType.blur.value, 3);
    expect(BrushType.eraser.value, 4);
    expect(BrushType.liquify.value, 5);
    expect(BrushTipColorMode.brushColor.value, 0);
    expect(BrushTipColorMode.sourceImage.value, 1);
    expect(AccumulationMode.normal.value, 0);
    expect(AccumulationMode.smoothAdditive.value, 1);
    expect(AccumulationMode.sweptSoftMask.value, 2);
  });

  test('BrushSettings parses C++-style payload shape', () {
    final map = <String, dynamic>{
      'name': 'Hard Round',
      'type': 4,
      'blend_mode': 3,
      'size': <String, dynamic>{
        'baseValue': 42.0,
        'source': 1,
        'interpolation': 5,
      },
      'opacity': 0.75,
      'flow': <String, dynamic>{'baseValue': 0.9, 'source': 0},
      'hardness': 0.8,
      'spacing': 0.12,
      'dabShape': 2,
      'tipColorMode': 1,
      'density': 0.9,
      'randomness': 0.2,
      'dabsPerSecond': 6.0,
      'rotationSmoothingSeconds': 0.1,
      'color': <double>[0.2, 0.4, 0.6, 1.0],
      'rotation_mode': 2,
      'accumulation_mode': 2,
      'smudge': <String, dynamic>{
        'mode': 4,
        'pickup': <String, dynamic>{'baseValue': 0.7, 'source': 1},
      },
      'blur': <String, dynamic>{
        'strength': <String, dynamic>{'baseValue': 0.75, 'source': 1},
        'radius': <String, dynamic>{'baseValue': 0.5, 'source': 2},
      },
      'liquify': <String, dynamic>{
        'mode': 3,
        'strength': <String, dynamic>{'baseValue': 0.6, 'source': 0},
        'radius': <String, dynamic>{'baseValue': 0.4, 'source': 0},
      },
    };

    final settings = BrushSettings.fromMap(map);
    expect(settings.name, 'Hard Round');
    expect(settings.type, BrushType.eraser);
    expect(settings.blendMode, BrushBlendMode.multiply);
    expect(settings.size.baseValue, 42.0);
    expect(settings.size.source, InputSource.pressure);
    expect(settings.size.interpolation, CurveInterpolation.easeInOut);
    expect(settings.opacity.baseValue, 0.75);
    expect(settings.color.r, closeTo(0.2, 0.0001));
    expect(settings.rotationMode, RotationMode.strokeDirection);
    expect(settings.accumulationMode, AccumulationMode.sweptSoftMask);
    expect(settings.smudge.mode, SmudgeMode.kritaDull);
    expect(settings.smudge.pickup.baseValue, closeTo(0.7, 0.0001));
    expect(settings.blur.strength.baseValue, closeTo(0.75, 0.0001));
    expect(settings.blur.strength.source, InputSource.pressure);
    expect(settings.blur.radius.baseValue, closeTo(0.5, 0.0001));
    expect(settings.blur.radius.source, InputSource.speed);
    expect(settings.liquify.mode, LiquifyMode.pucker);
    expect(settings.liquify.strength.baseValue, closeTo(0.6, 0.0001));
    expect(settings.liquify.radius.baseValue, closeTo(0.4, 0.0001));
    expect(settings.dabShape, DabShape.superellipse);
    expect(settings.tipColorMode, BrushTipColorMode.sourceImage);
    expect(settings.density, closeTo(0.9, 0.0001));
    expect(settings.randomness, closeTo(0.2, 0.0001));
    expect(settings.dabsPerSecond, closeTo(6.0, 0.0001));
    expect(settings.rotationSmoothingSeconds, closeTo(0.1, 0.0001));
  });

  test('BrushSettings toMap emits bridge keys for engine set command', () {
    const settings = BrushSettings(
      name: 'Marker',
      blendMode: BrushBlendMode.normal,
      size: ParameterSettings(baseValue: 20),
      opacity: ParameterSettings(baseValue: 0.9),
      flow: ParameterSettings(baseValue: 1.0),
      color: BrushColor(r: 0.5, g: 0.25, b: 0.1, a: 1.0),
      accumulationMode: AccumulationMode.sweptSoftMask,
    );

    final map = settings.toMap();
    expect(map['name'], 'Marker');
    expect(map['type'], 0);
    expect(map['blend_mode'], 0);
    expect(map['accumulation_mode'], 2);
    expect(map['size'], isA<Map>());
    expect(map['color'], isA<List>());
  });

  test('BrushSettings falls back on malformed color list', () {
    final settings = BrushSettings.fromMap(<String, dynamic>{
      'color': <Object>['bad', 0.2, 0.3],
    });

    expect(settings.color.r, 0.0);
    expect(settings.color.g, 0.0);
    expect(settings.color.b, 0.0);
    expect(settings.color.a, 1.0);
  });

  test('BrushSettings falls back on bad enum values', () {
    final settings = BrushSettings.fromMap(<String, dynamic>{
      'blend_mode': 999,
      'tipColorMode': 999,
      'rotation_mode': -10,
      'accumulation_mode': 200,
      'size': <String, dynamic>{'interpolation': 999},
      'smudge': <String, dynamic>{'mode': 200},
    });

    expect(settings.blendMode, BrushBlendMode.normal);
    expect(settings.tipColorMode, BrushTipColorMode.brushColor);
    expect(settings.rotationMode, RotationMode.fixed);
    expect(settings.accumulationMode, AccumulationMode.normal);
    expect(settings.size.interpolation, CurveInterpolation.smooth);
    expect(settings.smudge.mode, SmudgeMode.smear);
  });

  test('readEnumValue resolves by explicit value code, not list index', () {
    const values = [_EnumProbe(10), _EnumProbe(20), _EnumProbe(30)];

    final decoded = readEnumValue<_EnumProbe>(
      values,
      20,
      (value) => value.code,
      values.first,
    );

    expect(decoded.code, 20);
  });

  test('Curve point decode does not crash on malformed values', () {
    final settings = BrushSettings.fromMap(<String, dynamic>{
      'size': <String, dynamic>{
        'baseValue': 33,
        'interpolation': 5,
        'curve': <Object?>[
          <Object?>['x', null],
          <Object?>[0.25, 0.75, 3],
        ],
      },
    });

    expect(settings.size.curve.length, 2);
    expect(settings.size.curve.first.x, 0.0);
    expect(settings.size.curve.first.y, 0.0);
    expect(
      settings.size.curve.first.interpolation,
      CurveInterpolation.easeInOut,
    );
    expect(settings.size.curve.last.x, 0.25);
    expect(settings.size.curve.last.y, 0.75);
    expect(settings.size.curve.last.interpolation, CurveInterpolation.easeIn);
  });

  test('BrushSettings missing keys use numeric fallbacks', () {
    final settings = BrushSettings.fromMap(<String, dynamic>{});

    expect(settings.size.baseValue, 20.0);
    expect(settings.size.source, InputSource.constant);
    expect(settings.opacity.baseValue, 1.0);
    expect(settings.spacing.baseValue, 0.1);
    expect(settings.textureScale, 1.0);
    expect(settings.tipColorMode, BrushTipColorMode.brushColor);
    expect(settings.dabShape, DabShape.ellipse);
    expect(settings.density, 1.0);
    expect(settings.randomness, 0.0);
    expect(settings.dabsPerSecond, 0.0);
    expect(settings.rotationSmoothingSeconds, 0.0);
  });

  test('BrushSettings round trip keeps bridge keys', () {
    final encoded = const BrushSettings().toMap();
    final decoded = BrushSettings.fromMap(Map<String, dynamic>.from(encoded));
    final reencoded = decoded.toMap();

    expect(reencoded.keys, unorderedEquals(encoded.keys));
    expect(reencoded['blend_mode'], encoded['blend_mode']);
    expect(reencoded['brushTipURI'], encoded['brushTipURI']);
    expect(reencoded['tipColorMode'], encoded['tipColorMode']);
    expect(reencoded['size_fade'], encoded['size_fade']);
    expect(reencoded['opacity_fade'], encoded['opacity_fade']);
    expect(reencoded['smudge'], encoded['smudge']);
    expect(reencoded['blur'], encoded['blur']);
    expect(reencoded['liquify'], encoded['liquify']);
  });
}

class _EnumProbe {
  const _EnumProbe(this.code);

  final int code;
}
