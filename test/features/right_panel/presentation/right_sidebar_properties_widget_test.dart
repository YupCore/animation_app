import 'package:animation_app/features/editor_shell/application/editor_tool_coordinator.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/right_panel/presentation/right_sidebar.dart';
import 'package:animation_app/features/toolbar/domain/toolbar_models.dart';
import 'package:animation_app/features/toolbar/presentation/toolbar.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_media_models.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:animation_app/shared/ui/app_icon_button.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';
import '../../../test_helpers/app_harness.dart';

void main() {
  testWidgets('properties panel switches by selected tool', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(tester);

    expect(find.byType(RightSidebar), findsOneWidget);
    expect(find.text('No properties mapped for cursor yet'), findsOneWidget);

    final toolButtons = find.descendant(
      of: find.byType(Toolbar),
      matching: find.byType(AppIconButton),
    );
    final rightPanelScroll = find
        .descendant(
          of: find.byType(RightSidebar),
          matching: find.byType(Scrollable),
        )
        .first;

    await tester.tap(toolButtons.at(3)); // brush
    await tester.pumpAndSettle();

    expect(find.text('Preset & Identity'), findsOneWidget);
    await tester.scrollUntilVisible(
      find.byKey(const Key('brush-section-masking')),
      220,
      scrollable: rightPanelScroll,
    );
    await tester.pumpAndSettle();
    expect(find.text('Masking Brush'), findsOneWidget);

    await tester.ensureVisible(toolButtons.at(16)); // smudge
    await tester.pumpAndSettle();
    await tester.tap(toolButtons.at(16));
    await tester.pumpAndSettle();

    expect(find.byKey(const Key('smudge-tool-section-smudge')), findsOneWidget);
    expect(find.text('Preset & Identity'), findsNothing);
    expect(find.text('Select preset'), findsNothing);
    expect(find.text('Pickup'), findsOneWidget);
    expect(find.text('Color Blend'), findsOneWidget);
    expect(find.text('Input Source'), findsWidgets);
    expect(
      find.byKey(const Key('brush-smudgeTool.pickup-curve')),
      findsOneWidget,
    );
    await tester.scrollUntilVisible(
      find.byKey(const Key('smudgeTool-tool-section-essentials')),
      220,
      scrollable: rightPanelScroll,
    );
    await tester.pumpAndSettle();
    expect(
      find.byKey(const Key('smudgeTool-tool-section-essentials')),
      findsOneWidget,
    );

    await tester.ensureVisible(toolButtons.at(14)); // blur
    await tester.pumpAndSettle();
    await tester.tap(toolButtons.at(14));
    await tester.pumpAndSettle();

    expect(find.byKey(const Key('blur-tool-section-blur')), findsOneWidget);
    expect(find.text('Radius'), findsOneWidget);
    expect(
      find.byKey(const Key('brush-blurTool.strength-curve')),
      findsOneWidget,
    );
    await tester.scrollUntilVisible(
      find.byKey(const Key('blurTool-tool-section-essentials')),
      220,
      scrollable: rightPanelScroll,
    );
    await tester.pumpAndSettle();
    expect(
      find.byKey(const Key('blurTool-tool-section-essentials')),
      findsOneWidget,
    );
    expect(find.text('Blend Mode'), findsNothing);
    expect(find.text('Accumulation'), findsNothing);

    await tester.ensureVisible(toolButtons.at(15)); // liquify
    await tester.pumpAndSettle();
    await tester.tap(toolButtons.at(15));
    await tester.pumpAndSettle();

    expect(
      find.byKey(const Key('liquify-tool-section-liquify')),
      findsOneWidget,
    );
    expect(find.text('Mode'), findsWidgets);
    expect(find.text('Strength'), findsOneWidget);
    expect(find.text('Radius'), findsOneWidget);
    expect(
      find.byKey(const Key('brush-liquifyTool.strength-curve')),
      findsOneWidget,
    );
    await tester.scrollUntilVisible(
      find.byKey(const Key('liquifyTool-tool-section-essentials')),
      220,
      scrollable: rightPanelScroll,
    );
    await tester.pumpAndSettle();
    expect(
      find.byKey(const Key('liquifyTool-tool-section-essentials')),
      findsOneWidget,
    );
    expect(find.text('Blend Mode'), findsNothing);
    expect(find.text('Accumulation'), findsNothing);

    await tester.ensureVisible(toolButtons.at(5)); // eraser
    await tester.pumpAndSettle();
    await tester.tap(toolButtons.at(5));
    await tester.pumpAndSettle();

    expect(find.text('Preset & Identity'), findsOneWidget);
    expect(find.text('Select preset'), findsOneWidget);
    expect(find.byKey(const Key('brush-section-general')), findsOneWidget);
    await tester.scrollUntilVisible(
      find.byKey(const Key('brush-section-tip-shape')),
      220,
      scrollable: rightPanelScroll,
    );
    await tester.pumpAndSettle();
    expect(find.byKey(const Key('brush-section-tip-shape')), findsOneWidget);
  });

  testWidgets('transform tool maps to dedicated raster transform panel', (
    WidgetTester tester,
  ) async {
    final layer = _layer(id: 10, kind: EngineLayerKind.raster);
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [layer],
          projectSnapshot: _projectSnapshot(),
        ),
      ],
    );
    addTearDown(container.dispose);

    await pumpAnimationApp(tester, container: container);
    container
        .read(timelinePanelControllerProvider.notifier)
        .applyActiveCompositionLayers(
          EngineCompositionLayerList(
            compositionId: 1,
            activeLayerId: 10,
            layers: [layer],
          ),
          timeline: _rasterTimelineWithDrawing(layer, drawingId: 42),
        );

    await container
        .read(editorToolCoordinatorProvider)
        .selectTool(ToolId.transform);
    await tester.pumpAndSettle();

    expect(find.text('No properties mapped for transform yet'), findsNothing);
    expect(
      find.byKey(const Key('transform-tool-section-frame')),
      findsOneWidget,
    );
    expect(
      find.byKey(const Key('transform-tool-section-artwork')),
      findsOneWidget,
    );
  });

  testWidgets('transform tool shows only frame section for non-raster layers', (
    WidgetTester tester,
  ) async {
    final layer = _layer(id: 10, kind: EngineLayerKind.media);
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [layer],
          projectSnapshot: _projectSnapshot(),
        ),
      ],
    );
    addTearDown(container.dispose);

    await pumpAnimationApp(tester, container: container);
    container
        .read(timelinePanelControllerProvider.notifier)
        .applyActiveCompositionLayers(
          EngineCompositionLayerList(
            compositionId: 1,
            activeLayerId: 10,
            layers: [layer],
          ),
        );

    await container
        .read(editorToolCoordinatorProvider)
        .selectTool(ToolId.transform);
    await tester.pumpAndSettle();

    expect(
      find.byKey(const Key('transform-tool-section-frame')),
      findsOneWidget,
    );
    expect(
      find.byKey(const Key('transform-tool-section-artwork')),
      findsNothing,
    );
  });

  testWidgets(
    'cursor maps to transform panel when active layer can transform',
    (WidgetTester tester) async {
      final layer = _layer(id: 10, kind: EngineLayerKind.raster);
      final container = ProviderContainer.test(
        overrides: [
          readyEngineServiceOverride(
            initialized: true,
            timelineLayers: [layer],
            projectSnapshot: _projectSnapshot(),
          ),
        ],
      );
      addTearDown(container.dispose);

      await pumpAnimationApp(tester, container: container);
      container
          .read(timelinePanelControllerProvider.notifier)
          .applyActiveCompositionLayers(
            EngineCompositionLayerList(
              compositionId: 1,
              activeLayerId: 10,
              layers: [layer],
            ),
            timeline: _rasterTimelineWithDrawing(layer, drawingId: 42),
          );

      container.read(editorToolCoordinatorProvider).selectTool(ToolId.cursor);
      await tester.pumpAndSettle();

      expect(find.text('No properties mapped for cursor yet'), findsNothing);
      expect(
        find.byKey(const Key('transform-tool-section-frame')),
        findsOneWidget,
      );
      expect(
        find.byKey(const Key('transform-tool-section-artwork')),
        findsOneWidget,
      );
    },
  );

  testWidgets('cursor shows only frame section for non-raster layers', (
    WidgetTester tester,
  ) async {
    final layer = _layer(id: 10, kind: EngineLayerKind.media);
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [layer],
          projectSnapshot: _projectSnapshot(),
        ),
      ],
    );
    addTearDown(container.dispose);

    await pumpAnimationApp(tester, container: container);
    container
        .read(timelinePanelControllerProvider.notifier)
        .applyActiveCompositionLayers(
          EngineCompositionLayerList(
            compositionId: 1,
            activeLayerId: 10,
            layers: [layer],
          ),
        );

    container.read(editorToolCoordinatorProvider).selectTool(ToolId.cursor);
    await tester.pumpAndSettle();

    expect(
      find.byKey(const Key('transform-tool-section-frame')),
      findsOneWidget,
    );
    expect(
      find.byKey(const Key('transform-tool-section-artwork')),
      findsNothing,
    );
  });
}

EngineLayerSnapshot _layer({required int id, required EngineLayerKind kind}) {
  return EngineLayerSnapshot(
    compositionId: 1,
    id: id,
    order: 0,
    kind: kind,
    name: 'Layer $id',
    visible: true,
    locked: false,
    fxCount: 0,
    sourceCompositionId: 0,
    startFrame: 0,
    endFrameExclusive: 600,
    mediaSourceType: kind == EngineLayerKind.media
        ? EngineMediaSourceType.video
        : EngineMediaSourceType.video,
    mediaWidth: kind == EngineLayerKind.media ? 1920 : 0,
    mediaHeight: kind == EngineLayerKind.media ? 1080 : 0,
    mediaDurationFrames: kind == EngineLayerKind.media ? 600 : 0,
    mediaFpsNumerator: kind == EngineLayerKind.media ? 24 : 0,
    mediaFpsDenominator: kind == EngineLayerKind.media ? 1 : 1,
    mediaResolved: kind == EngineLayerKind.media,
  );
}

EngineCompositionTimelineSnapshot _rasterTimelineWithDrawing(
  EngineLayerSnapshot layer, {
  required int drawingId,
}) {
  return EngineCompositionTimelineSnapshot(
    compositionId: layer.compositionId,
    activeLayerId: layer.id,
    activeFrame: 0,
    durationFrames: 600,
    fpsNumerator: 24,
    fpsDenominator: 1,
    rasterLayers: [
      EngineRasterLayerTimelineSnapshot(
        compositionId: layer.compositionId,
        layerId: layer.id,
        creationMode: EngineExposureCreationMode.holdUntilNext,
        fixedExposureLength: 1,
        preBehavior: EnginePrePostBehavior.none,
        postBehavior: EnginePrePostBehavior.none,
        exposures: [
          EngineExposureSpanSnapshot(
            compositionId: layer.compositionId,
            layerId: layer.id,
            start: 0,
            length: 600,
            drawingId: drawingId,
            isBlank: false,
          ),
        ],
      ),
    ],
  );
}

EngineProjectSnapshot _projectSnapshot() {
  return const EngineProjectSnapshot(
    defaultCompositionId: 1,
    activeCompositionId: 1,
    compositions: [
      EngineCompositionSnapshot(
        id: 1,
        name: 'Root',
        width: 1920,
        height: 1080,
        fpsNumerator: 24,
        fpsDenominator: 1,
        durationFrames: 600,
        backgroundR: 1,
        backgroundG: 1,
        backgroundB: 1,
        backgroundA: 1,
      ),
    ],
  );
}
