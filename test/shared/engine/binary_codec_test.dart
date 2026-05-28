import 'dart:typed_data';

import 'package:animation_app/shared/engine/binary/binary_reader.dart';
import 'package:animation_app/shared/engine/binary/binary_writer.dart';
import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test('BinaryWriter/BinaryReader primitive layout is stable', () {
    final writer = BinaryWriter()
      ..writeU8(0xAB)
      ..writeI32(-2)
      ..writeU32(0x01020304)
      ..writeBoolU8(true)
      ..writeStringUtf8('A');
    writer.writeList<int>([7, 9], writer.writeU8);
    final bytes = writer.toBytes();

    expect(bytes, <int>[
      0xAB,
      0xFE,
      0xFF,
      0xFF,
      0xFF,
      0x04,
      0x03,
      0x02,
      0x01,
      0x01,
      0x01,
      0x00,
      0x00,
      0x00,
      0x41,
      0x02,
      0x00,
      0x00,
      0x00,
      0x07,
      0x09,
    ]);

    final reader = BinaryReader(bytes);
    expect(reader.readU8(), 0xAB);
    expect(reader.readI32(), -2);
    expect(reader.readU32(), 0x01020304);
    expect(reader.readBoolU8(), isTrue);
    expect(reader.readStringUtf8(), 'A');
    expect(reader.readList(reader.readU8), [7, 9]);
    expect(reader.isAtEnd, isTrue);
  });

  test('BrushSettings binary round-trip keeps bridge fields', () {
    const source = BrushSettings(
      name: 'Binary Round Trip',
      blendMode: BrushBlendMode.overlay,
      type: BrushType.smudge,
      textureScale: 2.25,
      brushTipUri: 'assets://brush_resources/graphite_grain.abtt',
      maskUri: 'assets://brush_resources/mask.png',
      tipColorMode: BrushTipColorMode.sourceImage,
      size: ParameterSettings(
        baseValue: 48.0,
        source: InputSource.pressure,
        minFactor: 0.25,
        interpolation: CurveInterpolation.easeInOut,
        curve: [
          CurvePoint(x: 0.0, y: 0.0, interpolation: CurveInterpolation.easeIn),
          CurvePoint(x: 1.0, y: 1.0, interpolation: CurveInterpolation.easeOut),
        ],
      ),
      opacity: ParameterSettings(baseValue: 0.7),
      smudge: SmudgeSettings(
        mode: SmudgeMode.kritaDull,
        pickup: ParameterSettings(baseValue: 0.8, source: InputSource.pressure),
        length: ParameterSettings(baseValue: 0.4),
        radius: ParameterSettings(baseValue: 0.35),
        colorBlend: ParameterSettings(baseValue: 0.9),
      ),
      blur: BlurSettings(
        strength: ParameterSettings(
          baseValue: 0.75,
          source: InputSource.pressure,
        ),
        radius: ParameterSettings(baseValue: 0.5, source: InputSource.speed),
      ),
      liquify: LiquifySettings(
        mode: LiquifyMode.twirlCounterClockwise,
        strength: ParameterSettings(baseValue: 0.55),
        radius: ParameterSettings(baseValue: 0.42, source: InputSource.pressure),
      ),
      color: BrushColor(r: 0.2, g: 0.4, b: 0.6, a: 0.9),
      smoothing: 0.5,
    );

    final writer = BinaryWriter();
    source.writeTo(writer);
    final payload = writer.toBytes();

    final reader = BinaryReader(payload);
    final decoded = BrushSettings.readFrom(reader);
    expect(reader.isAtEnd, isTrue);

    expect(decoded.name, source.name);
    expect(decoded.blendMode, source.blendMode);
    expect(decoded.type, source.type);
    expect(decoded.textureScale, closeTo(source.textureScale, 0.0001));
    expect(decoded.brushTipUri, source.brushTipUri);
    expect(decoded.maskUri, source.maskUri);
    expect(decoded.tipColorMode, source.tipColorMode);
    expect(decoded.size.baseValue, closeTo(source.size.baseValue, 0.0001));
    expect(decoded.size.source, source.size.source);
    expect(decoded.size.minFactor, closeTo(source.size.minFactor, 0.0001));
    expect(decoded.size.interpolation, source.size.interpolation);
    expect(decoded.size.curve.length, source.size.curve.length);
    expect(
      decoded.size.curve.first.interpolation,
      source.size.curve.first.interpolation,
    );
    expect(
      decoded.size.curve.last.interpolation,
      source.size.curve.last.interpolation,
    );
    expect(decoded.smudge.mode, source.smudge.mode);
    expect(
      decoded.smudge.pickup.baseValue,
      closeTo(source.smudge.pickup.baseValue, 0.0001),
    );
    expect(
      decoded.smudge.length.baseValue,
      closeTo(source.smudge.length.baseValue, 0.0001),
    );
    expect(
      decoded.smudge.radius.baseValue,
      closeTo(source.smudge.radius.baseValue, 0.0001),
    );
    expect(
      decoded.smudge.colorBlend.baseValue,
      closeTo(source.smudge.colorBlend.baseValue, 0.0001),
    );
    expect(
      decoded.blur.strength.baseValue,
      closeTo(source.blur.strength.baseValue, 0.0001),
    );
    expect(decoded.blur.strength.source, source.blur.strength.source);
    expect(
      decoded.blur.radius.baseValue,
      closeTo(source.blur.radius.baseValue, 0.0001),
    );
    expect(decoded.blur.radius.source, source.blur.radius.source);
    expect(decoded.liquify.mode, source.liquify.mode);
    expect(
      decoded.liquify.strength.baseValue,
      closeTo(source.liquify.strength.baseValue, 0.0001),
    );
    expect(
      decoded.liquify.radius.baseValue,
      closeTo(source.liquify.radius.baseValue, 0.0001),
    );
    expect(decoded.liquify.radius.source, source.liquify.radius.source);
    expect(decoded.color.r, closeTo(source.color.r, 0.0001));
    expect(decoded.color.g, closeTo(source.color.g, 0.0001));
    expect(decoded.color.b, closeTo(source.color.b, 0.0001));
    expect(decoded.color.a, closeTo(source.color.a, 0.0001));
    expect(decoded.smoothing, closeTo(source.smoothing, 0.0001));
  });

  test('BrushSettings binary round-trip keeps eraser type', () {
    const source = BrushSettings(
      name: 'Binary Eraser',
      blendMode: BrushBlendMode.normal,
      type: BrushType.eraser,
      opacity: ParameterSettings(baseValue: 0.65),
      flow: ParameterSettings(baseValue: 0.8),
    );

    final writer = BinaryWriter();
    source.writeTo(writer);

    final reader = BinaryReader(writer.toBytes());
    final decoded = BrushSettings.readFrom(reader);

    expect(reader.isAtEnd, isTrue);
    expect(decoded.type, BrushType.eraser);
    expect(decoded.type.value, 4);
    expect(decoded.blendMode, BrushBlendMode.normal);
    expect(decoded.opacity.baseValue, closeTo(0.65, 0.0001));
    expect(decoded.flow.baseValue, closeTo(0.8, 0.0001));
  });

  test('BinaryReader throws on truncated payload', () {
    final writer = BinaryWriter();
    const settings = BrushSettings(name: 'truncate');
    settings.writeTo(writer);
    final bytes = writer.toBytes();
    final truncated = Uint8List.sublistView(bytes, 0, bytes.length - 3);
    final reader = BinaryReader(truncated);
    expect(() => BrushSettings.readFrom(reader), throwsFormatException);
  });
}
