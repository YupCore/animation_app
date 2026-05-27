import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test('EngineLayerSnapshot parses transform and opacity fields', () {
    final layer = EngineLayerSnapshot.fromMethodChannelMap(<String, Object>{
      'compositionId': 1,
      'id': 10,
      'order': 0,
      'kind': EngineLayerKind.raster.value,
      'name': 'Layer 10',
      'labelSlot': 0,
      'visible': true,
      'locked': false,
      'fxCount': 0,
      'sourceCompositionId': 0,
      'startFrame': 0,
      'endFrameExclusive': 120,
      'anchorX': 640.0,
      'anchorY': 360.0,
      'positionX': 12.5,
      'positionY': -6.0,
      'scaleX': 1.2,
      'scaleY': 0.8,
      'rotationDegrees': 15.0,
      'opacity': 0.5,
    });

    expect(layer.anchorX, closeTo(640.0, 0.0001));
    expect(layer.anchorY, closeTo(360.0, 0.0001));
    expect(layer.positionX, closeTo(12.5, 0.0001));
    expect(layer.positionY, closeTo(-6.0, 0.0001));
    expect(layer.scaleX, closeTo(1.2, 0.0001));
    expect(layer.scaleY, closeTo(0.8, 0.0001));
    expect(layer.rotationDegrees, closeTo(15.0, 0.0001));
    expect(layer.opacity, closeTo(0.5, 0.0001));
  });

  test('EngineLayerSnapshot rejects non-finite transform values', () {
    expect(
      () => EngineLayerSnapshot.fromMethodChannelMap(<String, Object>{
        'compositionId': 1,
        'id': 10,
        'order': 0,
        'kind': EngineLayerKind.raster.value,
        'name': 'Layer 10',
        'labelSlot': 0,
        'visible': true,
        'locked': false,
        'fxCount': 0,
        'sourceCompositionId': 0,
        'startFrame': 0,
        'endFrameExclusive': 120,
        'anchorX': double.nan,
        'anchorY': 360.0,
        'positionX': 0.0,
        'positionY': 0.0,
        'scaleX': 1.0,
        'scaleY': 1.0,
        'rotationDegrees': 0.0,
        'opacity': 1.0,
      }),
      throwsA(isA<FormatException>()),
    );
  });
}
