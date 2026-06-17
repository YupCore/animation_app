import 'dart:typed_data';

import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/presentation/track_names_panel.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:animation_app/shared/theme/editor_component_themes.dart';
import 'package:animation_app/shared/ui/drag_input_field.dart';
import 'package:animation_app/shared/ui/editor_switch.dart';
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
    expect(
      find.byKey(
        const ValueKey('timeline-layer-effect-header-21-401'),
      ),
      findsOneWidget,
    );
    expect(find.text('Test Effect'), findsOneWidget);
    expect(find.text('Center'), findsNothing);
    expect(find.text('Tint'), findsNothing);
    expect(
      find.byKey(const ValueKey('timeline-layer-effect-reset-21-401')),
      findsOneWidget,
    );

    final centerRow = find.byKey(
      const ValueKey('timeline-layer-effect-property-21-401-center'),
    );
    expect(centerRow, findsNothing);

    await tester.tap(
      find.byKey(
        const ValueKey('timeline-layer-effect-instance-expand-21-401'),
      ),
    );
    await tester.pumpAndSettle();

    expect(find.text('Center'), findsOneWidget);
    expect(find.text('Tint'), findsOneWidget);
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

  testWidgets('timeline effect rows use per-effect chevron and reset defaults', (
    tester,
  ) async {
    final layer = _layer(id: 21, name: 'Paint 21', fxCount: 1);
    final fakeEngine = _TimelineEffectWidgetTestEngine(
      layerId: layer.id,
      effectStack: EngineLayerEffectStackSnapshot(
        compositionId: 1,
        layerId: 21,
        effects: const [
          EngineLayerEffectSnapshot(
            compositionId: 1,
            layerId: 21,
            effectInstanceId: 503,
            orderIndex: 0,
            effectId: 'app.effects.fast_blur',
            effectVersion: '1.0.0',
            enabled: true,
            parameters: {
              'radiusX': 12.5,
              'radiusY': 8.0,
              'repeatEdgePixels': false,
              'blendOpacity': 0.6,
            },
          ),
        ],
      ),
    );
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
    );
    addTearDown(container.dispose);
    container
        .read(timelinePanelControllerProvider.notifier)
        .applyActiveCompositionLayers(
          EngineCompositionLayerList(
            compositionId: 1,
            activeLayerId: 21,
            layers: [layer],
          ),
          timeline: _timeline(activeLayerId: 21),
          effectStacksByLayerId: {21: fakeEngine.effectStack},
          effectPackagesById: {
            _fastBlurPackage.id: _fastBlurPackage,
          },
        );
    container.read(timelinePanelControllerProvider.notifier).toggleLayerExpanded(
      21,
    );
    container
        .read(timelinePanelControllerProvider.notifier)
        .toggleLayerEffectExpanded(21);

    await tester.pumpWidget(_wrappedTimeline(container));
    await tester.pumpAndSettle();

    await tester.tap(
      find.byKey(
        const ValueKey('timeline-layer-effect-instance-expand-21-503'),
      ),
    );
    await tester.pumpAndSettle();

    final header = find.byKey(
      const ValueKey('timeline-layer-effect-header-21-503'),
    );
    final toggle = find.byKey(
      const ValueKey('timeline-layer-effect-instance-expand-21-503'),
    );
    final reset = find.byKey(
      const ValueKey('timeline-layer-effect-reset-21-503'),
    );
    final radiusRow = find.byKey(
      const ValueKey('timeline-layer-effect-property-21-503-radiusX'),
    );

    expect(header, findsOneWidget);
    expect(reset, findsOneWidget);
    expect(radiusRow, findsOneWidget);

    await tester.tap(toggle);
    await tester.pumpAndSettle();
    expect(radiusRow, findsNothing);

    await tester.tap(toggle);
    await tester.pumpAndSettle();
    expect(radiusRow, findsOneWidget);

    await tester.tap(reset);
    await tester.pumpAndSettle();

    expect(fakeEngine.updateCalls, hasLength(1));
    expect(
      fakeEngine.updateCalls.single.parameters,
      _fastBlurPackage.defaultParameterMap(),
    );
    expect(
      fakeEngine.effectStack.effects.single.parameters,
      _fastBlurPackage.defaultParameterMap(),
    );
  });

  testWidgets('timeline effect numeric edit commits through controller', (
    tester,
  ) async {
    final layer = _layer(id: 21, name: 'Paint 21', fxCount: 1);
    final fakeEngine = _TimelineEffectWidgetTestEngine(
      layerId: layer.id,
      effectStack: EngineLayerEffectStackSnapshot(
        compositionId: 1,
        layerId: 21,
        effects: const [
          EngineLayerEffectSnapshot(
            compositionId: 1,
            layerId: 21,
            effectInstanceId: 501,
            orderIndex: 0,
            effectId: 'app.effects.fast_blur',
            effectVersion: '1.0.0',
            enabled: true,
            parameters: {
              'radiusX': 4.0,
              'radiusY': 8.0,
              'repeatEdgePixels': true,
              'blendOpacity': 1.0,
            },
          ),
        ],
      ),
    );
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
    );
    addTearDown(container.dispose);
    container
        .read(timelinePanelControllerProvider.notifier)
        .applyActiveCompositionLayers(
          EngineCompositionLayerList(
            compositionId: 1,
            activeLayerId: 21,
            layers: [layer],
          ),
          timeline: _timeline(activeLayerId: 21),
          effectStacksByLayerId: {21: fakeEngine.effectStack},
          effectPackagesById: {
            _fastBlurPackage.id: _fastBlurPackage,
          },
        );
    container.read(timelinePanelControllerProvider.notifier).toggleLayerExpanded(
      21,
    );
    container
        .read(timelinePanelControllerProvider.notifier)
        .toggleLayerEffectExpanded(21);

    await tester.pumpWidget(_wrappedTimeline(container));
    await tester.pumpAndSettle();

    await tester.tap(
      find.byKey(
        const ValueKey('timeline-layer-effect-instance-expand-21-501'),
      ),
    );
    await tester.pumpAndSettle();

    final radiusRow = find.byKey(
      const ValueKey('timeline-layer-effect-property-21-501-radiusX'),
    );
    expect(radiusRow, findsOneWidget);

    final radiusField = find.descendant(
      of: radiusRow,
      matching: find.byType(DragInputField),
    );
    expect(radiusField, findsOneWidget);

    await tester.tap(radiusField);
    await tester.pump();
    final editorField = find.descendant(
      of: radiusRow,
      matching: find.byType(shadcn.TextField),
    );
    expect(editorField, findsOneWidget);

    await tester.enterText(editorField, '12.5');
    await tester.testTextInput.receiveAction(TextInputAction.done);
    await tester.pumpAndSettle();

    expect(fakeEngine.updateCalls, hasLength(1));
    expect(fakeEngine.updateCalls.single.parameters['radiusX'], 12.5);
    expect(fakeEngine.effectStack.effects.single.parameters['radiusX'], 12.5);

    final state = container.read(timelinePanelControllerProvider);
    expect(
      state.effectStacksByLayerId[21]?.effects.single.parameters['radiusX'],
      12.5,
    );
  });

  testWidgets('timeline effect bool edit commits through controller', (
    tester,
  ) async {
    final layer = _layer(id: 21, name: 'Paint 21', fxCount: 1);
    final fakeEngine = _TimelineEffectWidgetTestEngine(
      layerId: layer.id,
      effectStack: EngineLayerEffectStackSnapshot(
        compositionId: 1,
        layerId: 21,
        effects: const [
          EngineLayerEffectSnapshot(
            compositionId: 1,
            layerId: 21,
            effectInstanceId: 502,
            orderIndex: 0,
            effectId: 'app.effects.fast_blur',
            effectVersion: '1.0.0',
            enabled: true,
            parameters: {
              'radiusX': 4.0,
              'radiusY': 8.0,
              'repeatEdgePixels': true,
              'blendOpacity': 1.0,
            },
          ),
        ],
      ),
    );
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
    );
    addTearDown(container.dispose);
    container
        .read(timelinePanelControllerProvider.notifier)
        .applyActiveCompositionLayers(
          EngineCompositionLayerList(
            compositionId: 1,
            activeLayerId: 21,
            layers: [layer],
          ),
          timeline: _timeline(activeLayerId: 21),
          effectStacksByLayerId: {21: fakeEngine.effectStack},
          effectPackagesById: {
            _fastBlurPackage.id: _fastBlurPackage,
          },
        );
    container.read(timelinePanelControllerProvider.notifier).toggleLayerExpanded(
      21,
    );
    container
        .read(timelinePanelControllerProvider.notifier)
        .toggleLayerEffectExpanded(21);

    await tester.pumpWidget(_wrappedTimeline(container));
    await tester.pumpAndSettle();

    await tester.tap(
      find.byKey(
        const ValueKey('timeline-layer-effect-instance-expand-21-502'),
      ),
    );
    await tester.pumpAndSettle();

    final boolRow = find.byKey(
      const ValueKey('timeline-layer-effect-property-21-502-repeatEdgePixels'),
    );
    expect(boolRow, findsOneWidget);

    await tester.tap(
      find.descendant(of: boolRow, matching: find.byType(EditorSwitch)),
    );
    await tester.pumpAndSettle();

    expect(fakeEngine.updateCalls, hasLength(1));
    expect(
      fakeEngine.updateCalls.single.parameters['repeatEdgePixels'],
      isFalse,
    );
    expect(
      fakeEngine.effectStack.effects.single.parameters['repeatEdgePixels'],
      isFalse,
    );

    final state = container.read(timelinePanelControllerProvider);
    expect(
      state
          .effectStacksByLayerId[21]
          ?.effects
          .single
          .parameters['repeatEdgePixels'],
      isFalse,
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

const _fastBlurPackage = EngineEffectPackageInfo(
  id: 'app.effects.fast_blur',
  version: '1.0.0',
  name: 'Fast Blur',
  description: 'Separable blur with optional original blend.',
  category: 'blur',
  tags: ['blur', 'soften'],
  thumbnailRef: 'assets/thumb.webp',
  boundsExpansionPx: 24,
  timeDependent: false,
  parameterGroups: [
    EngineEffectParameterGroup(
      id: null,
      label: 'Blur',
      parameters: [
        EngineEffectParameter(
          id: 'radiusX',
          type: 'float',
          label: 'Radius X',
          defaultValue: 4.0,
          min: 0.0,
          max: 24.0,
          step: 0.25,
          choices: [],
          animatable: true,
          enabledWhen: null,
        ),
        EngineEffectParameter(
          id: 'radiusY',
          type: 'float',
          label: 'Radius Y',
          defaultValue: 4.0,
          min: 0.0,
          max: 24.0,
          step: 0.25,
          choices: [],
          animatable: true,
          enabledWhen: null,
        ),
        EngineEffectParameter(
          id: 'repeatEdgePixels',
          type: 'bool',
          label: 'Repeat Edge Pixels',
          defaultValue: true,
          min: null,
          max: null,
          step: null,
          choices: [],
          animatable: true,
          enabledWhen: null,
        ),
        EngineEffectParameter(
          id: 'blendOpacity',
          type: 'percent',
          label: 'Blend Opacity',
          defaultValue: 1.0,
          min: 0.0,
          max: 1.0,
          step: 0.01,
          choices: [],
          animatable: true,
          enabledWhen: null,
        ),
      ],
    ),
  ],
  parameterGroupCount: 1,
  programCount: 1,
  operationCount: 2,
);

class _TimelineEffectWidgetTestEngine extends EngineService {
  _TimelineEffectWidgetTestEngine({
    required int layerId,
    required this.effectStack,
  }) : _layerId = layerId;

  final int _layerId;
  EngineLayerEffectStackSnapshot effectStack;
  final List<({int effectInstanceId, Map<String, Object?> parameters})>
  updateCalls = [];
  int _nextUndoToken = 1;

  @override
  EngineState build() => const EngineState(initialized: true, textureId: 1);

  @override
  Future<Uint8List> captureStructuralUndoToken() async {
    final token = _nextUndoToken;
    _nextUndoToken += 1;
    return Uint8List.fromList([token]);
  }

  @override
  Future<void> restoreNativeUndoToken(Uint8List token) async {}

  @override
  Future<void> releaseNativeUndoToken(Uint8List token) async {}

  @override
  Future<void> updateLayerEffect({
    required int compositionId,
    required int layerId,
    required int effectInstanceId,
    required Map<String, Object?> parameters,
  }) async {
    updateCalls.add((
      effectInstanceId: effectInstanceId,
      parameters: Map<String, Object?>.from(parameters),
    ));
    effectStack = EngineLayerEffectStackSnapshot(
      compositionId: compositionId,
      layerId: layerId,
      effects: [
        for (final effect in effectStack.effects)
          if (effect.effectInstanceId == effectInstanceId)
            EngineLayerEffectSnapshot(
              compositionId: effect.compositionId,
              layerId: effect.layerId,
              effectInstanceId: effect.effectInstanceId,
              orderIndex: effect.orderIndex,
              effectId: effect.effectId,
              effectVersion: effect.effectVersion,
              enabled: effect.enabled,
              parameters: Map<String, Object?>.unmodifiable(parameters),
            )
          else
            effect,
      ],
    );
  }

  @override
  Future<EngineLayerEffectStackSnapshot> getLayerEffectStack({
    required int compositionId,
    required int layerId,
  }) async {
    if (layerId != _layerId) {
      return EngineLayerEffectStackSnapshot(
        compositionId: compositionId,
        layerId: layerId,
        effects: const [],
      );
    }
    return effectStack;
  }

  @override
  Future<EngineCompositionTimelineSnapshot> getCompositionTimeline(
    int compositionId,
  ) async {
    return EngineCompositionTimelineSnapshot(
      compositionId: compositionId,
      activeLayerId: _layerId,
      activeFrame: 0,
      durationFrames: 120,
      fpsNumerator: 60,
      fpsDenominator: 1,
      animatedPropertyGroups: const [],
      rasterLayers: const [],
    );
  }
}
