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
      'blendMode': EngineLayerBlendMode.multiply.value,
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
    expect(layer.blendMode, EngineLayerBlendMode.multiply);
  });

  test('EngineLayerSnapshot parses mask summary fields', () {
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
      'maskCount': 2,
      'isMaskSource': true,
      'maskTargetLayerId': 21,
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

    expect(layer.maskCount, 2);
    expect(layer.isMaskSource, isTrue);
    expect(layer.maskTargetLayerId, 21);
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

  test('EngineLayerSnapshot parses media layer fields', () {
    final layer = EngineLayerSnapshot.fromMethodChannelMap(<String, Object>{
      'compositionId': 1,
      'id': 11,
      'order': 1,
      'kind': EngineLayerKind.media.value,
      'name': 'Shot 010',
      'labelSlot': 2,
      'visible': true,
      'locked': true,
      'fxCount': 1,
      'sourceCompositionId': 0,
      'mediaSourceType': EngineMediaSourceType.video.value,
      'mediaWidth': 1920,
      'mediaHeight': 1080,
      'mediaDurationFrames': 240,
      'mediaFpsNumerator': 30000,
      'mediaFpsDenominator': 1001,
      'mediaResolved': false,
      'mediaMissing': true,
      'startFrame': 5,
      'endFrameExclusive': 85,
      'anchorX': 960.0,
      'anchorY': 540.0,
      'positionX': 0.0,
      'positionY': 0.0,
      'scaleX': 1.0,
      'scaleY': 1.0,
      'rotationDegrees': 0.0,
      'opacity': 0.75,
    });

    expect(layer.kind, EngineLayerKind.media);
    expect(layer.mediaSourceType, EngineMediaSourceType.video);
    expect(layer.mediaWidth, 1920);
    expect(layer.mediaHeight, 1080);
    expect(layer.mediaDurationFrames, 240);
    expect(layer.mediaFpsNumerator, 30000);
    expect(layer.mediaFpsDenominator, 1001);
    expect(layer.mediaResolved, isFalse);
    expect(layer.mediaMissing, isTrue);
  });

  test('EngineLayerSnapshot rejects stale legacy layer kind values', () {
    expect(
      () => EngineLayerSnapshot.fromMethodChannelMap(<String, Object>{
        'compositionId': 1,
        'id': 10,
        'order': 0,
        'kind': 255,
        'name': 'Invalid Layer',
        'labelSlot': 0,
        'visible': true,
        'locked': false,
        'fxCount': 0,
        'sourceCompositionId': 0,
        'startFrame': 0,
        'endFrameExclusive': 120,
        'anchorX': 0.0,
        'anchorY': 0.0,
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

  test('EngineLayerMaskSlotSnapshot parses slot payloads', () {
    final slot =
        EngineLayerMaskSlotSnapshot.fromMethodChannelMap(<String, Object>{
          'compositionId': 1,
          'targetLayerId': 21,
          'slotId': 41,
          'order': 0,
          'sourceLayerId': 10,
          'enabled': true,
          'inverted': false,
          'mode': 6,
          'opacity': 0.65,
          'featherRadius': 12.0,
        });

    expect(slot.compositionId, 1);
    expect(slot.targetLayerId, 21);
    expect(slot.slotId, 41);
    expect(slot.order, 0);
    expect(slot.sourceLayerId, 10);
    expect(slot.enabled, isTrue);
    expect(slot.inverted, isFalse);
    expect(slot.mode, EngineLayerMaskMode.difference);
    expect(slot.effectiveMode, EngineLayerMaskMode.difference);
    expect(slot.opacity, closeTo(0.65, 0.0001));
    expect(slot.featherRadius, closeTo(12.0, 0.0001));
  });

  test('EngineLayerMaskSlotSnapshot rejects malformed payloads', () {
    expect(
      () => EngineLayerMaskSlotSnapshot.fromMethodChannelMap(<String, Object>{
        'compositionId': 1,
        'targetLayerId': 21,
        'slotId': 0,
        'order': 0,
        'sourceLayerId': 0,
        'enabled': true,
        'inverted': false,
        'mode': 99,
        'opacity': 0.65,
        'featherRadius': 12.0,
      }),
      throwsA(isA<FormatException>()),
    );
  });

  test('EngineLayerKind fromValue accepts solid (5)', () {
    expect(EngineLayerKind.fromValue(5), EngineLayerKind.solid);
    expect(EngineLayerKind.solid.value, 5);
  });

  test('EngineLayerSnapshot parses solid color fields when present', () {
    final layer = EngineLayerSnapshot.fromMethodChannelMap(<String, Object>{
      'compositionId': 1,
      'id': 10,
      'order': 0,
      'kind': EngineLayerKind.solid.value,
      'name': 'Solid 10',
      'labelSlot': 0,
      'visible': true,
      'locked': false,
      'fxCount': 0,
      'sourceCompositionId': 0,
      'maskCount': 0,
      'isMaskSource': false,
      'maskTargetLayerId': 0,
      'startFrame': 0,
      'endFrameExclusive': 120,
      'anchorX': 640.0,
      'anchorY': 360.0,
      'positionX': 0.0,
      'positionY': 0.0,
      'scaleX': 1.0,
      'scaleY': 1.0,
      'rotationDegrees': 0.0,
      'opacity': 1.0,
      'hasSolidColor': true,
      'solidR': 0.5,
      'solidG': 0.25,
      'solidB': 0.125,
      'solidA': 1.0,
    });
    expect(layer.kind, EngineLayerKind.solid);
    expect(layer.solidR, closeTo(0.5, 0.0001));
    expect(layer.solidG, closeTo(0.25, 0.0001));
    expect(layer.solidB, closeTo(0.125, 0.0001));
    expect(layer.solidA, closeTo(1.0, 0.0001));
  });

  test('EngineLayerSnapshot defaults solid fields to opaque white when absent', () {
    final layer = EngineLayerSnapshot.fromMethodChannelMap(<String, Object>{
      'compositionId': 1,
      'id': 11,
      'order': 0,
      'kind': EngineLayerKind.raster.value,
      'name': 'Layer 11',
      'labelSlot': 0,
      'visible': true,
      'locked': false,
      'fxCount': 0,
      'sourceCompositionId': 0,
      'maskCount': 0,
      'isMaskSource': false,
      'maskTargetLayerId': 0,
      'startFrame': 0,
      'endFrameExclusive': 120,
      'anchorX': 0.0,
      'anchorY': 0.0,
      'positionX': 0.0,
      'positionY': 0.0,
      'scaleX': 1.0,
      'scaleY': 1.0,
      'rotationDegrees': 0.0,
      'opacity': 1.0,
    });
    expect(layer.solidR, 1.0);
    expect(layer.solidG, 1.0);
    expect(layer.solidB, 1.0);
    expect(layer.solidA, 1.0);
  });
}
