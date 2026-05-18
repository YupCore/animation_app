import 'package:animation_app/features/timeline/presentation/track_names_panel.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:flutter/gestures.dart';
import 'package:flutter/services.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' as shadcn;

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

  testWidgets('RMB empty layer area new layer creates native raster layer', (
    WidgetTester tester,
  ) async {
    final createCalls = <EngineCreateRasterLayerCall>[];
    await pumpAnimationApp(
      tester,
      initialized: true,
      createRasterLayerCalls: createCalls,
    );

    await tester.tap(
      find.byKey(const ValueKey('timeline-empty-layer-area')),
      buttons: kSecondaryMouseButton,
      warnIfMissed: false,
    );
    await tester.pumpAndSettle();
    await tester.tap(find.text('New Layer'));
    await tester.pumpAndSettle();

    expect(createCalls, hasLength(1));
    expect(createCalls.single.compositionId, 1);
    expect(
      find.byKey(const ValueKey('timeline-layer-row-100')),
      findsOneWidget,
    );
  });

  testWidgets('new row enters inline rename and commit calls renameLayer', (
    WidgetTester tester,
  ) async {
    final renameCalls = <EngineRenameLayerCall>[];
    await pumpAnimationApp(
      tester,
      initialized: true,
      renameLayerCalls: renameCalls,
    );

    await tester.tap(
      find.byKey(const ValueKey('timeline-empty-layer-area')),
      buttons: kSecondaryMouseButton,
      warnIfMissed: false,
    );
    await tester.pumpAndSettle();
    await tester.tap(find.text('New Layer'));
    await tester.pumpAndSettle();

    final input = find.byKey(const ValueKey('timeline-layer-name-input-100'));
    expect(input, findsOneWidget);
    await tester.enterText(input, 'Hero Layer');
    final field = tester.widget<shadcn.TextField>(
      find.descendant(of: input, matching: find.byType(shadcn.TextField)),
    );
    field.onSubmitted?.call('Hero Layer');
    await tester.pumpAndSettle();

    expect(renameCalls, hasLength(1));
    expect(renameCalls.single.compositionId, 1);
    expect(renameCalls.single.layerId, 100);
    expect(renameCalls.single.name, 'Hero Layer');
    expect(find.text('Hero Layer'), findsOneWidget);
  });

  testWidgets('Escape cancels inline rename without native rename call', (
    WidgetTester tester,
  ) async {
    final renameCalls = <EngineRenameLayerCall>[];
    await pumpAnimationApp(
      tester,
      initialized: true,
      renameLayerCalls: renameCalls,
    );

    await tester.tap(
      find.byKey(const ValueKey('timeline-empty-layer-area')),
      buttons: kSecondaryMouseButton,
      warnIfMissed: false,
    );
    await tester.pumpAndSettle();
    await tester.tap(find.text('New Layer'));
    await tester.pumpAndSettle();

    final input = find.byKey(const ValueKey('timeline-layer-name-input-100'));
    expect(input, findsOneWidget);
    await tester.enterText(input, 'Discard Name');
    await tester.sendKeyEvent(LogicalKeyboardKey.escape);
    await tester.pumpAndSettle();

    expect(renameCalls, isEmpty);
    expect(find.text('Layer 100'), findsOneWidget);
  });

  testWidgets('RMB row Rename opens inline editor for that row only', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [
        _layer(id: 21, name: 'Paint 21', order: 0),
        _layer(id: 22, name: 'Paint 22', order: 1),
      ],
    );

    await tester.tap(
      find.byKey(const ValueKey('timeline-layer-row-21')),
      buttons: kSecondaryMouseButton,
      warnIfMissed: false,
    );
    await tester.pumpAndSettle();
    await tester.tap(find.text('Rename'));
    await tester.pumpAndSettle();

    expect(
      find.byKey(const ValueKey('timeline-layer-name-input-21')),
      findsOneWidget,
    );
    expect(
      find.byKey(const ValueKey('timeline-layer-name-input-22')),
      findsNothing,
    );
  });

  testWidgets('RMB row Delete deletes one native layer', (
    WidgetTester tester,
  ) async {
    final deleteCalls = <EngineDeleteLayerCall>[];
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
      deleteLayerCalls: deleteCalls,
    );

    await tester.tap(
      find.byKey(const ValueKey('timeline-layer-row-21')),
      buttons: kSecondaryMouseButton,
      warnIfMissed: false,
    );
    await tester.pumpAndSettle();
    await tester.tap(find.text('Delete'));
    await tester.pumpAndSettle();

    expect(deleteCalls, hasLength(1));
    expect(deleteCalls.single.compositionId, 1);
    expect(deleteCalls.single.layerId, 21);
    expect(find.byKey(const ValueKey('timeline-layer-row-21')), findsNothing);
  });

  testWidgets('row delete button calls same native delete command', (
    WidgetTester tester,
  ) async {
    final deleteCalls = <EngineDeleteLayerCall>[];
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
      deleteLayerCalls: deleteCalls,
    );

    await tester.tap(find.byKey(const ValueKey('timeline-layer-delete-21')));
    await tester.pumpAndSettle();

    expect(deleteCalls, hasLength(1));
    expect(deleteCalls.single.layerId, 21);
    expect(find.byKey(const ValueKey('timeline-layer-row-21')), findsNothing);
  });

  testWidgets('drag reorder commits one native move command on drop', (
    WidgetTester tester,
  ) async {
    final moveCalls = <EngineMoveLayerCall>[];
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [
        _layer(id: 21, name: 'Paint 21', order: 0),
        _layer(id: 22, name: 'Paint 22', order: 1),
      ],
      moveLayerCalls: moveCalls,
    );

    final row = find.byKey(const ValueKey('timeline-layer-row-21'));
    final dropSlot = find.byKey(const ValueKey('timeline-layer-drop-slot-2'));
    final delta = tester.getCenter(dropSlot) - tester.getCenter(row);
    await tester.drag(row, delta);
    await tester.pumpAndSettle();

    expect(moveCalls, hasLength(1));
    expect(moveCalls.single.compositionId, 1);
    expect(moveCalls.single.layerId, 21);
    expect(moveCalls.single.beforeLayerId, 0);
    expect(
      tester.getTopLeft(find.byKey(const ValueKey('timeline-layer-row-22'))).dy,
      lessThan(
        tester
            .getTopLeft(find.byKey(const ValueKey('timeline-layer-row-21')))
            .dy,
      ),
    );
  });
}

EngineLayerSnapshot _layer({
  required int id,
  required String name,
  int order = 0,
}) {
  return EngineLayerSnapshot(
    compositionId: 1,
    id: id,
    order: order,
    kind: EngineLayerKind.raster,
    name: name,
    visible: true,
    locked: false,
    fxCount: 0,
    sourceCompositionId: 0,
  );
}
