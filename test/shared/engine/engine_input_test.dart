import 'package:animation_app/shared/engine/engine_input.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test('pointer payload defaults to canvas/document coordinate space', () {
    const event = EnginePointerEvent(
      type: EnginePointerEventType.down,
      kind: EnginePointerKind.mouse,
      x: 12,
      y: 34,
    );

    final payload = event.toMap();
    expect(payload['coordinateSpace'], 0);
  });

  test('pointer payload can mark engine output coordinate space', () {
    const event = EnginePointerEvent(
      type: EnginePointerEventType.move,
      kind: EnginePointerKind.stylus,
      coordinateSpace: EnginePointerCoordinateSpace.engineOutputPixels,
      x: 1,
      y: 2,
    );

    final payload = event.toMap();
    expect(payload['coordinateSpace'], 1);
  });
}
