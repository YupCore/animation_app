import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/presentation/track_names_panel.dart';
import 'package:animation_app/shared/engine/engine_effect_package.dart';
import 'package:animation_app/shared/engine/engine_layer_effect_snapshot.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:animation_app/shared/theme/editor_component_themes.dart';
import 'package:animation_app/shared/ui/drag_input_field.dart';
import 'package:animation_app/shared/ui/effect_parameter_value_editor.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' as shadcn;

void main() {
  testWidgets('timeline effects section stays hidden when layer has no effects', (
    tester,
  ) async {
    final container = ProviderContainer.test();
    addTearDown(container.dispose);
    container
        .read(timelinePanelControllerProvider.notifier)
        .applyActiveCompositionLayers(
          EngineCompositionLayerList(
            compositionId: 1,
            activeLayerId: 21,
            layers: [_layer(id: 21, name: 'Paint 21')],
          ),
          timeline: _timeline(activeLayerId: 21),
        );
    container
        .read(timelinePanelControllerProvider.notifier)
        .toggleLayerExpanded(21);

    await tester.pumpWidget(_wrappedTimeline(container));
    await tester.pumpAndSettle();

    expect(
      find.byKey(const ValueKey('timeline-layer-effects-panel-21')),
      findsNothing,
    );
    expect(
      find.byKey(const ValueKey('timeline-layer-effects-expand-21')),
      findsNothing,
    );
  });

  testWidgets('timeline effects section renders vec2 and color controls', (
    tester,
  ) async {
    final container = ProviderContainer.test();
    addTearDown(container.dispose);
    const effectPackage = EngineEffectPackageInfo(
      id: 'app.effects.test',
      version: '1.0.0',
      name: 'Test Effect',
      description: null,
      category: 'Stylize',
      tags: ['test'],
      thumbnailRef: null,
      boundsExpansionPx: 0,
      timeDependent: false,
      parameterGroups: [
        EngineEffectParameterGroup(
          id: 'main',
          label: 'Main',
          parameters: [
            EngineEffectParameter(
              id: 'center',
              type: 'vec2',
              label: 'Center',
              defaultValue: [0.0, 0.0],
              min: 0,
              max: 1,
              step: 0.01,
              choices: [],
              animatable: true,
              enabledWhen: null,
            ),
            EngineEffectParameter(
              id: 'tint',
              type: 'color',
              label: 'Tint',
              defaultValue: [1.0, 0.0, 0.0, 1.0],
              min: null,
              max: null,
              step: null,
              choices: [],
              animatable: true,
              enabledWhen: null,
            ),
          ],
        ),
      ],
      parameterGroupCount: 1,
      programCount: 1,
      operationCount: 1,
    );
    final layer = _layer(id: 21, name: 'Paint 21', fxCount: 1);
    final effectStack = EngineLayerEffectStackSnapshot(
      compositionId: 1,
      layerId: 21,
      effects: const [
        EngineLayerEffectSnapshot(
          compositionId: 1,
          layerId: 21,
          effectInstanceId: 401,
          orderIndex: 0,
          effectId: 'app.effects.test',
          effectVersion: '1.0.0',
          enabled: true,
          parameters: {
            'center': [0.25, 0.75],
            'tint': [0.1, 0.2, 0.3, 1.0],
          },
        ),
      ],
    );
    container
        .read(timelinePanelControllerProvider.notifier)
        .applyActiveCompositionLayers(
          EngineCompositionLayerList(
            compositionId: 1,
            activeLayerId: 21,
            layers: [layer],
          ),
          timeline: _timeline(activeLayerId: 21),
          effectStacksByLayerId: {21: effectStack},
          effectPackagesById: {effectPackage.id: effectPackage},
        );
    container.read(timelinePanelControllerProvider.notifier).toggleLayerExpanded(
      21,
    );
    container
        .read(timelinePanelControllerProvider.notifier)
        .toggleLayerEffectExpanded(21);

    await tester.pumpWidget(_wrappedTimeline(container));
    await tester.pumpAndSettle();

    expect(
      find.byKey(const ValueKey('timeline-layer-effects-panel-21')),
      findsOneWidget,
    );
    expect(find.text('Test Effect > Center'), findsOneWidget);
    expect(find.text('Test Effect > Tint'), findsOneWidget);

    final centerRow = find.byKey(
      const ValueKey('timeline-layer-effect-property-21-401-center'),
    );
    expect(centerRow, findsOneWidget);
    expect(
      find.descendant(of: centerRow, matching: find.byType(DragInputField)),
      findsNWidgets(2),
    );

    final tintRow = find.byKey(
      const ValueKey('timeline-layer-effect-property-21-401-tint'),
    );
    expect(tintRow, findsOneWidget);
    expect(
      find.descendant(
        of: tintRow,
        matching: find.byType(EffectParameterColorControl),
      ),
      findsOneWidget,
    );
  });
}

Widget _wrappedTimeline(ProviderContainer container) {
  return UncontrolledProviderScope(
    container: container,
    child: shadcn.ShadcnApp(
      theme: shadcn.ThemeData.dark(
        colorScheme: shadcn.ColorSchemes.darkSlate,
      ),
      home: const EditorComponentThemes(
        child: SizedBox(width: 420, height: 220, child: TrackNamesPanel()),
      ),
    ),
  );
}

EngineLayerSnapshot _layer({
  required int id,
  required String name,
  int fxCount = 0,
}) {
  return EngineLayerSnapshot(
    compositionId: 1,
    id: id,
    order: 0,
    kind: EngineLayerKind.raster,
    name: name,
    visible: true,
    audioEnabled: true,
    fxCount: fxCount,
    sourceCompositionId: 0,
    startFrame: 0,
    endFrameExclusive: 120,
    labelSlot: 0,
  );
}

EngineCompositionTimelineSnapshot _timeline({required int activeLayerId}) {
  return EngineCompositionTimelineSnapshot(
    compositionId: 1,
    activeLayerId: activeLayerId,
    activeFrame: 0,
    durationFrames: 120,
    fpsNumerator: 60,
    fpsDenominator: 1,
    animatedPropertyGroups: const [],
    rasterLayers: const [],
  );
}
