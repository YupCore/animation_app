import 'package:animation_app/shared/engine/engine_frame_library.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:flutter_test/flutter_test.dart';

EngineLayerSnapshot _rasterLayer({
  required int compositionId,
  required int id,
  required int order,
  required String name,
}) {
  return EngineLayerSnapshot(
    compositionId: compositionId,
    id: id,
    order: order,
    kind: EngineLayerKind.raster,
    name: name,
    visible: true,
    locked: false,
    labelSlot: 0,
    fxCount: 0,
    blendMode: EngineLayerBlendMode.normal,
    sourceCompositionId: 0,
    startFrame: 0,
    endFrameExclusive: 240,
  );
}

EngineExposureSpanSnapshot _exposure({
  required int layerId,
  required int start,
  required int length,
  required int drawingId,
  bool isBlank = false,
}) {
  return EngineExposureSpanSnapshot(
    compositionId: 1,
    layerId: layerId,
    start: start,
    length: length,
    drawingId: drawingId,
    isBlank: isBlank,
  );
}
EngineProjectSnapshot _project() {
  return EngineProjectSnapshot(
    defaultCompositionId: 1,
    activeCompositionId: 1,
    compositions: const [
      EngineCompositionSnapshot(
        id: 1,
        name: 'c',
        width: 100,
        height: 100,
        fpsNumerator: 24,
        fpsDenominator: 1,
        durationFrames: 240,
        backgroundR: 0,
        backgroundG: 0,
        backgroundB: 0,
        backgroundA: 0,
      ),
    ],
  );
}

void main() {
  test('cels are numbered per paint layer, not globally', () {
    // Two paint layers. Layer A (order 0) gets payloadIds 10, 11.
    // Layer B (order 1) gets payloadIds 20, 21. Old code would label them
    // 0000, 0001, 0002, 0003 globally. New code labels each layer 0000, 0001.
    final layerA = _rasterLayer(compositionId: 1, id: 10, order: 0, name: 'A');
    final layerB = _rasterLayer(compositionId: 1, id: 11, order: 1, name: 'B');

    final layers = <int, EngineCompositionLayerList>{
      1: EngineCompositionLayerList(
        compositionId: 1,
        activeLayerId: 10,
        layers: [layerA, layerB],
      ),
    };

    final timelines = <int, EngineCompositionTimelineSnapshot>{
      1: EngineCompositionTimelineSnapshot(
        compositionId: 1,
        activeLayerId: 10,
        activeFrame: 0,
        durationFrames: 240,
        fpsNumerator: 24,
        fpsDenominator: 1,
        rasterLayers: [
          EngineRasterLayerTimelineSnapshot(
            compositionId: 1,
            layerId: 10,
            exposures: const [
              EngineExposureSpanSnapshot(
                compositionId: 1,
                layerId: 10,
                start: 0,
                length: 6,
                drawingId: 10,
                isBlank: false,
              ),
              EngineExposureSpanSnapshot(
                compositionId: 1,
                layerId: 10,
                start: 6,
                length: 6,
                drawingId: 11,
                isBlank: false,
              ),
            ],
            creationMode: EngineExposureCreationMode.holdUntilNext,
            fixedExposureLength: 1,
            preBehavior: EnginePrePostBehavior.hold,
            postBehavior: EnginePrePostBehavior.hold,
          ),
          EngineRasterLayerTimelineSnapshot(
            compositionId: 1,
            layerId: 11,
            exposures: const [
              EngineExposureSpanSnapshot(
                compositionId: 1,
                layerId: 11,
                start: 0,
                length: 6,
                drawingId: 20,
                isBlank: false,
              ),
              EngineExposureSpanSnapshot(
                compositionId: 1,
                layerId: 11,
                start: 6,
                length: 6,
                drawingId: 21,
                isBlank: false,
              ),
            ],
            creationMode: EngineExposureCreationMode.holdUntilNext,
            fixedExposureLength: 1,
            preBehavior: EnginePrePostBehavior.hold,
            postBehavior: EnginePrePostBehavior.hold,
          ),
        ],
      ),
    };

    final snapshot = EngineFrameLibrarySnapshot.build(
      project: _project(),
      payloads: const [
        EngineFrameLibraryPayload(payloadId: 10, width: 1, height: 1),
        EngineFrameLibraryPayload(payloadId: 11, width: 1, height: 1),
        EngineFrameLibraryPayload(payloadId: 20, width: 1, height: 1),
        EngineFrameLibraryPayload(payloadId: 21, width: 1, height: 1),
      ],
      layersByCompositionId: layers,
      timelinesByCompositionId: timelines,
    );

    expect(snapshot.labelForPayload(10), '0000');
    expect(snapshot.labelForPayload(11), '0001');
    expect(snapshot.labelForPayload(20), '0000');
    expect(snapshot.labelForPayload(21), '0001');
  });
}
