import 'package:animation_app/features/timeline/domain/timeline_range_editing.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test('layer range clamp preserves exposure content bounds', () {
    final range = clampTimelineLayerFrameRange(
      startFrame: 8,
      endFrameExclusive: 18,
      durationFrames: 60,
      exposures: [
        _exposure(start: 4, length: 3, drawingId: 1),
        _exposure(start: 20, length: 2, drawingId: 0, isBlank: true),
      ],
    );

    expect(range.startFrame, 4);
    expect(range.endFrameExclusive, 22);
  });

  test('exposure range clamp stops at neighboring exposure boundaries', () {
    final exposure = _exposure(start: 8, length: 4, drawingId: 2);
    final range = clampTimelineExposureFrameRange(
      exposure: exposure,
      exposures: [
        _exposure(start: 0, length: 4, drawingId: 1),
        exposure,
        _exposure(start: 16, length: 4, drawingId: 3),
      ],
      layerStart: 0,
      layerEnd: 24,
      startFrame: 2,
      endFrameExclusive: 18,
    );

    expect(range.startFrame, 4);
    expect(range.endFrameExclusive, 16);
  });
}

EngineExposureSpanSnapshot _exposure({
  int start = 0,
  required int length,
  required int drawingId,
  bool isBlank = false,
}) {
  return EngineExposureSpanSnapshot(
    compositionId: 1,
    layerId: 10,
    start: start,
    length: length,
    drawingId: isBlank ? 0 : drawingId,
    isBlank: isBlank,
  );
}
