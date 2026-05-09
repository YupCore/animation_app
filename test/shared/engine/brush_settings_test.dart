import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test('BrushSettings parses C++-style payload shape', () {
    final map = <String, dynamic>{
      'name': 'Hard Round',
      'type': 0,
      'blend_mode': 3,
      'size': <String, dynamic>{'baseValue': 42.0, 'source': 1},
      'opacity': 0.75,
      'flow': <String, dynamic>{'baseValue': 0.9, 'source': 0},
      'hardness': 0.8,
      'spacing': 0.12,
      'color': <double>[0.2, 0.4, 0.6, 1.0],
      'rotation_mode': 2,
    };

    final settings = BrushSettings.fromMap(map);
    expect(settings.name, 'Hard Round');
    expect(settings.blendMode, BrushBlendMode.multiply);
    expect(settings.size.baseValue, 42.0);
    expect(settings.size.source, InputSource.pressure);
    expect(settings.opacity.baseValue, 0.75);
    expect(settings.color.r, closeTo(0.2, 0.0001));
    expect(settings.rotationMode, RotationMode.strokeDirection);
  });

  test('BrushSettings toMap emits bridge keys for engine set command', () {
    const settings = BrushSettings(
      name: 'Marker',
      blendMode: BrushBlendMode.normal,
      size: ParameterSettings(baseValue: 20),
      opacity: ParameterSettings(baseValue: 0.9),
      flow: ParameterSettings(baseValue: 1.0),
      color: BrushColor(r: 0.5, g: 0.25, b: 0.1, a: 1.0),
    );

    final map = settings.toMap();
    expect(map['name'], 'Marker');
    expect(map['type'], 0);
    expect(map['blend_mode'], 0);
    expect(map['size'], isA<Map>());
    expect(map['color'], isA<List>());
  });
}
