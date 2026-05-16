import 'package:flutter/services.dart';

class EngineProjectSettings {
  const EngineProjectSettings({
    required this.width,
    required this.height,
    required this.fpsNumerator,
    required this.fpsDenominator,
    required this.durationFrames,
    required this.backgroundR,
    required this.backgroundG,
    required this.backgroundB,
    required this.backgroundA,
  });

  const EngineProjectSettings.defaults()
    : width = 1920,
      height = 1080,
      fpsNumerator = 60,
      fpsDenominator = 1,
      durationFrames = 600,
      backgroundR = 1.0,
      backgroundG = 1.0,
      backgroundB = 1.0,
      backgroundA = 1.0;

  final int width;
  final int height;
  final int fpsNumerator;
  final int fpsDenominator;
  final int durationFrames;
  final double backgroundR;
  final double backgroundG;
  final double backgroundB;
  final double backgroundA;

  double get framesPerSecond => fpsNumerator / fpsDenominator;

  Map<String, Object> toMethodChannelPayload() {
    return <String, Object>{
      'width': width,
      'height': height,
      'fpsNumerator': fpsNumerator,
      'fpsDenominator': fpsDenominator,
      'durationFrames': durationFrames,
      'backgroundRgba': <double>[
        backgroundR,
        backgroundG,
        backgroundB,
        backgroundA,
      ],
    };
  }

  factory EngineProjectSettings.fromMethodChannelMap(
    Map<dynamic, dynamic> map,
  ) {
    final background = map['backgroundRgba'];
    if (background is! List || background.length != 4) {
      throw const FormatException('project settings missing backgroundRgba');
    }

    return EngineProjectSettings(
      width: _readPositiveInt(map, 'width'),
      height: _readPositiveInt(map, 'height'),
      fpsNumerator: _readPositiveInt(map, 'fpsNumerator'),
      fpsDenominator: _readPositiveInt(map, 'fpsDenominator'),
      durationFrames: _readPositiveInt(map, 'durationFrames'),
      backgroundR: _readFiniteDouble(background[0], 'backgroundRgba[0]'),
      backgroundG: _readFiniteDouble(background[1], 'backgroundRgba[1]'),
      backgroundB: _readFiniteDouble(background[2], 'backgroundRgba[2]'),
      backgroundA: _readFiniteDouble(background[3], 'backgroundRgba[3]'),
    );
  }

  static EngineProjectSettings? tryReadFromLifecycleResult(Object? result) {
    if (result is! Map) {
      return null;
    }
    final settings = result['settings'];
    if (settings is! Map) {
      return null;
    }
    return EngineProjectSettings.fromMethodChannelMap(settings);
  }

  static int statusCodeFromLifecycleResult(Object? result) {
    if (result == null) {
      return 0;
    }
    if (result is int) {
      return result;
    }
    if (result is Map) {
      final status = result['statusCode'];
      if (status is int) {
        return status;
      }
      throw PlatformException(
        code: 'BAD_ENGINE_RESPONSE',
        message: 'Lifecycle response missing integer statusCode.',
      );
    }
    throw PlatformException(
      code: 'BAD_ENGINE_RESPONSE',
      message: 'Lifecycle response has unexpected shape.',
      details: result,
    );
  }

  @override
  bool operator ==(Object other) {
    return other is EngineProjectSettings &&
        other.width == width &&
        other.height == height &&
        other.fpsNumerator == fpsNumerator &&
        other.fpsDenominator == fpsDenominator &&
        other.durationFrames == durationFrames &&
        other.backgroundR == backgroundR &&
        other.backgroundG == backgroundG &&
        other.backgroundB == backgroundB &&
        other.backgroundA == backgroundA;
  }

  @override
  int get hashCode => Object.hash(
    width,
    height,
    fpsNumerator,
    fpsDenominator,
    durationFrames,
    backgroundR,
    backgroundG,
    backgroundB,
    backgroundA,
  );
}

int _readPositiveInt(Map<dynamic, dynamic> map, String key) {
  final value = map[key];
  if (value is! int || value <= 0) {
    throw FormatException('project settings field $key must be > 0');
  }
  return value;
}

double _readFiniteDouble(Object? value, String key) {
  final parsed = switch (value) {
    int() => value.toDouble(),
    double() => value,
    _ => double.nan,
  };
  if (!parsed.isFinite) {
    throw FormatException('project settings field $key must be finite');
  }
  return parsed;
}
