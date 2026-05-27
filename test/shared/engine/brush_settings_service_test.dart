import 'package:animation_app/shared/engine/binary/binary_reader.dart';
import 'package:animation_app/shared/engine/binary/binary_writer.dart';
import 'package:animation_app/shared/engine/brush_settings_service.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test('BrushAssetPreview decodes static and animated metadata', () {
    final writer = BinaryWriter()
      ..writeU32(1)
      ..writeStringUtf8('file:///tip.gih')
      ..writeStringUtf8('Tip')
      ..writeU32(32)
      ..writeU32(16)
      ..writeU32(2)
      ..writeU32(2)
      ..writeU32(1)
      ..writeU32(2);
    for (var frame = 0; frame < 2; frame += 1) {
      writer
        ..writeU32(2)
        ..writeU32(1)
        ..writeList(<int>[frame, 0, 0, 255, 0, frame, 0, 255], writer.writeU8);
    }

    final preview = BrushAssetPreview.readFrom(BinaryReader(writer.toBytes()));

    expect(preview.uri, 'file:///tip.gih');
    expect(preview.name, 'Tip');
    expect(preview.width, 32);
    expect(preview.height, 16);
    expect(preview.layerCount, 2);
    expect(preview.previewFrameCount, 2);
    expect(preview.selectionMode, 1);
    expect(preview.frames, hasLength(2));
    expect(preview.frames.first.width, 2);
    expect(preview.frames.first.rgba8, hasLength(8));
  });
}
