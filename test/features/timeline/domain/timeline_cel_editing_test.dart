import 'package:animation_app/features/timeline/domain/timeline_cel_editing.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  group('sortTimelineCels', () {
    test('orders by timeline layer index then start frame', () {
      final layers = _layers([_layer(id: 10), _layer(id: 20), _layer(id: 30)]);
      final cels = [
        _cel(layerId: 30, start: 5),
        _cel(layerId: 10, start: 20),
        _cel(layerId: 20, start: 0),
        _cel(layerId: 10, start: 4),
      ];
      final sorted = sortTimelineCels(cels: cels, layers: layers);
      expect(sorted.map((c) => '${c.layerId}:${c.start}').toList(), [
        '10:4',
        '10:20',
        '20:0',
        '30:5',
      ]);
    });

    test('layers not in the timeline list sort to the end', () {
      final layers = _layers([_layer(id: 10)]);
      final cels = [_cel(layerId: 99, start: 0), _cel(layerId: 10, start: 0)];
      final sorted = sortTimelineCels(cels: cels, layers: layers);
      expect(sorted.first.layerId, 10);
      expect(sorted.last.layerId, 99);
    });

    test('returns an unmodifiable view', () {
      final sorted = sortTimelineCels(
        cels: [_cel(layerId: 10, start: 0)],
        layers: _layers([_layer(id: 10)]),
      );
      expect(
        () => sorted.add(_cel(layerId: 10, start: 1)),
        throwsUnsupportedError,
      );
    });
  });

  group('effectiveTimelineCelSelection', () {
    test('uses the explicit selection when one is present', () {
      final selected = {_cel(layerId: 10, start: 0, length: 4)};
      final result = effectiveTimelineCelSelection(
        selectedCels: selected,
        activeLayerId: 99,
        activeFrame: 0,
        timelinesByLayerId: const {},
        layers: _layers([_layer(id: 10)]),
      );
      expect(result.length, 1);
      expect(result.first.layerId, 10);
    });

    test('falls back to the playhead exposure on the active layer', () {
      final timelines = {
        10: _timeline(
          exposures: [
            _exposure(layerId: 10, start: 0, length: 4, drawingId: 1),
            _exposure(layerId: 10, start: 6, length: 2, drawingId: 2),
          ],
        ),
      };
      final result = effectiveTimelineCelSelection(
        selectedCels: const {},
        activeLayerId: 10,
        activeFrame: 7,
        timelinesByLayerId: timelines,
        layers: _layers([_layer(id: 10)]),
      );
      expect(result, hasLength(1));
      expect(result.first.start, 6);
      expect(result.first.length, 2);
    });

    test('returns empty when no selection and no playhead exposure', () {
      final result = effectiveTimelineCelSelection(
        selectedCels: const {},
        activeLayerId: 0,
        activeFrame: 0,
        timelinesByLayerId: const {},
        layers: const [],
      );
      expect(result, isEmpty);
    });
  });

  group('timelineCelClipboardAnchorLayerId', () {
    test('prefers the active layer if any cel already lives there', () {
      final cels = {_cel(layerId: 10, start: 0), _cel(layerId: 20, start: 0)};
      final anchor = timelineCelClipboardAnchorLayerId(
        cels: cels,
        activeLayerId: 20,
        layers: _layers([_layer(id: 10), _layer(id: 20)]),
      );
      expect(anchor, 20);
    });

    test('falls back to the top sorted cel otherwise', () {
      final cels = {_cel(layerId: 30, start: 0), _cel(layerId: 10, start: 0)};
      final anchor = timelineCelClipboardAnchorLayerId(
        cels: cels,
        activeLayerId: 99,
        layers: _layers([_layer(id: 10), _layer(id: 30)]),
      );
      expect(anchor, 10);
    });
  });

  group('moveFrameDeltas', () {
    test('yields preferred then walks toward zero', () {
      expect(moveFrameDeltas(3).toList(), [3, 2, 1, 0]);
      expect(moveFrameDeltas(-2).toList(), [-2, -1, 0]);
      expect(moveFrameDeltas(0).toList(), [0]);
    });
  });

  group('nearbyFrameDeltas', () {
    test('yields preferred first then expands outward by distance', () {
      final result = nearbyFrameDeltas(
        preferred: 2,
        durationFrames: 3,
      ).toList();
      expect(result.first, 2);
      expect(result, contains(1));
      expect(result, contains(3));
      expect(result, contains(0));
      expect(result, contains(4));
    });

    test('length is 1 + 2 * (durationFrames + 1)', () {
      // For durationFrames=2, limit=3, walk yields 1 + 2*3 = 7 values:
      // 0, -1, 1, -2, 2, -3, 3.
      expect(nearbyFrameDeltas(preferred: 0, durationFrames: 2).length, 7);
    });
  });

  group('buildTimelineDeleteSpans', () {
    test('preserves source layer/start/length/payloadId and zeroes target', () {
      final cels = [_cel(layerId: 10, start: 4, length: 2, drawingId: 17)];
      final spans = buildTimelineDeleteSpans(cels: cels);
      expect(spans, hasLength(1));
      expect(spans.single.sourceLayerId, 10);
      expect(spans.single.sourceStartFrame, 4);
      expect(spans.single.sourceLength, 2);
      expect(spans.single.drawingId, 17);
      expect(spans.single.targetLayerId, 0);
      expect(spans.single.targetStartFrame, 0);
      expect(spans.single.targetLength, 2);
    });

    test('one span per cel', () {
      final cels = [
        _cel(layerId: 10, start: 0, length: 2, drawingId: 1),
        _cel(layerId: 20, start: 4, length: 2, drawingId: 2),
        _cel(layerId: 30, start: 8, length: 2, drawingId: 3),
      ];
      final spans = buildTimelineDeleteSpans(cels: cels);
      expect(spans, hasLength(3));
    });
  });

  group('buildTimelineTargetSpans', () {
    test('drops when source layer is missing', () {
      final spans = buildTimelineTargetSpans(
        cels: [_cel(layerId: 99, start: 0, length: 2)],
        frameDelta: 0,
        layerDelta: 0,
        layers: _layers([_layer(id: 10)]),
      );
      expect(spans, isEmpty);
    });

    test('drops when target layer is not raster', () {
      final layers = _layers([
        _layer(id: 10, kind: EngineLayerKind.raster),
        _layer(id: 20, kind: EngineLayerKind.composition),
      ]);
      final spans = buildTimelineTargetSpans(
        cels: [_cel(layerId: 10, start: 0, length: 2)],
        frameDelta: 0,
        layerDelta: 1,
        layers: layers,
      );
      expect(spans, isEmpty);
    });

    test('drops when target range falls outside the target layer', () {
      final layers = _layers([
        _layer(
          id: 10,
          kind: EngineLayerKind.raster,
          startFrame: 0,
          endFrameExclusive: 10,
        ),
        _layer(
          id: 20,
          kind: EngineLayerKind.raster,
          startFrame: 0,
          endFrameExclusive: 10,
        ),
      ]);
      final spans = buildTimelineTargetSpans(
        cels: [_cel(layerId: 10, start: 8, length: 4)],
        frameDelta: 0,
        layerDelta: 1,
        layers: layers,
      );
      expect(spans, isEmpty);
    });

    test('moves cels across layers with the requested deltas', () {
      final layers = _layers([
        _layer(id: 10, kind: EngineLayerKind.raster),
        _layer(id: 20, kind: EngineLayerKind.raster),
      ]);
      final spans = buildTimelineTargetSpans(
        cels: [_cel(layerId: 10, start: 2, length: 3)],
        frameDelta: 5,
        layerDelta: 1,
        layers: layers,
      );
      expect(spans, hasLength(1));
      expect(spans.single.sourceLayerId, 10);
      expect(spans.single.sourceStartFrame, 2);
      expect(spans.single.targetLayerId, 20);
      expect(spans.single.targetStartFrame, 7);
      expect(spans.single.targetLength, 3);
    });
  });

  group('timelineCelTargetsFit', () {
    test('returns false when any target span overlaps an exposure', () {
      final spans = [
        _span(targetLayerId: 10, targetStartFrame: 4, targetLength: 3),
      ];
      final timelines = {
        10: _timeline(
          exposures: [
            _exposure(layerId: 10, start: 5, length: 2, drawingId: 1),
          ],
        ),
      };
      expect(
        timelineCelTargetsFit(
          spans: spans,
          ignoredSources: const {},
          timelinesByLayerId: timelines,
        ),
        isFalse,
      );
    });

    test('returns true when exposures are out of the target range', () {
      final spans = [
        _span(targetLayerId: 10, targetStartFrame: 0, targetLength: 2),
      ];
      final timelines = {
        10: _timeline(
          exposures: [
            _exposure(layerId: 10, start: 4, length: 2, drawingId: 1),
          ],
        ),
      };
      expect(
        timelineCelTargetsFit(
          spans: spans,
          ignoredSources: const {},
          timelinesByLayerId: timelines,
        ),
        isTrue,
      );
    });

    test('ignores exposures that match a caller-supplied source', () {
      final spans = [
        _span(targetLayerId: 10, targetStartFrame: 4, targetLength: 3),
      ];
      final timelines = {
        10: _timeline(
          exposures: [
            _exposure(layerId: 10, start: 4, length: 3, drawingId: 7),
          ],
        ),
      };
      final ignored = {
        const TimelineCelSelection(
          compositionId: 0,
          layerId: 10,
          start: 4,
          length: 3,
          payloadId: 7,
          isBlank: false,
        ),
      };
      expect(
        timelineCelTargetsFit(
          spans: spans,
          ignoredSources: ignored,
          timelinesByLayerId: timelines,
        ),
        isTrue,
      );
    });
  });

  group('buildTimelinePasteSpans', () {
    test(
      'keeps relative layer and frame offsets from the clipboard anchor',
      () {
        // Three layers. Clipboard has cels on layers 10 (anchor) and 20.
        // Paste onto active layer 20 at frame 14. layerDelta = 1 - 0 = 1,
        // so cels move down one layer. The anchor cel maps to frame 14, the
        // other cel maps to frame 14 + (8 - 4) = 18.
        final layers = _layers([
          _layer(id: 10, kind: EngineLayerKind.raster),
          _layer(id: 20, kind: EngineLayerKind.raster),
          _layer(id: 30, kind: EngineLayerKind.raster),
        ]);
        final clipboard = [
          _cel(layerId: 10, start: 4, length: 2, drawingId: 1),
          _cel(layerId: 20, start: 8, length: 2, drawingId: 2),
        ];
        final timelines = {
          20: _timeline(exposures: const []),
          30: _timeline(exposures: const []),
        };
        final spans = buildTimelinePasteSpans(
          clipboard: clipboard,
          clipboardAnchorLayerId: 10,
          activeLayerId: 20,
          targetFrame: 14,
          durationFrames: 30,
          layers: layers,
          timelinesByLayerId: timelines,
        );
        expect(spans, hasLength(2));
        final bySourceLayer = {
          for (final span in spans) span.sourceLayerId: span,
        };
        expect(bySourceLayer[10]!.targetLayerId, 20);
        expect(bySourceLayer[10]!.targetStartFrame, 14);
        expect(bySourceLayer[20]!.targetLayerId, 30);
        expect(bySourceLayer[20]!.targetStartFrame, 18);
      },
    );

    test('returns empty when clipboard is empty', () {
      expect(
        buildTimelinePasteSpans(
          clipboard: const [],
          clipboardAnchorLayerId: 0,
          activeLayerId: 10,
          targetFrame: 5,
          durationFrames: 30,
          layers: _layers([_layer(id: 10)]),
          timelinesByLayerId: const {},
        ),
        isEmpty,
      );
    });

    test('searches nearby frames when initial target collides', () {
      // Single exposure at 8..10 with a different drawingId. Pasting the
      // source at start 5 (length 2) onto target frame 8 collides. Walk
      // order from preferred delta 3 is 3, 2, 4, 1, 5, 0, 6, ... The
      // first non-colliding candidate is delta=1, target frame 6.
      final layers = _layers([_layer(id: 10, kind: EngineLayerKind.raster)]);
      final clipboard = [_cel(layerId: 10, start: 5, length: 2, drawingId: 1)];
      final timelines = {
        10: _timeline(
          exposures: [
            _exposure(layerId: 10, start: 8, length: 2, drawingId: 99),
          ],
        ),
      };
      final spans = buildTimelinePasteSpans(
        clipboard: clipboard,
        clipboardAnchorLayerId: 10,
        activeLayerId: 10,
        targetFrame: 8,
        durationFrames: 30,
        layers: layers,
        timelinesByLayerId: timelines,
      );
      expect(spans, hasLength(1));
      expect(spans.single.targetStartFrame, 6);
    });

    test('returns empty when the entire composition is covered', () {
      // One exposure fills the whole composition so no nearby frame fits.
      final layers = _layers([
        _layer(
          id: 10,
          kind: EngineLayerKind.raster,
          startFrame: 0,
          endFrameExclusive: 20,
        ),
      ]);
      final clipboard = [_cel(layerId: 10, start: 5, length: 2, drawingId: 1)];
      final timelines = {
        10: _timeline(
          exposures: [
            _exposure(layerId: 10, start: 0, length: 20, drawingId: 99),
          ],
        ),
      };
      final spans = buildTimelinePasteSpans(
        clipboard: clipboard,
        clipboardAnchorLayerId: 10,
        activeLayerId: 10,
        targetFrame: 5,
        durationFrames: 20,
        layers: layers,
        timelinesByLayerId: timelines,
      );
      expect(spans, isEmpty);
    });
  });

  group('buildTimelineMoveSpans', () {
    test('ignores collision with the moving source spans', () {
      // Active layer 10 has an exposure at frame 5..7 with drawingId 1.
      // The user selects that exact exposure and moves it by +1. The
      // matching exposure must be ignored so the move can land at frame 6.
      final layers = _layers([_layer(id: 10, kind: EngineLayerKind.raster)]);
      final selected = {
        const TimelineCelSelection(
          compositionId: 0,
          layerId: 10,
          start: 5,
          length: 2,
          payloadId: 1,
          isBlank: false,
        ),
      };
      final timelines = {
        10: _timeline(
          exposures: [
            _exposure(layerId: 10, start: 5, length: 2, drawingId: 1),
          ],
        ),
      };
      final spans = buildTimelineMoveSpans(
        cels: selected,
        frameDelta: 1,
        layerDelta: 0,
        layers: layers,
        timelinesByLayerId: timelines,
      );
      expect(spans, hasLength(1));
      expect(spans.single.targetStartFrame, 6);
    });

    test('refuses non-raster target layer', () {
      final layers = _layers([
        _layer(id: 10, kind: EngineLayerKind.raster),
        _layer(id: 20, kind: EngineLayerKind.composition),
      ]);
      final selected = {_cel(layerId: 10, start: 0, length: 2)};
      expect(
        buildTimelineMoveSpans(
          cels: selected,
          frameDelta: 0,
          layerDelta: 1,
          layers: layers,
          timelinesByLayerId: const {},
        ),
        isEmpty,
      );
    });

    test('refuses out-of-layer frame range', () {
      final layers = _layers([
        _layer(
          id: 10,
          kind: EngineLayerKind.raster,
          startFrame: 0,
          endFrameExclusive: 5,
        ),
      ]);
      final selected = {_cel(layerId: 10, start: 3, length: 2)};
      expect(
        buildTimelineMoveSpans(
          cels: selected,
          frameDelta: 5,
          layerDelta: 0,
          layers: layers,
          timelinesByLayerId: const {},
        ),
        isEmpty,
      );
    });

    test('settles on a nearby frame when the preferred target collides', () {
      // Selected cel at frame 0 (length 2). Move by +3 would land at frame 3
      // which collides with an exposure at 3..5. Walk order from preferred
      // 3 is 3, 2, 4, 1, ... At delta=2 the target is frame 2, range 2-4,
      // which still overlaps the exposure 3-5 (2<5 && 4>3). At delta=4 the
      // target is frame 4, range 4-6, also overlapping (4<5 && 6>3). At
      // delta=1 the target is frame 1, range 1-3, no overlap with 3-5
      // (1<5 && 3>3 is false). So the first fit is at frame 1.
      final layers = _layers([_layer(id: 10, kind: EngineLayerKind.raster)]);
      final selected = {_cel(layerId: 10, start: 0, length: 2, drawingId: 1)};
      final timelines = {
        10: _timeline(
          exposures: [
            _exposure(layerId: 10, start: 3, length: 2, drawingId: 99),
          ],
        ),
      };
      final spans = buildTimelineMoveSpans(
        cels: selected,
        frameDelta: 3,
        layerDelta: 0,
        layers: layers,
        timelinesByLayerId: timelines,
      );
      expect(spans, hasLength(1));
      expect(spans.single.targetStartFrame, 1);
    });
  });

  group('timelineLayerIndexOf / timelineLayerAtIndex', () {
    test('returns index / null for out-of-bounds', () {
      final layers = _layers([_layer(id: 10), _layer(id: 20)]);
      expect(timelineLayerIndexOf(layerId: 20, layers: layers), 1);
      expect(timelineLayerIndexOf(layerId: 99, layers: layers), -1);
      expect(timelineLayerAtIndex(index: 0, layers: layers)!.id, 10);
      expect(timelineLayerAtIndex(index: 2, layers: layers), isNull);
      expect(timelineLayerAtIndex(index: -1, layers: layers), isNull);
    });
  });
}

List<EngineLayerSnapshot> _layers(List<EngineLayerSnapshot> layers) =>
    List<EngineLayerSnapshot>.unmodifiable(layers);

EngineLayerSnapshot _layer({
  required int id,
  EngineLayerKind kind = EngineLayerKind.raster,
  int startFrame = 0,
  int endFrameExclusive = 600,
}) {
  return EngineLayerSnapshot(
    compositionId: 0,
    id: id,
    order: 0,
    kind: kind,
    name: 'layer_$id',
    labelSlot: 0,
    visible: true,
    locked: false,
    fxCount: 0,
    sourceCompositionId: 0,
    startFrame: startFrame,
    endFrameExclusive: endFrameExclusive,
  );
}

TimelineCelSelection _cel({
  required int layerId,
  required int start,
  int length = 1,
  int drawingId = 0,
  bool isBlank = false,
}) {
  return TimelineCelSelection(
    compositionId: 0,
    layerId: layerId,
    start: start,
    length: length,
    payloadId: drawingId,
    isBlank: isBlank,
  );
}

EngineExposureSpanSnapshot _exposure({
  int layerId = 0,
  required int start,
  required int length,
  required int drawingId,
  bool isBlank = false,
}) {
  return EngineExposureSpanSnapshot(
    compositionId: 0,
    layerId: layerId,
    start: start,
    length: length,
    drawingId: drawingId,
    isBlank: isBlank,
  );
}

EngineRasterLayerTimelineSnapshot _timeline({
  List<EngineExposureSpanSnapshot> exposures = const [],
}) {
  return EngineRasterLayerTimelineSnapshot(
    compositionId: 0,
    layerId: 0,
    creationMode: EngineExposureCreationMode.holdUntilNext,
    fixedExposureLength: 1,
    preBehavior: EnginePrePostBehavior.none,
    postBehavior: EnginePrePostBehavior.none,
    exposures: exposures,
  );
}

EngineRasterCelEditSpan _span({
  required int targetLayerId,
  required int targetStartFrame,
  required int targetLength,
}) {
  return EngineRasterCelEditSpan(
    sourceLayerId: targetLayerId,
    sourceStartFrame: 0,
    sourceLength: targetLength,
    drawingId: 0,
    targetLayerId: targetLayerId,
    targetStartFrame: targetStartFrame,
    targetLength: targetLength,
  );
}
