import 'dart:typed_data';

import 'package:animation_app/shared/engine/binary/binary_writer.dart';
import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:animation_app/shared/engine/engine_composition_settings.dart';
import 'package:animation_app/shared/engine/engine_defaults.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';

const EngineDefaults defaultEngineDefaultsFixture = EngineDefaults(
  newProjectComposition: EngineCompositionSettings.defaults(),
  newCompositionBackgroundRgba: <double>[0.0, 0.0, 0.0, 0.0],
  onionSkin: EngineOnionSkinSettingsSnapshot.defaults,
  exposureCreationMode: EngineExposureCreationMode.holdUntilNext,
  fixedExposureLength: 2,
  preBehavior: EnginePrePostBehavior.none,
  postBehavior: EnginePrePostBehavior.none,
  smudgeToolSettings: BrushSettings(
    name: 'Smudge',
    type: BrushType.smudge,
    size: ParameterSettings(
      baseValue: 42.0,
      source: InputSource.pressure,
      minFactor: 0.3,
    ),
    opacity: ParameterSettings(baseValue: 0.85, source: InputSource.pressure),
    flow: ParameterSettings(baseValue: 0.95),
    hardness: ParameterSettings(baseValue: 0.35),
    spacing: ParameterSettings(baseValue: 0.025),
    smudge: SmudgeSettings(
      mode: SmudgeMode.blender,
      pickup: ParameterSettings(baseValue: 0.82, source: InputSource.pressure),
      length: ParameterSettings(baseValue: 0.45, source: InputSource.pressure),
      radius: ParameterSettings(baseValue: 0.5),
    ),
    color: BrushColor(r: 0.0, g: 0.0, b: 0.0, a: 0.0),
  ),
  blurToolSettings: BrushSettings(
    name: 'Blur',
    type: BrushType.blur,
    size: ParameterSettings(
      baseValue: 42.0,
      source: InputSource.pressure,
      minFactor: 0.3,
    ),
    hardness: ParameterSettings(baseValue: 0.65),
    spacing: ParameterSettings(baseValue: 0.025),
    blur: BlurSettings(
      strength: ParameterSettings(baseValue: 0.75),
      radius: ParameterSettings(baseValue: 0.45),
    ),
    color: BrushColor(r: 0.0, g: 0.0, b: 0.0, a: 0.0),
  ),
  liquifyToolSettings: BrushSettings(
    name: 'Liquify',
    type: BrushType.liquify,
    size: ParameterSettings(
      baseValue: 42.0,
      source: InputSource.pressure,
      minFactor: 0.3,
    ),
    opacity: ParameterSettings(baseValue: 1.0),
    flow: ParameterSettings(baseValue: 1.0),
    hardness: ParameterSettings(baseValue: 0.65),
    spacing: ParameterSettings(baseValue: 0.025),
    liquify: LiquifySettings(
      mode: LiquifyMode.push,
      strength: ParameterSettings(baseValue: 0.75),
      radius: ParameterSettings(baseValue: 0.45),
    ),
    color: BrushColor(r: 0.0, g: 0.0, b: 0.0, a: 0.0),
  ),
  fillToolSettings: BrushSettings(
    name: 'Fill',
    type: BrushType.fill,
    opacity: ParameterSettings(baseValue: 1.0),
    flow: ParameterSettings(baseValue: 1.0),
    fill: const FillSettings(tolerance: 0.0, contiguous: true),
    color: BrushColor(r: 0.0, g: 0.0, b: 0.0, a: 1.0),
  ),
);

Uint8List defaultEngineDefaultsFixturePayload() {
  final writer = BinaryWriter()
    ..writeU32(3)
    ..writeU32(defaultEngineDefaultsFixture.newProjectComposition.width)
    ..writeU32(defaultEngineDefaultsFixture.newProjectComposition.height)
    ..writeU32(defaultEngineDefaultsFixture.newProjectComposition.fpsNumerator)
    ..writeU32(
      defaultEngineDefaultsFixture.newProjectComposition.fpsDenominator,
    )
    ..writeU32(
      defaultEngineDefaultsFixture.newProjectComposition.durationFrames,
    )
    ..writeF32(defaultEngineDefaultsFixture.newProjectComposition.backgroundR)
    ..writeF32(defaultEngineDefaultsFixture.newProjectComposition.backgroundG)
    ..writeF32(defaultEngineDefaultsFixture.newProjectComposition.backgroundB)
    ..writeF32(defaultEngineDefaultsFixture.newProjectComposition.backgroundA);
  for (final component
      in defaultEngineDefaultsFixture.newCompositionBackgroundRgba) {
    writer.writeF32(component);
  }
  writer
    ..writeU32(defaultEngineDefaultsFixture.onionSkin.enabled ? 1 : 0)
    ..writeU32(defaultEngineDefaultsFixture.onionSkin.previousCount)
    ..writeU32(defaultEngineDefaultsFixture.onionSkin.nextCount)
    ..writeU32(defaultEngineDefaultsFixture.onionSkin.sampling.value)
    ..writeU32(defaultEngineDefaultsFixture.onionSkin.colorMode.value)
    ..writeU32(
      defaultEngineDefaultsFixture.onionSkin.opacityLevelsEnabled ? 1 : 0,
    )
    ..writeF32(defaultEngineDefaultsFixture.onionSkin.opacityStart)
    ..writeF32(defaultEngineDefaultsFixture.onionSkin.opacityStep);
  for (final component
      in defaultEngineDefaultsFixture.onionSkin.previousTintRgba) {
    writer.writeF32(component);
  }
  for (final component in defaultEngineDefaultsFixture.onionSkin.nextTintRgba) {
    writer.writeF32(component);
  }
  writer
    ..writeU32(defaultEngineDefaultsFixture.exposureCreationMode.value)
    ..writeU32(defaultEngineDefaultsFixture.fixedExposureLength)
    ..writeU32(defaultEngineDefaultsFixture.preBehavior.value)
    ..writeU32(defaultEngineDefaultsFixture.postBehavior.value);
  defaultEngineDefaultsFixture.smudgeToolSettings.writeTo(writer);
  defaultEngineDefaultsFixture.blurToolSettings.writeTo(writer);
  defaultEngineDefaultsFixture.liquifyToolSettings.writeTo(writer);
  defaultEngineDefaultsFixture.fillToolSettings.writeTo(writer);
  return writer.toBytes();
}

Map<String, Object> defaultEngineDefaultsCommandResponseFixture() {
  final payload = defaultEngineDefaultsFixturePayload();
  return <String, Object>{
    'statusCode': 0,
    'payload': payload,
    'payloadSize': payload.length,
  };
}
