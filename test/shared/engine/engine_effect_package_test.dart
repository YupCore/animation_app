import 'dart:convert';

import 'package:animation_app/shared/engine/engine_effect_package.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test('EngineEffectPackageInfo parses decoded JSON payload', () {
    final decoded =
        jsonDecode(
              jsonEncode(<String, Object?>{
                'id': 'app.effects.grunge',
                'version': '1.0.0',
                'name': 'Grunge',
                'category': 'procedural',
                'tags': <String>['texture', 'lighting'],
                'thumbnailRef': r'D:\assets\effects\grunge\assets\thumb.webp',
                'boundsExpansionPx': 12.0,
                'timeDependent': false,
                'parameterGroupCount': 2,
                'programCount': 1,
                'operationCount': 1,
              }),
            )
            as Map<String, dynamic>;

    final info = EngineEffectPackageInfo.fromMethodChannelMap(decoded);
    expect(info.id, 'app.effects.grunge');
    expect(info.version, '1.0.0');
    expect(info.name, 'Grunge');
    expect(info.category, 'procedural');
    expect(info.tags, <String>['texture', 'lighting']);
    expect(info.thumbnailRef, r'D:\assets\effects\grunge\assets\thumb.webp');
    expect(info.boundsExpansionPx, closeTo(12.0, 0.0001));
    expect(info.timeDependent, isFalse);
    expect(info.parameterGroupCount, 2);
    expect(info.programCount, 1);
    expect(info.operationCount, 1);
  });

  test('EngineEffectDiagnostic parses decoded JSON payload', () {
    final decoded =
        jsonDecode(
              jsonEncode(<String, Object?>{
                'packagePath': r'D:\assets\effects\user\bad_effect',
                'effectId': 'app.effects.bad',
                'category': 'validation',
                'fieldPath': 'shaderApi',
                'message': 'unsupported shader API',
              }),
            )
            as Map<String, dynamic>;

    final diagnostic = EngineEffectDiagnostic.fromMethodChannelMap(decoded);
    expect(diagnostic.packagePath, r'D:\assets\effects\user\bad_effect');
    expect(diagnostic.effectId, 'app.effects.bad');
    expect(diagnostic.category, 'validation');
    expect(diagnostic.fieldPath, 'shaderApi');
    expect(diagnostic.message, contains('unsupported shader API'));
  });

  test('effect package parsers reject malformed shapes', () {
    expect(
      () => EngineEffectPackageInfo.fromMethodChannelMap(<String, Object?>{
        'id': 'app.effects.bad',
        'version': '1.0.0',
        'name': 'Bad',
        'category': 'procedural',
        'tags': <Object?>['ok', 7],
        'thumbnailRef': null,
        'boundsExpansionPx': 0.0,
        'timeDependent': false,
        'parameterGroupCount': 0,
        'programCount': 0,
        'operationCount': 0,
      }),
      throwsA(isA<FormatException>()),
    );
    expect(
      () => EngineEffectDiagnostic.fromMethodChannelMap(<String, Object?>{
        'packagePath': '',
        'effectId': 'app.effects.bad',
        'category': 'validation',
        'fieldPath': 'id',
        'message': 'bad',
      }),
      throwsA(isA<FormatException>()),
    );
  });
}
