enum EnginePointerEventType {
  down(0),
  move(1),
  up(2),
  cancel(3);

  const EnginePointerEventType(this.value);
  final int value;
}

enum EnginePointerKind {
  touch(0),
  mouse(1),
  stylus(2);

  const EnginePointerKind(this.value);
  final int value;
}

enum EnginePointerCoordinateSpace {
  canvasDocumentPixels(0),
  engineOutputPixels(1);

  const EnginePointerCoordinateSpace(this.value);
  final int value;
}

class EnginePointerEvent {
  final EnginePointerEventType type;
  final EnginePointerKind kind;
  final EnginePointerCoordinateSpace coordinateSpace;
  final double x;
  final double y;
  final double pressure;
  final double tiltX;
  final double tiltY;
  final int button;

  const EnginePointerEvent({
    required this.type,
    required this.kind,
    this.coordinateSpace = EnginePointerCoordinateSpace.canvasDocumentPixels,
    required this.x,
    required this.y,
    this.pressure = 1.0,
    this.tiltX = 0.0,
    this.tiltY = 0.0,
    this.button = 0,
  });

  Map<String, Object> toMap() => {
    'type': type.value,
    'kind': kind.value,
    'coordinateSpace': coordinateSpace.value,
    'x': x,
    'y': y,
    'pressure': pressure,
    'tiltX': tiltX,
    'tiltY': tiltY,
    'button': button,
  };
}
