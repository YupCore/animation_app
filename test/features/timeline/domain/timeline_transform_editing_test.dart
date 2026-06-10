import 'dart:math' as math;

import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_transform_editing.dart';
import 'package:animation_app/features/viewport/domain/viewport_transform_tool.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  group('timelineCelTransformFromEngineTransform', () {
    test(
      'converts rotation from radians to degrees and passes other fields',
      () {
        final transform = EngineTransformOverride(
          compositionId: 1,
          layerId: 2,
          targetKind: EngineTransformTargetKind.sourceInstance,
          sourceInstanceId: 3,
          anchorX: 0,
          anchorY: 0,
          positionX: 10,
          positionY: 20,
          scaleX: 1.5,
          scaleY: 0.5,
          rotationRadians: math.pi,
        );
        final cel = timelineCelTransformFromEngineTransform(transform);
        expect(cel.positionX, 10);
        expect(cel.positionY, 20);
        expect(cel.scaleX, 1.5);
        expect(cel.scaleY, 0.5);
        expect(cel.rotationDegrees, closeTo(180.0, 1e-9));
      },
    );

    test('maps a quarter-turn rotation to 90 degrees', () {
      final transform = EngineTransformOverride(
        compositionId: 1,
        layerId: 2,
        targetKind: EngineTransformTargetKind.sourceInstance,
        sourceInstanceId: 3,
        anchorX: 0,
        anchorY: 0,
        positionX: 0,
        positionY: 0,
        scaleX: 1,
        scaleY: 1,
        rotationRadians: math.pi / 2,
      );
      final cel = timelineCelTransformFromEngineTransform(transform);
      expect(cel.rotationDegrees, closeTo(90.0, 1e-9));
    });

    test('handles negative rotation by mapping to negative degrees', () {
      final transform = EngineTransformOverride(
        compositionId: 1,
        layerId: 2,
        targetKind: EngineTransformTargetKind.sourceInstance,
        sourceInstanceId: 3,
        anchorX: 0,
        anchorY: 0,
        positionX: 0,
        positionY: 0,
        scaleX: 1,
        scaleY: 1,
        rotationRadians: -math.pi / 4,
      );
      final cel = timelineCelTransformFromEngineTransform(transform);
      expect(cel.rotationDegrees, closeTo(-45.0, 1e-9));
    });
  });

  group('normalizeTimelineLayerProperties', () {
    test('clamps opacity above 1 down to 1', () {
      final props = const TimelineLayerProperties(
        anchorX: 0,
        anchorY: 0,
        positionX: 0,
        positionY: 0,
        scaleX: 1,
        scaleY: 1,
        rotationDegrees: 0,
        opacity: 2.5,
      );
      final normalized = normalizeTimelineLayerProperties(props);
      expect(normalized.opacity, 1.0);
    });

    test('clamps opacity below 0 up to 0', () {
      final props = const TimelineLayerProperties(
        anchorX: 0,
        anchorY: 0,
        positionX: 0,
        positionY: 0,
        scaleX: 1,
        scaleY: 1,
        rotationDegrees: 0,
        opacity: -0.5,
      );
      final normalized = normalizeTimelineLayerProperties(props);
      expect(normalized.opacity, 0.0);
    });

    test('keeps in-range opacity unchanged', () {
      final props = const TimelineLayerProperties(
        anchorX: 0.1,
        anchorY: 0.2,
        positionX: 5,
        positionY: -3,
        scaleX: 2,
        scaleY: 0.5,
        rotationDegrees: 45,
        opacity: 0.75,
      );
      final normalized = normalizeTimelineLayerProperties(props);
      expect(normalized.anchorX, 0.1);
      expect(normalized.anchorY, 0.2);
      expect(normalized.positionX, 5);
      expect(normalized.positionY, -3);
      expect(normalized.scaleX, 2);
      expect(normalized.scaleY, 0.5);
      expect(normalized.rotationDegrees, 45);
      expect(normalized.opacity, 0.75);
    });
  });

  group('normalizeTimelineCelTransform', () {
    test('passes every field through unchanged', () {
      const cel = TimelineCelTransform(
        positionX: 10,
        positionY: 20,
        scaleX: 1.25,
        scaleY: 0.75,
        rotationDegrees: 30,
      );
      final normalized = normalizeTimelineCelTransform(cel);
      expect(normalized, cel);
    });
  });

  group('defaultTimelineLayerAnchor', () {
    test('returns the layer anchor when no snapshot is provided', () {
      final layer = _layer(id: 1, anchorX: 7, anchorY: 9);
      final anchor = defaultTimelineLayerAnchor(
        layer: layer,
        projectSnapshot: null,
      );
      expect(anchor, (7.0, 9.0));
    });

    test(
      'returns the source composition center for nested composition layers',
      () {
        final layer = _compositionLayer(id: 1, sourceCompositionId: 5);
        final snapshot = _projectSnapshot([
          _composition(id: 4, width: 100, height: 200),
          _composition(id: 5, width: 320, height: 180),
        ]);
        final anchor = defaultTimelineLayerAnchor(
          layer: layer,
          projectSnapshot: snapshot,
        );
        expect(anchor, (160.0, 90.0));
      },
    );

    test('falls back to the layer composition center when no source match', () {
      final layer = _compositionLayer(
        id: 1,
        compositionId: 4,
        sourceCompositionId: 0,
      );
      final snapshot = _projectSnapshot([
        _composition(id: 4, width: 100, height: 200),
      ]);
      final anchor = defaultTimelineLayerAnchor(
        layer: layer,
        projectSnapshot: snapshot,
      );
      expect(anchor, (50.0, 100.0));
    });

    test(
      'returns the layer anchor when the composition is missing from the snapshot',
      () {
        final layer = _layer(
          id: 1,
          compositionId: 99,
          anchorX: 12,
          anchorY: 34,
        );
        final snapshot = _projectSnapshot([
          _composition(id: 4, width: 100, height: 200),
        ]);
        final anchor = defaultTimelineLayerAnchor(
          layer: layer,
          projectSnapshot: snapshot,
        );
        expect(anchor, (12.0, 34.0));
      },
    );
  });

  group('defaultTimelineLayerPropertiesForLayer', () {
    test('builds identity properties anchored at the composition center', () {
      final layer = _layer(
        id: 1,
        compositionId: 4,
        kind: EngineLayerKind.raster,
      );
      final snapshot = _projectSnapshot([
        _composition(id: 4, width: 400, height: 200),
      ]);
      final props = defaultTimelineLayerPropertiesForLayer(
        layer,
        projectSnapshot: snapshot,
      );
      expect(props.anchorX, 200);
      expect(props.anchorY, 100);
      expect(props.positionX, 0);
      expect(props.positionY, 0);
      expect(props.scaleX, 1);
      expect(props.scaleY, 1);
      expect(props.rotationDegrees, 0);
      expect(props.opacity, 1);
    });

    test(
      'uses the source composition center for nested composition layers',
      () {
        final layer = _compositionLayer(
          id: 1,
          compositionId: 4,
          sourceCompositionId: 5,
        );
        final snapshot = _projectSnapshot([
          _composition(id: 4, width: 100, height: 100),
          _composition(id: 5, width: 800, height: 400),
        ]);
        final props = defaultTimelineLayerPropertiesForLayer(
          layer,
          projectSnapshot: snapshot,
        );
        expect(props.anchorX, 400);
        expect(props.anchorY, 200);
      },
    );

    test('uses the layer anchor when no snapshot is provided', () {
      final layer = _layer(id: 1, anchorX: 11, anchorY: 22);
      final props = defaultTimelineLayerPropertiesForLayer(
        layer,
        projectSnapshot: null,
      );
      expect(props.anchorX, 11);
      expect(props.anchorY, 22);
      expect(props.opacity, 1);
    });
  });

  group('viewportTransformTargetForTimelineTarget', () {
    test('maps layer to layer', () {
      expect(
        viewportTransformTargetForTimelineTarget(TimelineTransformTarget.layer),
        ViewportTransformTarget.layer,
      );
    });

    test('maps cel to cel', () {
      expect(
        viewportTransformTargetForTimelineTarget(TimelineTransformTarget.cel),
        ViewportTransformTarget.cel,
      );
    });
  });

  group('capitalizeTimelineOperationLabel', () {
    test('capitalizes the first letter of a lowercase string', () {
      expect(
        capitalizeTimelineOperationLabel('cel transform preview'),
        'Cel transform preview',
      );
    });

    test('keeps an already-capitalized string unchanged', () {
      expect(
        capitalizeTimelineOperationLabel('Cel Transform'),
        'Cel Transform',
      );
    });

    test('returns the empty string unchanged', () {
      expect(capitalizeTimelineOperationLabel(''), '');
    });

    test('capitalizes a single character', () {
      expect(capitalizeTimelineOperationLabel('a'), 'A');
    });
  });
}

EngineLayerSnapshot _layer({
  required int id,
  int compositionId = 1,
  EngineLayerKind kind = EngineLayerKind.raster,
  double anchorX = 0,
  double anchorY = 0,
}) {
  return EngineLayerSnapshot(
    compositionId: compositionId,
    id: id,
    order: 0,
    kind: kind,
    name: 'layer $id',
    visible: true,
    locked: false,
    fxCount: 0,
    sourceCompositionId: 0,
    startFrame: 0,
    endFrameExclusive: 600,
    anchorX: anchorX,
    anchorY: anchorY,
  );
}

EngineLayerSnapshot _compositionLayer({
  required int id,
  int compositionId = 1,
  int sourceCompositionId = 0,
}) {
  return EngineLayerSnapshot(
    compositionId: compositionId,
    id: id,
    order: 0,
    kind: EngineLayerKind.composition,
    name: 'comp $id',
    visible: true,
    locked: false,
    fxCount: 0,
    sourceCompositionId: sourceCompositionId,
    startFrame: 0,
    endFrameExclusive: 600,
  );
}

EngineCompositionSnapshot _composition({
  required int id,
  required int width,
  required int height,
}) {
  return EngineCompositionSnapshot(
    id: id,
    name: 'comp $id',
    width: width,
    height: height,
    fpsNumerator: 24,
    fpsDenominator: 1,
    durationFrames: 100,
    backgroundR: 0,
    backgroundG: 0,
    backgroundB: 0,
    backgroundA: 0,
  );
}

EngineProjectSnapshot _projectSnapshot(
  List<EngineCompositionSnapshot> compositions,
) {
  return EngineProjectSnapshot(
    defaultCompositionId: compositions.first.id,
    activeCompositionId: compositions.first.id,
    compositions: compositions,
  );
}
