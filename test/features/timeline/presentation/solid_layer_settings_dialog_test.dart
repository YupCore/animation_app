import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/presentation/solid_layer_settings_dialog.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/theme/editor_component_themes.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' as shadcn;

import '../../../test_helpers/app_harness.dart';

EngineLayerSnapshot _solidLayer({
  required int id,
  required String name,
  double opacity = 1.0,
  int compositionId = 1,
}) {
  return EngineLayerSnapshot(
    compositionId: compositionId,
    id: id,
    order: 0,
    kind: EngineLayerKind.solid,
    name: name,
    labelSlot: 0,
    visible: true,
    audioEnabled: true,
    fxCount: 0,
    blendMode: EngineLayerBlendMode.normal,
    sourceCompositionId: 0,
    maskCount: 0,
    isMaskSource: false,
    maskTargetLayerId: 0,
    startFrame: 0,
    endFrameExclusive: 600,
    anchorX: 0,
    anchorY: 0,
    positionX: 0,
    positionY: 0,
    scaleX: 1,
    scaleY: 1,
    rotationDegrees: 0,
    opacity: opacity,
    solidR: 1,
    solidG: 0,
    solidB: 0,
    solidA: 1,
  );
}

Future<void> _pumpDialog(
  WidgetTester tester, {
  required ProviderContainer container,
}) async {
  await tester.pumpWidget(
    UncontrolledProviderScope(
      container: container,
      child: shadcn.ShadcnApp(
        theme: shadcn.ThemeData.dark(
          colorScheme: shadcn.ColorSchemes.darkSlate,
          platform: TargetPlatform.windows,
        ),
        home: const EditorComponentThemes(
          child: SizedBox(
            width: 360,
            height: 360,
            child: Stack(children: [SolidLayerSettingsDialogHost()]),
          ),
        ),
      ),
    ),
  );
  await tester.pumpAndSettle();
}

void main() {
  testWidgets('dialog seeds opacity percent label from layer snapshot', (
    WidgetTester tester,
  ) async {
    final layer = _solidLayer(id: 41, name: 'Solid 41', opacity: 0.5);
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [layer],
        ),
      ],
    );
    addTearDown(container.dispose);

    container
        .read(timelinePanelControllerProvider.notifier)
        .applyActiveCompositionLayers(
          EngineCompositionLayerList(
            compositionId: 1,
            activeLayerId: 41,
            layers: [layer],
          ),
        );
    container
        .read(timelinePanelControllerProvider.notifier)
        .openSolidLayerSettings(41);

    await _pumpDialog(tester, container: container);

    expect(find.text('Opacity:'), findsOneWidget);
    expect(find.text('50%'), findsOneWidget);
    expect(
      find.byKey(const ValueKey('solid-settings-opacity-slider')),
      findsOneWidget,
    );
    expect(
      find.byKey(const ValueKey('solid-settings-opacity-thumb')),
      findsOneWidget,
    );
  });

  testWidgets('dialog surfaces Name, Color, and Opacity rows', (
    WidgetTester tester,
  ) async {
    final layer = _solidLayer(id: 44, name: 'Solid 44');
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [layer],
        ),
      ],
    );
    addTearDown(container.dispose);

    container
        .read(timelinePanelControllerProvider.notifier)
        .applyActiveCompositionLayers(
          EngineCompositionLayerList(
            compositionId: 1,
            activeLayerId: 44,
            layers: [layer],
          ),
        );
    container
        .read(timelinePanelControllerProvider.notifier)
        .openSolidLayerSettings(44);

    await _pumpDialog(tester, container: container);

    expect(find.text('Name:'), findsOneWidget);
    expect(find.text('Color:'), findsOneWidget);
    expect(find.text('Opacity:'), findsOneWidget);
    expect(
      find.byKey(const ValueKey('solid-settings-name-field')),
      findsOneWidget,
    );
  });

  testWidgets('dialog host returns shrink when dialog is closed', (
    WidgetTester tester,
  ) async {
    final layer = _solidLayer(id: 47, name: 'Solid 47');
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [layer],
        ),
      ],
    );
    addTearDown(container.dispose);

    // No openSolidLayerSettings call — dialog should be closed.
    await _pumpDialog(tester, container: container);

    expect(find.text('Opacity:'), findsNothing);
    expect(
      find.byKey(const ValueKey('solid-settings-opacity-slider')),
      findsNothing,
    );
  });

  // Drive the controller's commit path end-to-end. This used to hang in
  // `_refreshLayersAndTimeline` because the harness did not override
  // `getEffectPackageList`, so the controller's call fell through to the
  // real MethodChannel. The harness now returns an empty effect package
  // list so the refresh can complete.
  testWidgets('commit path lands in setLayerProperties and refreshes snapshot',
      (WidgetTester tester) async {
    final layer = _solidLayer(id: 48, name: 'Solid 48', opacity: 1.0);
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [layer],
        ),
      ],
    );
    addTearDown(container.dispose);

    final controller = container.read(timelinePanelControllerProvider.notifier);
    controller.applyActiveCompositionLayers(
      EngineCompositionLayerList(
        compositionId: 1,
        activeLayerId: 48,
        layers: [layer],
      ),
    );
    await controller.commitSolidLayerOpacity(layerId: 48, opacity: 0.33);
    await tester.pump();

    final updated = container.read(timelinePanelControllerProvider).layers
        .firstWhere((layer) => layer.id == 48);
    expect(updated.opacity, closeTo(0.33, 0.001));
  });
}
