import 'dart:typed_data';

import 'binary/binary_writer.dart';

const int enginePointerEventVersion2 = 2;
const int enginePointerEventWireSizeV2 = 72;
const int engineInputBatchMagicV2 = 0x32545049; // "IPT2" in little-endian bytes
const int engineInputBatchVersion2 = 2;
const int enginePointerInputFlagHasOrientationRadians = 1 << 0;
const int enginePointerInputFlagHasTiltRadians = 1 << 1;

enum EnginePointerEventType {
  down(0),
  move(1),
  up(2),
  cancel(3),
  hover(4);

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
  engineOutputPixels(1),
  layerLocalPixels(2);

  const EnginePointerCoordinateSpace(this.value);
  final int value;
}

class EnginePointerEvent {
  final EnginePointerEventType type;
  final EnginePointerKind kind;
  final EnginePointerCoordinateSpace coordinateSpace;
  final int pointerId;
  final double timestampSeconds;
  final double x;
  final double y;
  final double pressure;
  final double tiltX;
  final double tiltY;
  final double orientationRadians;
  final double tiltRadians;
  final int buttons;
  final int modifiers;
  final int inputFlags;

  const EnginePointerEvent({
    required this.type,
    required this.kind,
    this.coordinateSpace = EnginePointerCoordinateSpace.engineOutputPixels,
    this.pointerId = 0,
    this.timestampSeconds = 0.0,
    required this.x,
    required this.y,
    this.pressure = 1.0,
    this.tiltX = 0.0,
    this.tiltY = 0.0,
    this.orientationRadians = 0.0,
    this.tiltRadians = 0.0,
    this.buttons = 0,
    this.modifiers = 0,
    this.inputFlags = 0,
  });

  void writeTo(BinaryWriter writer) {
    writer.writeU32(enginePointerEventWireSizeV2);
    writer.writeU16(enginePointerEventVersion2);
    writer.writeU16(type.value);
    writer.writeU16(kind.value);
    writer.writeU16(coordinateSpace.value);
    writer.writeU32(0); // layout_padding0
    writer.writeI64(pointerId);
    writer.writeF64(timestampSeconds);
    writer.writeF32(x);
    writer.writeF32(y);
    writer.writeF32(pressure);
    writer.writeF32(tiltX);
    writer.writeF32(tiltY);
    writer.writeF32(orientationRadians);
    writer.writeF32(tiltRadians);
    writer.writeU32(buttons);
    writer.writeU32(modifiers);
    writer.writeU32(inputFlags);
  }
}

class EnginePointerInputBatchV2 {
  static Uint8List encode(Iterable<EnginePointerEvent> events) {
    final list = events is List<EnginePointerEvent>
        ? events
        : events.toList(growable: false);
    final writer = BinaryWriter()
      ..writeU32(engineInputBatchMagicV2)
      ..writeU16(engineInputBatchVersion2)
      ..writeU16(enginePointerEventWireSizeV2)
      ..writeU32(list.length);
    for (final event in list) {
      event.writeTo(writer);
    }
    return writer.toBytes();
  }
}
