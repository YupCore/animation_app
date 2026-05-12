import 'package:animation_app/shared/engine/engine_input.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test('pointer batch payload layout matches C ABI v1', () {
    const event = EnginePointerEvent(
      type: EnginePointerEventType.move,
      kind: EnginePointerKind.stylus,
      coordinateSpace: EnginePointerCoordinateSpace.engineOutputPixels,
      pointerId: 42,
      timestampSeconds: 1.5,
      x: 10.0,
      y: 20.0,
      pressure: 0.5,
      tiltX: -15.0,
      tiltY: 30.0,
      buttons: 5,
      modifiers: 3,
    );

    final payload = EnginePointerInputBatchV1.encode([event]);
    expect(payload.length, 12 + enginePointerEventWireSizeV1);

    expect(payload, <int>[
      0x49, 0x50, 0x54, 0x31, // magic "IPT1"
      0x01, 0x00, // batch version
      0x40, 0x00, // event size (64)
      0x01, 0x00, 0x00, 0x00, // event count

      0x40, 0x00, 0x00, 0x00, // event.size
      0x01, 0x00, // event.version
      0x00, 0x00, // reserved0
      0x01, 0x00, // phase move
      0x02, 0x00, // kind stylus
      0x01, 0x00, // coordinateSpace engineOutputPixels
      0x00, 0x00, // reserved1
      0x2A, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, // pointerId 42
      0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xF8, 0x3F, // timestamp 1.5
      0x00, 0x00, 0x20, 0x41, // x 10.0
      0x00, 0x00, 0xA0, 0x41, // y 20.0
      0x00, 0x00, 0x00, 0x3F, // pressure 0.5
      0x00, 0x00, 0x70, 0xC1, // tiltX -15.0
      0x00, 0x00, 0xF0, 0x41, // tiltY 30.0
      0x05, 0x00, 0x00, 0x00, // buttons
      0x03, 0x00, 0x00, 0x00, // modifiers
      0x00, 0x00, 0x00, 0x00, // reserved2
    ]);
  });

  test('pointer event defaults to canvas/document coordinate space', () {
    const event = EnginePointerEvent(
      type: EnginePointerEventType.down,
      kind: EnginePointerKind.mouse,
      x: 12,
      y: 34,
    );

    expect(
      event.coordinateSpace,
      EnginePointerCoordinateSpace.canvasDocumentPixels,
    );
  });
}
