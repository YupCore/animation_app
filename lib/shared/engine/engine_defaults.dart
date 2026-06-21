import 'binary/binary_reader.dart';
import 'brush_settings.dart';
import 'engine_composition_settings.dart';
import 'engine_timeline_snapshot.dart';

class EngineDefaults {
  const EngineDefaults({
    required this.newProjectComposition,
    required this.newCompositionBackgroundRgba,
    required this.onionSkin,
    required this.exposureCreationMode,
    required this.fixedExposureLength,
    required this.preBehavior,
    required this.postBehavior,
    required this.smudgeToolSettings,
    required this.blurToolSettings,
    required this.liquifyToolSettings,
    required this.fillToolSettings,
  });

  final EngineCompositionSettings newProjectComposition;
  final List<double> newCompositionBackgroundRgba;
  final EngineOnionSkinSettingsSnapshot onionSkin;
  final EngineExposureCreationMode exposureCreationMode;
  final int fixedExposureLength;
  final EnginePrePostBehavior preBehavior;
  final EnginePrePostBehavior postBehavior;
  final BrushSettings smudgeToolSettings;
  final BrushSettings blurToolSettings;
  final BrushSettings liquifyToolSettings;
  final BrushSettings fillToolSettings;

  factory EngineDefaults.readFrom(BinaryReader reader) {
    final version = reader.readU32();
    if (version != 3) {
      throw const FormatException(
        'unsupported engine defaults payload version',
      );
    }

    final composition = EngineCompositionSettings(
      width: reader.readU32(),
      height: reader.readU32(),
      fpsNumerator: reader.readU32(),
      fpsDenominator: reader.readU32(),
      durationFrames: reader.readU32(),
      backgroundR: reader.readF32(),
      backgroundG: reader.readF32(),
      backgroundB: reader.readF32(),
      backgroundA: reader.readF32(),
    );
    final newCompositionBackgroundRgba = List<double>.unmodifiable(<double>[
      reader.readF32(),
      reader.readF32(),
      reader.readF32(),
      reader.readF32(),
    ]);
    final onionSkin = EngineOnionSkinSettingsSnapshot(
      enabled: reader.readU32() != 0,
      previousCount: reader.readU32(),
      nextCount: reader.readU32(),
      sampling: _readOnionSampling(reader.readU32()),
      colorMode: EngineOnionSkinColorMode.fromValue(reader.readU32()),
      opacityLevelsEnabled: reader.readU32() != 0,
      opacityStart: reader.readF32(),
      opacityStep: reader.readF32(),
      previousTintRgba: List<double>.unmodifiable(<double>[
        reader.readF32(),
        reader.readF32(),
        reader.readF32(),
        reader.readF32(),
      ]),
      nextTintRgba: List<double>.unmodifiable(<double>[
        reader.readF32(),
        reader.readF32(),
        reader.readF32(),
        reader.readF32(),
      ]),
    );
    final exposureCreationMode = EngineExposureCreationMode.fromValue(
      reader.readU32(),
    );
    final fixedExposureLength = reader.readU32();
    if (fixedExposureLength <= 0) {
      throw const FormatException(
        'engine defaults fixedExposureLength must be > 0',
      );
    }
    final preBehavior = EnginePrePostBehavior.fromValue(reader.readU32());
    final postBehavior = EnginePrePostBehavior.fromValue(reader.readU32());
    final smudgeToolSettings = BrushSettings.readFrom(reader);
    final blurToolSettings = BrushSettings.readFrom(reader);
    final liquifyToolSettings = BrushSettings.readFrom(reader);
    final fillToolSettings = BrushSettings.readFrom(reader);
    if (!reader.isAtEnd) {
      throw const FormatException('engine defaults payload has trailing bytes');
    }

    return EngineDefaults(
      newProjectComposition: composition,
      newCompositionBackgroundRgba: newCompositionBackgroundRgba,
      onionSkin: onionSkin,
      exposureCreationMode: exposureCreationMode,
      fixedExposureLength: fixedExposureLength,
      preBehavior: preBehavior,
      postBehavior: postBehavior,
      smudgeToolSettings: smudgeToolSettings,
      blurToolSettings: blurToolSettings,
      liquifyToolSettings: liquifyToolSettings,
      fillToolSettings: fillToolSettings,
    );
  }

  EngineCompositionSettings newCompositionSettingsFrom(
    EngineCompositionSettings source,
  ) {
    final background = newCompositionBackgroundRgba;
    return EngineCompositionSettings(
      width: source.width,
      height: source.height,
      fpsNumerator: source.fpsNumerator,
      fpsDenominator: source.fpsDenominator,
      durationFrames: source.durationFrames,
      backgroundR: background[0],
      backgroundG: background[1],
      backgroundB: background[2],
      backgroundA: background[3],
    );
  }
}

EngineOnionSkinSampling _readOnionSampling(int value) {
  for (final sampling in EngineOnionSkinSampling.values) {
    if (sampling.value == value) {
      return sampling;
    }
  }
  throw const FormatException('unsupported onion sampling mode');
}
