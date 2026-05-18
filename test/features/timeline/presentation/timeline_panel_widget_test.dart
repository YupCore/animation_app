import 'package:animation_app/features/timeline/presentation/track_names_panel.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_test/flutter_test.dart';

import '../../../test_helpers/app_harness.dart';

void main() {
  testWidgets('empty active composition shows no fake layers', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(tester, initialized: true);

    expect(find.byType(TrackNamesPanel), findsOneWidget);
    expect(
      find.byKey(const ValueKey('timeline-empty-layer-area')),
      findsOneWidget,
    );
    expect(find.text('[WhiteSolid]'), findsNothing);
    expect(find.text('[BlackSolid]'), findsNothing);
  });

  testWidgets('native layer list displays one row', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
    );

    expect(find.text('Paint 21'), findsOneWidget);
    expect(find.byKey(const ValueKey('timeline-layer-row-21')), findsOneWidget);
  });

  testWidgets('row selection calls native setActiveLayer', (
    WidgetTester tester,
  ) async {
    final calls = <EngineSetActiveLayerCall>[];
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
      activeLayerCalls: calls,
    );

    await tester.tap(find.byKey(const ValueKey('timeline-layer-row-21')));
    await tester.pumpAndSettle();

    expect(calls, hasLength(1));
    expect(calls.single.compositionId, 1);
    expect(calls.single.layerId, 21);
  });

  testWidgets('visibility toggle calls native command and refreshes row', (
    WidgetTester tester,
  ) async {
    final calls = <EngineSetLayerVisibleCall>[];
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
      visibilityCalls: calls,
    );

    await tester.tap(
      find.byKey(const ValueKey('timeline-layer-visibility-21')),
    );
    await tester.pumpAndSettle();

    expect(calls, hasLength(1));
    expect(calls.single.compositionId, 1);
    expect(calls.single.layerId, 21);
    expect(calls.single.visible, isFalse);
  });

  testWidgets('placeholder FX button does not mutate engine state', (
    WidgetTester tester,
  ) async {
    final selectCalls = <EngineSetActiveLayerCall>[];
    final visibilityCalls = <EngineSetLayerVisibleCall>[];
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
      activeLayerCalls: selectCalls,
      visibilityCalls: visibilityCalls,
    );

    await tester.tap(find.byKey(const ValueKey('timeline-layer-fx-21')));
    await tester.pumpAndSettle();

    expect(selectCalls, isEmpty);
    expect(visibilityCalls, isEmpty);
  });
}

EngineLayerSnapshot _layer({required int id, required String name}) {
  return EngineLayerSnapshot(
    compositionId: 1,
    id: id,
    order: 0,
    kind: EngineLayerKind.raster,
    name: name,
    visible: true,
    locked: false,
    fxCount: 0,
    sourceCompositionId: 0,
  );
}
