import 'dart:async';

import 'package:animation_app/features/editor_shell/application/editor_tool_coordinator.dart';
import 'package:animation_app/features/editor_shell/application/editor_preferences_store.dart';
import 'package:animation_app/features/editor_shell/application/project_session_store.dart';
import 'package:animation_app/features/editor_shell/domain/editor_preferences_models.dart';
import 'package:animation_app/features/editor_shell/domain/project_session_state.dart';
import 'package:animation_app/features/right_panel/presentation/right_media_panel.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/features/toolbar/application/toolbar_controller.dart';
import 'package:animation_app/features/toolbar/domain/toolbar_models.dart';
import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/features/viewport/domain/viewport_transform_tool.dart';
import 'package:animation_app/features/viewport/presentation/viewport_panel.dart';
import 'package:animation_app/shared/engine/engine_input.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:animation_app/shared/engine/engine_viewport_debug_state.dart';
import 'package:animation_app/shared/engine/engine_viewport_sampling_mode.dart';
import 'package:animation_app/shared/engine/viewport_debug_config.dart';
import 'package:animation_app/shared/theme/editor_component_themes.dart';
import 'package:animation_app/shared/ui/editor_switch.dart';
import 'package:flutter/gestures.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' as shadcn;
import '../../../test_helpers/app_harness.dart';

void main() {
  testWidgets('viewport panel renders texture host region', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(tester);

    expect(find.byType(ViewportPanel), findsOneWidget);
    expect(
      find.byKey(const ValueKey('viewport-input-listener-1')),
      findsOneWidget,
    );
  });

  testWidgets('viewport panel consumes empty-surface pointer hits', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(tester);

    final listener = tester.widget<Listener>(
      find.byKey(const ValueKey('viewport-input-listener-1')),
    );

    expect(listener.behavior, HitTestBehavior.opaque);
  });

  testWidgets('viewport panel shows detached placeholder in debug mode', (
    WidgetTester tester,
  ) async {
    final container = ProviderContainer.test(
      overrides: [
        viewportDebugModeProvider.overrideWith((ref) => true),
        readyEngineServiceOverride(
          initialized: true,
          viewportDebugState: const EngineViewportDebugState(
            enabled: true,
            detachedActive: true,
            focused: true,
            width: 1280,
            height: 720,
            devicePixelRatio: 1.0,
          ),
        ),
      ],
    );
    addTearDown(container.dispose);

    await _pumpViewportOnlyBounded(tester, container);

    expect(
      find.byKey(const ValueKey('detached-viewport-placeholder')),
      findsOneWidget,
    );
    expect(find.byType(Texture), findsNothing);
    expect(
      find.byKey(const ValueKey('viewport-input-listener-1')),
      findsNothing,
    );
  });

  testWidgets('viewport cursor follows tool and editable input state', (
    WidgetTester tester,
  ) async {
    final pointerEvents = <EnginePointerEvent>[];
    final container = _viewportInputContainer(pointerEvents: pointerEvents);
    addTearDown(container.dispose);
    await _pumpViewportOnlyBounded(tester, container);

    MouseRegion mouseRegion() => tester.widget<MouseRegion>(
      find.byKey(const ValueKey('viewport-mouse-region')),
    );

    expect(mouseRegion().cursor, SystemMouseCursors.precise);

    container
        .read(toolbarControllerProvider.notifier)
        .selectTool(ToolId.transform);
    await tester.pump();
    expect(mouseRegion().cursor, SystemMouseCursors.move);

    container
        .read(toolbarControllerProvider.notifier)
        .selectTool(ToolId.cursor);
    await tester.pump();
    expect(mouseRegion().cursor, SystemMouseCursors.basic);

    container.read(toolbarControllerProvider.notifier).selectTool(ToolId.brush);
    container
        .read(timelinePanelControllerProvider.notifier)
        .applyActiveCompositionLayers(
          EngineCompositionLayerList(
            compositionId: 1,
            activeLayerId: 10,
            layers: [_layer(id: 10, visible: false)],
          ),
        );
    await tester.pump();
    expect(mouseRegion().cursor, SystemMouseCursors.basic);
  });

  testWidgets('transform tool stays inactive for active audio layers', (
    WidgetTester tester,
  ) async {
    final pointerEvents = <EnginePointerEvent>[];
    final layer = _layer(id: 10, kind: EngineLayerKind.audio);
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          pointerEvents: pointerEvents,
          timelineLayers: [layer],
          projectSnapshot: _twoCompositionSnapshot(),
        ),
      ],
    );
    addTearDown(container.dispose);
    container
        .read(toolbarControllerProvider.notifier)
        .selectTool(ToolId.transform);
    container
        .read(viewportPanelControllerProvider.notifier)
        .applyProjectSnapshot(_twoCompositionSnapshot());
    container
        .read(timelinePanelControllerProvider.notifier)
        .applyActiveCompositionLayers(
          EngineCompositionLayerList(
            compositionId: 1,
            activeLayerId: 10,
            layers: [layer],
          ),
        );

    await _pumpViewportOnlyBounded(tester, container);

    final mouseRegion = tester.widget<MouseRegion>(
      find.byKey(const ValueKey('viewport-mouse-region')),
    );
    expect(mouseRegion.cursor, SystemMouseCursors.basic);
  });

  testWidgets('viewport control bar changes sampling mode', (
    WidgetTester tester,
  ) async {
    final commandCalls = <EngineViewportCommandCall>[];
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          viewportCommandCalls: commandCalls,
        ),
      ],
    );
    addTearDown(container.dispose);

    await _pumpViewportOnly(tester, container);

    expect(find.byKey(const ValueKey('viewport-control-bar')), findsOneWidget);
    expect(find.text('Pixelated'), findsOneWidget);

    final select = tester.widget<shadcn.Select<EngineViewportSamplingMode>>(
      find.byKey(const ValueKey('viewport-sampling-select')),
    );
    select.onChanged?.call(EngineViewportSamplingMode.filtered);
    await tester.pump();
    await tester.pump();

    expect(find.text('Filtered'), findsOneWidget);
    expect(commandCalls.map((entry) => entry.command), ['sampling:filtered']);
  });

  testWidgets('viewport control bar toggles preview frame dropping', (
    WidgetTester tester,
  ) async {
    final frameDropPolicyCalls = <bool>[];
    final preferencesStore = _MemoryEditorPreferencesStore();
    final container = ProviderContainer.test(
      overrides: [
        editorPreferencesStoreProvider.overrideWithValue(preferencesStore),
        readyEngineServiceOverride(
          initialized: true,
          frameDropPolicyCalls: frameDropPolicyCalls,
        ),
      ],
    );
    addTearDown(container.dispose);

    await _pumpViewportOnlyBounded(tester, container);

    final toggleFinder = find.byKey(
      const ValueKey('viewport-preview-frame-drop-toggle'),
    );
    expect(toggleFinder, findsOneWidget);
    expect(tester.widget<EditorSwitch>(toggleFinder).value, isTrue);

    await tester.tap(toggleFinder);
    await tester.pump();
    await tester.pump();

    expect(tester.widget<EditorSwitch>(toggleFinder).value, isFalse);
    expect(frameDropPolicyCalls, contains(false));
    expect(preferencesStore.preferences.allowPreviewFrameDropping, isFalse);
  });

  testWidgets(
    'transform tool shows floating transform controls when selected',
    (WidgetTester tester) async {
      final container = ProviderContainer.test(
        overrides: [readyEngineServiceOverride(initialized: true)],
      );
      addTearDown(container.dispose);
      await pumpAnimationApp(tester, container: container);

      // The default tool is now Selection (cursor); the floating transform
      // window only appears once the user explicitly switches to the
      // transform tool.
      expect(
        find.byKey(const ValueKey('viewport-transform-floating-window')),
        findsNothing,
      );

      container
          .read(toolbarControllerProvider.notifier)
          .selectTool(ToolId.transform);
      await tester.pumpAndSettle();

      expect(
        find.byKey(const ValueKey('viewport-transform-floating-window')),
        findsOneWidget,
      );
    },
  );

  testWidgets('transform controls open bottom right of viewport', (
    WidgetTester tester,
  ) async {
    final container = ProviderContainer.test(
      overrides: [readyEngineServiceOverride(initialized: true)],
    );
    addTearDown(container.dispose);
    await _pumpViewportOnly(tester, container);

    container
        .read(toolbarControllerProvider.notifier)
        .selectTool(ToolId.transform);
    await tester.pumpAndSettle();

    final surface = find.byKey(
      const ValueKey('viewport-transform-floating-window-surface'),
    );
    final viewport = find.byKey(const ValueKey('viewport-input-listener-1'));
    final surfaceTopLeft = tester.getTopLeft(surface);
    final surfaceSize = tester.getSize(surface);
    final viewportTopLeft = tester.getTopLeft(viewport);
    final viewportSize = tester.getSize(viewport);

    expect(
      surfaceTopLeft.dx,
      closeTo(
        viewportTopLeft.dx + viewportSize.width - 12 - surfaceSize.width,
        0.1,
      ),
    );
    expect(
      surfaceTopLeft.dy,
      closeTo(
        viewportTopLeft.dy + viewportSize.height - 12 - surfaceSize.height,
        0.1,
      ),
    );
  });

  testWidgets('dragging transform controls does not post viewport pointer', (
    WidgetTester tester,
  ) async {
    final pointerEvents = <EnginePointerEvent>[];
    final container = _viewportInputContainer(pointerEvents: pointerEvents);
    addTearDown(container.dispose);
    await _pumpViewportOnly(tester, container);

    container
        .read(toolbarControllerProvider.notifier)
        .selectTool(ToolId.transform);
    await tester.pumpAndSettle();

    final surface = find.byKey(
      const ValueKey('viewport-transform-floating-window-surface'),
    );
    final before = tester.getTopLeft(surface);
    pointerEvents.clear();
    await tester.drag(
      find.byKey(const ValueKey('viewport-transform-floating-window-titlebar')),
      const Offset(-34, -22),
    );
    await tester.pump();

    final after = tester.getTopLeft(surface);
    expect(after.dx, lessThan(before.dx));
    expect(after.dy, lessThan(before.dy));
    expect(pointerEvents, isEmpty);
  });

  testWidgets('transform controls update viewport transform state', (
    WidgetTester tester,
  ) async {
    final container = ProviderContainer.test(
      overrides: [readyEngineServiceOverride(initialized: true)],
    );
    addTearDown(container.dispose);
    await pumpAnimationApp(tester, container: container);
    container
        .read(toolbarControllerProvider.notifier)
        .selectTool(ToolId.transform);
    await tester.pump();

    final modeSelect = tester.widget<shadcn.Select<ViewportTransformMode>>(
      find.byKey(const ValueKey('viewport-transform-mode-select')),
    );
    modeSelect.onChanged?.call(ViewportTransformMode.scale);
    await tester.pump();

    final spaceSelect = tester.widget<shadcn.Select<ViewportTransformSpace>>(
      find.byKey(const ValueKey('viewport-transform-space-select')),
    );
    spaceSelect.onChanged?.call(ViewportTransformSpace.world);
    await tester.pump();

    final snapSwitch = tester.widget<EditorSwitch>(
      find.byKey(const ValueKey('viewport-transform-snap-switch')),
    );
    snapSwitch.onChanged(true);
    await tester.pump();

    final switchWidget = tester.widget<EditorSwitch>(
      find.byKey(
        const ValueKey('viewport-transform-pivot-compensation-switch'),
      ),
    );
    switchWidget.onChanged(false);
    await tester.pump();

    final transformState = container
        .read(viewportPanelControllerProvider)
        .transformTool;
    expect(transformState.mode, ViewportTransformMode.scale);
    expect(transformState.space, ViewportTransformSpace.world);
    expect(transformState.snapEnabled, isTrue);
    expect(transformState.pivotCompensationEnabled, isFalse);
  });

  testWidgets('cel target hides space and pivot compensation controls', (
    WidgetTester tester,
  ) async {
    final layer = _layer(id: 10);
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [layer],
          projectSnapshot: _twoCompositionSnapshot(),
        ),
      ],
    );
    addTearDown(container.dispose);
    await pumpAnimationApp(tester, container: container);

    container
        .read(viewportPanelControllerProvider.notifier)
        .applyProjectSnapshot(_twoCompositionSnapshot());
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
    container
        .read(toolbarControllerProvider.notifier)
        .selectTool(ToolId.transform);
    await tester.pump();

    await container
        .read(timelinePanelControllerProvider.notifier)
        .setTransformTarget(TimelineTransformTarget.cel);
    await tester.pump();

    expect(find.text('Target'), findsOneWidget);
    expect(find.text('Artwork'), findsWidgets);
    expect(
      find.byKey(const ValueKey('viewport-transform-space-select')),
      findsNothing,
    );
    expect(
      find.byKey(
        const ValueKey('viewport-transform-pivot-compensation-switch'),
      ),
      findsNothing,
    );
    expect(
      find.byKey(
        const ValueKey('viewport-transform-maintain-aspect-ratio-switch'),
      ),
      findsOneWidget,
    );
  });

  testWidgets('transform tool defaults to artwork target for raster drawings', (
    WidgetTester tester,
  ) async {
    final layer = _layer(id: 10);
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [layer],
          projectSnapshot: _twoCompositionSnapshot(),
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

    expect(
      container.read(timelinePanelControllerProvider).transformTarget,
      TimelineTransformTarget.cel,
    );
    expect(find.text('Frame'), findsWidgets);
    expect(find.text('Artwork'), findsWidgets);
    expect(
      find.byKey(const ValueKey('viewport-transform-target-frame-only-value')),
      findsNothing,
    );
  });

  testWidgets('transform tool shows frame-only target when artwork is absent', (
    WidgetTester tester,
  ) async {
    final layer = _layer(id: 10);
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [layer],
          projectSnapshot: _twoCompositionSnapshot(),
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
          timeline: _blankRasterTimeline(layer),
        );

    await container
        .read(editorToolCoordinatorProvider)
        .selectTool(ToolId.transform);
    await tester.pumpAndSettle();

    expect(
      container.read(timelinePanelControllerProvider).transformTarget,
      TimelineTransformTarget.layer,
    );
    expect(
      find.byKey(const ValueKey('viewport-transform-target-frame-only-value')),
      findsOneWidget,
    );
  });

  testWidgets(
    'transform pick activates layer and artwork scope on pointer down',
    (WidgetTester tester) async {
      final pointerEvents = <EnginePointerEvent>[];
      final activeLayerCalls = <EngineSetActiveLayerCall>[];
      final viewportTransformPickCalls = <EngineViewportTransformPickCall>[];
      final frontLayer = _layer(id: 10, kind: EngineLayerKind.raster);
      final backLayer = _layer(id: 20, kind: EngineLayerKind.raster);
      final timeline = EngineCompositionTimelineSnapshot(
        compositionId: 1,
        activeLayerId: 10,
        activeFrame: 0,
        durationFrames: 600,
        fpsNumerator: 24,
        fpsDenominator: 1,
        rasterLayers: [
          EngineRasterLayerTimelineSnapshot(
            compositionId: 1,
            layerId: 10,
            creationMode: EngineExposureCreationMode.holdUntilNext,
            fixedExposureLength: 1,
            preBehavior: EnginePrePostBehavior.none,
            postBehavior: EnginePrePostBehavior.none,
            exposures: [
              EngineExposureSpanSnapshot(
                compositionId: 1,
                layerId: 10,
                start: 0,
                length: 600,
                drawingId: 11,
                isBlank: false,
              ),
            ],
          ),
          EngineRasterLayerTimelineSnapshot(
            compositionId: 1,
            layerId: 20,
            creationMode: EngineExposureCreationMode.holdUntilNext,
            fixedExposureLength: 1,
            preBehavior: EnginePrePostBehavior.none,
            postBehavior: EnginePrePostBehavior.none,
            exposures: [
              EngineExposureSpanSnapshot(
                compositionId: 1,
                layerId: 20,
                start: 0,
                length: 600,
                drawingId: 42,
                isBlank: false,
              ),
            ],
          ),
        ],
      );
      final container = ProviderContainer.test(
        overrides: [
          readyEngineServiceOverride(
            initialized: true,
            pointerEvents: pointerEvents,
            activeLayerCalls: activeLayerCalls,
            viewportTransformPickCalls: viewportTransformPickCalls,
            onViewportTransformPick: (_) async =>
                const EngineViewportTransformPickResult(
                  compositionId: 1,
                  layerId: 20,
                  layerKind: EngineLayerKind.raster,
                  scope: EngineViewportTransformPickScope.artwork,
                  targetKind: EngineTransformTargetKind.sourceInstance,
                  sourceInstanceId: 42,
                  drawingId: 42,
                ),
            timelineLayers: [frontLayer, backLayer],
            projectSnapshot: _twoCompositionSnapshot(),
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
              layers: [frontLayer, backLayer],
            ),
            timeline: timeline,
          );
      await tester.pumpAndSettle();
      await container
          .read(editorToolCoordinatorProvider)
          .selectTool(ToolId.transform);
      await tester.pumpAndSettle();

      final target = find.byKey(const ValueKey('viewport-input-listener-1'));
      final listener = tester.widget<Listener>(target);
      listener.onPointerDown?.call(
        PointerDownEvent(
          pointer: 7,
          kind: PointerDeviceKind.mouse,
          position: const Offset(48, 48),
          buttons: kPrimaryMouseButton,
        ),
      );
      await tester.pumpAndSettle();

      expect(viewportTransformPickCalls, hasLength(1));
      expect(
        viewportTransformPickCalls.single.coordinateSpace,
        EnginePointerCoordinateSpace.engineOutputPixels,
      );
      expect(activeLayerCalls, hasLength(1));
      expect(activeLayerCalls.single.layerId, 20);
      expect(container.read(timelinePanelControllerProvider).activeLayerId, 20);
      expect(
        container.read(timelinePanelControllerProvider).transformTarget,
        TimelineTransformTarget.cel,
      );
      expect(
        find.byKey(const ValueKey('viewport-transform-floating-window')),
        findsOneWidget,
      );
      expect(
        pointerEvents.map((event) => event.type),
        contains(EnginePointerEventType.down),
      );
    },
  );

  testWidgets('cursor middle mouse drag pans viewport', (
    WidgetTester tester,
  ) async {
    final pointerEvents = <EnginePointerEvent>[];
    final viewportPanCalls = <EngineViewportPanCall>[];
    final container = _viewportInputContainer(
      pointerEvents: pointerEvents,
      viewportPanCalls: viewportPanCalls,
      selectedTool: ToolId.cursor,
    );
    addTearDown(container.dispose);
    await _pumpViewportOnly(tester, container);

    final target = find.byKey(const ValueKey('viewport-input-listener-1'));
    final listener = tester.widget<Listener>(target);
    listener.onPointerDown?.call(
      PointerDownEvent(
        pointer: 9,
        kind: PointerDeviceKind.mouse,
        position: const Offset(120, 120),
        buttons: kMiddleMouseButton,
      ),
    );
    listener.onPointerMove?.call(
      const PointerMoveEvent(
        pointer: 9,
        kind: PointerDeviceKind.mouse,
        position: Offset(144, 132),
        delta: Offset(24, 12),
        buttons: kMiddleMouseButton,
      ),
    );
    listener.onPointerUp?.call(
      const PointerUpEvent(
        pointer: 9,
        kind: PointerDeviceKind.mouse,
        position: Offset(144, 132),
        buttons: kMiddleMouseButton,
      ),
    );
    await tester.pump();

    expect(pointerEvents, isEmpty);
    expect(viewportPanCalls, hasLength(1));
    expect(viewportPanCalls.single.outputDx, isNonZero);
    expect(viewportPanCalls.single.outputDy, isNonZero);
  });

  testWidgets('transform tool empty click keeps transform tool active', (
    WidgetTester tester,
  ) async {
    final pointerEvents = <EnginePointerEvent>[];
    final layer = _layer(id: 10);
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          pointerEvents: pointerEvents,
          timelineLayers: [layer],
          projectSnapshot: _twoCompositionSnapshot(),
          onViewportTransformPick: (_) async => null,
        ),
      ],
    );
    addTearDown(container.dispose);
    await _pumpViewportOnly(tester, container);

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

    expect(
      find.byKey(const ValueKey('viewport-transform-floating-window')),
      findsOneWidget,
    );

    final target = find.byKey(const ValueKey('viewport-input-listener-1'));
    final listener = tester.widget<Listener>(target);
    listener.onPointerDown?.call(
      PointerDownEvent(
        pointer: 8,
        kind: PointerDeviceKind.mouse,
        position: const Offset(12, 12),
        buttons: kPrimaryMouseButton,
      ),
    );
    await tester.pumpAndSettle();

    expect(
      container.read(toolbarControllerProvider).selectedTool,
      ToolId.transform,
    );
    expect(
      find.byKey(const ValueKey('viewport-transform-floating-window')),
      findsOneWidget,
    );
    expect(
      pointerEvents.where((event) => event.type == EnginePointerEventType.down),
      isEmpty,
    );
  });

  testWidgets(
    'transform tool retargets to artwork before forwarding pointer down',
    (WidgetTester tester) async {
      final overlayCalls = <EngineTransformOverlaySettingsCall>[];
      final pointerEvents = <EnginePointerEvent>[];
      final layer = _layer(id: 10);
      final container = ProviderContainer.test(
        overrides: [
          readyEngineServiceOverride(
            initialized: true,
            pointerEvents: pointerEvents,
            timelineLayers: [layer],
            projectSnapshot: _twoCompositionSnapshot(),
            transformOverlaySettingsCalls: overlayCalls,
            onViewportTransformPick: (_) async =>
                const EngineViewportTransformPickResult(
                  compositionId: 1,
                  layerId: 10,
                  layerKind: EngineLayerKind.raster,
                  scope: EngineViewportTransformPickScope.artwork,
                  targetKind: EngineTransformTargetKind.sourceInstance,
                  sourceInstanceId: 42,
                  drawingId: 42,
                ),
          ),
        ],
      );
      addTearDown(container.dispose);
      await _pumpViewportOnly(tester, container);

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
      // The default tool is now Selection (cursor); the test exercises
      // the transform tool's retarget-to-artwork behaviour, so we must
      // switch the tool explicitly.
      container
          .read(toolbarControllerProvider.notifier)
          .selectTool(ToolId.transform);
      await tester.pumpAndSettle();
      await container
          .read(editorToolCoordinatorProvider)
          .selectTool(ToolId.transform);
      await container
          .read(timelinePanelControllerProvider.notifier)
          .setTransformTarget(TimelineTransformTarget.layer);

      final target = find.byKey(const ValueKey('viewport-input-listener-1'));
      final listener = tester.widget<Listener>(target);
      listener.onPointerDown?.call(
        PointerDownEvent(
          pointer: 11,
          kind: PointerDeviceKind.mouse,
          position: const Offset(48, 48),
          buttons: kPrimaryMouseButton,
        ),
      );
      await tester.pumpAndSettle();

      expect(overlayCalls, isNotEmpty);
      expect(
        container.read(timelinePanelControllerProvider).transformTarget,
        TimelineTransformTarget.cel,
      );
      expect(
        overlayCalls.last.settings.targetKind,
        EngineTransformTargetKind.sourceInstance,
      );
      expect(
        pointerEvents.map((event) => event.type),
        contains(EnginePointerEventType.down),
      );
    },
  );

  testWidgets(
    'no-project viewport shows startup actions without overlay card',
    (WidgetTester tester) async {
      await pumpAnimationApp(tester, projectReady: false, initialized: true);

      expect(
        find.byKey(const ValueKey('viewport-empty-project-actions')),
        findsOneWidget,
      );
      expect(find.text('Open Project'), findsOneWidget);
      expect(find.text('New Project'), findsOneWidget);
      expect(find.text('New Project from footage'), findsOneWidget);
      expect(
        find.byKey(const ValueKey('project-startup-overlay')),
        findsNothing,
      );
    },
  );

  testWidgets('no-project viewport shows restore tile for last project', (
    WidgetTester tester,
  ) async {
    await tester.pumpWidget(
      ProviderScope(
        child: shadcn.ShadcnApp(
          theme: shadcn.ThemeData.dark(
            colorScheme: shadcn.ColorSchemes.darkSlate,
            platform: TargetPlatform.windows,
          ),
          home: const EditorComponentThemes(
            child: SizedBox(
              width: 720,
              height: 320,
              child: Stack(
                children: [
                  ViewportEmptyProjectActions(
                    engineInitialized: true,
                    busy: false,
                    restoreCandidateLoading: false,
                    lastProjectPath: r'D:\projects\last_scene.animproj',
                  ),
                ],
              ),
            ),
          ),
        ),
      ),
    );
    await tester.pump();

    expect(
      find.byKey(const ValueKey('viewport-restore-last-project')),
      findsOneWidget,
    );
    expect(find.text('Restore Last Project'), findsOneWidget);
    expect(find.text('last_scene.animproj'), findsOneWidget);
  });

  testWidgets('viewport requests restore candidate only with no open project', (
    WidgetTester tester,
  ) async {
    final readyStore = _CountingSessionStore();
    final readyContainer = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(initialized: true),
        projectSessionStoreProvider.overrideWithValue(readyStore),
      ],
    );
    addTearDown(readyContainer.dispose);

    await pumpAnimationApp(tester, container: readyContainer);

    expect(readyStore.loadCount, 0);

    final emptyStore = _CountingSessionStore();
    final emptyContainer = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(projectReady: false, initialized: true),
        projectSessionStoreProvider.overrideWithValue(emptyStore),
      ],
    );
    addTearDown(emptyContainer.dispose);

    await pumpAnimationApp(tester, container: emptyContainer);

    expect(emptyStore.loadCount, 1);
  });

  testWidgets('new project viewport action opens floating project window', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(tester, projectReady: false, initialized: true);

    await tester.tap(find.byKey(const ValueKey('viewport-new-project')));
    await tester.pumpAndSettle();

    expect(
      find.byKey(const ValueKey('project-floating-window')),
      findsOneWidget,
    );
    expect(find.text('New Project'), findsWidgets);
    expect(find.text('Create Project'), findsOneWidget);
  });

  testWidgets('project window can be dragged as floating window', (
    WidgetTester tester,
  ) async {
    await tester.binding.setSurfaceSize(const Size(1200, 800));
    addTearDown(() => tester.binding.setSurfaceSize(null));

    await pumpAnimationApp(tester, projectReady: false, initialized: true);

    await tester.tap(find.byKey(const ValueKey('viewport-new-project')));
    await tester.pumpAndSettle();

    final surface = find.byKey(
      const ValueKey('project-floating-window-surface'),
    );
    final surfaceBefore = tester.getTopLeft(surface);
    final titleBar = find.byKey(
      const ValueKey('project-floating-window-titlebar'),
    );

    await tester.drag(titleBar, const Offset(-30, -20));
    await tester.pump();

    final surfaceAfter = tester.getTopLeft(surface);
    expect(surfaceAfter.dx, lessThan(surfaceBefore.dx));
    expect(surfaceAfter.dy, lessThan(surfaceBefore.dy));
  });

  testWidgets('project window entrance scales without changing center', (
    WidgetTester tester,
  ) async {
    await tester.binding.setSurfaceSize(const Size(1200, 800));
    addTearDown(() => tester.binding.setSurfaceSize(null));

    await pumpAnimationApp(tester, projectReady: false, initialized: true);

    await tester.tap(find.byKey(const ValueKey('viewport-new-project')));
    await tester.pump();

    final surface = find.byKey(
      const ValueKey('project-floating-window-surface'),
    );
    expect(surface, findsNothing);

    await tester.pump();
    expect(surface, findsOneWidget);
    final centerAtEntrance = tester.getCenter(surface);

    await tester.pump(const Duration(milliseconds: 70));
    final centerDuringScale = tester.getCenter(surface);

    await tester.pumpAndSettle();
    final centerAfterScale = tester.getCenter(surface);

    expect((centerDuringScale - centerAtEntrance).distance, lessThan(0.1));
    expect((centerAfterScale - centerAtEntrance).distance, lessThan(0.1));
  });

  testWidgets('disabled footage action does not open project window', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(tester, projectReady: false, initialized: true);

    await tester.tap(
      find.byKey(const ValueKey('viewport-new-project-from-footage')),
      warnIfMissed: false,
    );
    await tester.pumpAndSettle();

    expect(find.byKey(const ValueKey('project-floating-window')), findsNothing);
  });

  testWidgets('zooming viewport does not resize native output surface', (
    WidgetTester tester,
  ) async {
    tester.view.devicePixelRatio = 1.0;
    await tester.binding.setSurfaceSize(const Size(1400, 900));
    addTearDown(() {
      tester.view.resetDevicePixelRatio();
      tester.binding.setSurfaceSize(null);
    });

    final resizeCalls = <EngineResizeCall>[];
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(initialized: true, resizeCalls: resizeCalls),
      ],
    );
    addTearDown(container.dispose);

    await pumpAnimationApp(tester, container: container);
    resizeCalls.clear();

    final viewportSize = tester.getSize(find.byType(ViewportPanel));
    container
        .read(viewportPanelControllerProvider.notifier)
        .zoomAt(
          anchorLogical: Offset(
            viewportSize.width * 0.5,
            viewportSize.height * 0.5,
          ),
          zoomFactor: 1000.0,
        );
    await tester.pump();
    await tester.pump();

    expect(resizeCalls, isEmpty);
  });

  testWidgets('viewport syncs camera context and routes zoom command', (
    WidgetTester tester,
  ) async {
    tester.view.devicePixelRatio = 1.0;
    await tester.binding.setSurfaceSize(const Size(1200, 800));
    addTearDown(() {
      tester.view.resetDevicePixelRatio();
      tester.binding.setSurfaceSize(null);
    });

    final cameraContextCalls = <EngineViewportCameraContextCall>[];
    final zoomCalls = <EngineViewportZoomCall>[];
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          viewportCameraContextCalls: cameraContextCalls,
          viewportZoomCalls: zoomCalls,
        ),
      ],
    );
    addTearDown(container.dispose);

    await pumpAnimationApp(tester, container: container);
    await tester.pump();

    expect(cameraContextCalls, isNotEmpty);
    final initial = cameraContextCalls.last.context;
    expect(initial.viewportWidth, greaterThan(0));
    expect(initial.viewportHeight, greaterThan(0));
    expect(initial.compositionWidth, 1920);
    expect(initial.compositionHeight, 1080);

    final viewportSize = tester.getSize(find.byType(ViewportPanel));
    container
        .read(viewportPanelControllerProvider.notifier)
        .zoomAt(
          anchorLogical: Offset(
            viewportSize.width * 0.5,
            viewportSize.height * 0.5,
          ),
          zoomFactor: 1.6,
        );
    await tester.pump();
    await tester.pump();

    expect(zoomCalls, isNotEmpty);
    expect(zoomCalls.last.zoomFactor, 1.6);
  });

  testWidgets('viewport output resize coalesces while resize is in flight', (
    WidgetTester tester,
  ) async {
    tester.view.devicePixelRatio = 1.0;
    await tester.binding.setSurfaceSize(const Size(1400, 900));
    addTearDown(() {
      tester.view.resetDevicePixelRatio();
      tester.binding.setSurfaceSize(null);
    });

    final resizeCalls = <EngineResizeCall>[];
    Completer<void>? resizeGate;
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          resizeCalls: resizeCalls,
          onResizeOutput: () {
            final gate = resizeGate;
            return gate == null ? Future<void>.value() : gate.future;
          },
        ),
      ],
    );
    addTearDown(container.dispose);

    await pumpAnimationApp(tester, container: container);
    resizeCalls.clear();

    resizeGate = Completer<void>();

    await tester.binding.setSurfaceSize(const Size(1200, 800));
    await tester.pump();
    expect(resizeCalls, hasLength(1));

    await tester.binding.setSurfaceSize(const Size(1000, 700));
    await tester.pump();
    await tester.binding.setSurfaceSize(const Size(1100, 750));
    await tester.pump();
    expect(resizeCalls, hasLength(1));

    resizeGate.complete();
    resizeGate = null;
    await tester.pumpAndSettle();

    expect(resizeCalls, hasLength(2));
    final finalViewportSize = tester.getSize(
      find.byKey(const ValueKey('viewport-input-listener-1')),
    );
    expect(resizeCalls.last.width, finalViewportSize.width.round());
    expect(resizeCalls.last.height, finalViewportSize.height.round());
  });

  testWidgets('dropping non-root composition into viewport creates layer', (
    WidgetTester tester,
  ) async {
    final createLayerCalls = <EngineCreateCompositionLayerCall>[];
    final activeLayerCalls = <EngineSetActiveLayerCall>[];
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          projectSnapshot: _twoCompositionSnapshot(),
          createCompositionLayerCalls: createLayerCalls,
          activeLayerCalls: activeLayerCalls,
        ),
      ],
    );
    addTearDown(container.dispose);
    await _pumpMediaAndViewport(tester, container);
    container.read(toolbarControllerProvider.notifier).selectTool(ToolId.brush);
    await tester.pumpAndSettle();

    final source = find.byKey(const ValueKey('media-composition-drag-2'));
    final target = find.byKey(const ValueKey('viewport-input-listener-1'));
    await tester.drag(
      source,
      tester.getCenter(target) - tester.getCenter(source),
    );
    await tester.pumpAndSettle();

    expect(createLayerCalls, hasLength(1));
    expect(createLayerCalls.single.compositionId, 1);
    expect(createLayerCalls.single.sourceCompositionId, 2);
    expect(activeLayerCalls, hasLength(1));
    expect(activeLayerCalls.single.layerId, 100);
  });

  testWidgets('dropping imported media into viewport creates media layer', (
    WidgetTester tester,
  ) async {
    final createMediaLayerCalls = <EngineCreateMediaLayerCall>[];
    final snapshot = _twoCompositionSnapshot(importedMedia: [_importedStill()]);
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          projectSnapshot: snapshot,
          createMediaLayerCalls: createMediaLayerCalls,
        ),
      ],
    );
    addTearDown(container.dispose);
    await _pumpMediaAndViewport(tester, container);
    container.read(toolbarControllerProvider.notifier).selectTool(ToolId.brush);
    await tester.pumpAndSettle();

    await tester.tap(find.byKey(const ValueKey('media-folder-imported')));
    await tester.pump(const Duration(milliseconds: 60));
    await tester.tap(find.byKey(const ValueKey('media-folder-imported')));
    await tester.pumpAndSettle();

    final source = find.byKey(const ValueKey('media-import-tile-1'));
    final target = find.byKey(const ValueKey('viewport-input-listener-1'));
    await tester.drag(
      source,
      tester.getCenter(target) - tester.getCenter(source),
    );
    await tester.pumpAndSettle();

    expect(createMediaLayerCalls, hasLength(1));
    expect(createMediaLayerCalls.single.compositionId, 1);
    expect(
      createMediaLayerCalls.single.primaryUri,
      'file:///D:/media/still.png',
    );
    final timeline = container.read(timelinePanelControllerProvider);
    expect(timeline.activeCompositionId, 1);
    expect(timeline.layers, hasLength(1));
    expect(timeline.layers.single.kind, EngineLayerKind.media);
    expect(timeline.layers.single.name, 'still.png');
  });

  testWidgets(
    'dropping imported video with audio into viewport creates both layers',
    (WidgetTester tester) async {
      final createMediaLayerCalls = <EngineCreateMediaLayerCall>[];
      final createAudioLayerCalls = <EngineCreateAudioLayerCall>[];
      final snapshot = _twoCompositionSnapshot(
        importedMedia: [_importedVideo()],
      );
      final container = ProviderContainer.test(
        overrides: [
          readyEngineServiceOverride(
            initialized: true,
            projectSnapshot: snapshot,
            createMediaLayerCalls: createMediaLayerCalls,
            createAudioLayerCalls: createAudioLayerCalls,
          ),
        ],
      );
      addTearDown(container.dispose);
      await _pumpMediaAndViewport(tester, container);
      container
          .read(toolbarControllerProvider.notifier)
          .selectTool(ToolId.brush);
      await tester.pumpAndSettle();

      await tester.tap(find.byKey(const ValueKey('media-folder-imported')));
      await tester.pump(const Duration(milliseconds: 60));
      await tester.tap(find.byKey(const ValueKey('media-folder-imported')));
      await tester.pumpAndSettle();

      final source = find.byKey(const ValueKey('media-import-tile-2'));
      final target = find.byKey(const ValueKey('viewport-input-listener-1'));
      await tester.drag(
        source,
        tester.getCenter(target) - tester.getCenter(source),
      );
      await tester.pumpAndSettle();

      expect(createMediaLayerCalls, hasLength(1));
      expect(createAudioLayerCalls, hasLength(1));
      expect(createAudioLayerCalls.single.sourceId, 2);
      expect(createAudioLayerCalls.single.streamIndex, 1);
      final timeline = container.read(timelinePanelControllerProvider);
      expect(timeline.layers.map((layer) => layer.kind), [
        EngineLayerKind.media,
        EngineLayerKind.audio,
      ]);
    },
  );

  testWidgets('visible active raster layer forwards brush stroke', (
    WidgetTester tester,
  ) async {
    final pointerEvents = <EnginePointerEvent>[];
    final container = _viewportInputContainer(pointerEvents: pointerEvents);
    addTearDown(container.dispose);
    await _pumpViewportOnly(tester, container);

    await _strokeViewport(tester);

    expect(pointerEvents.map((event) => event.type), [
      EnginePointerEventType.down,
      EnginePointerEventType.move,
      EnginePointerEventType.up,
    ]);
  });

  testWidgets('hidden active raster layer does not forward brush input', (
    WidgetTester tester,
  ) async {
    final pointerEvents = <EnginePointerEvent>[];
    final container = _viewportInputContainer(
      pointerEvents: pointerEvents,
      visible: false,
    );
    addTearDown(container.dispose);
    await _pumpViewportOnly(tester, container);

    await _strokeViewport(tester);

    expect(pointerEvents, isEmpty);
  });

  testWidgets('active raster layer outside frame range blocks brush input', (
    WidgetTester tester,
  ) async {
    final pointerEvents = <EnginePointerEvent>[];
    final container = _viewportInputContainer(
      pointerEvents: pointerEvents,
      startFrame: 5,
      endFrameExclusive: 12,
    );
    addTearDown(container.dispose);
    await _pumpViewportOnly(tester, container);

    await _strokeViewport(tester);

    expect(pointerEvents, isEmpty);
  });

  testWidgets('hiding active layer mid-stroke posts cancel once', (
    WidgetTester tester,
  ) async {
    final pointerEvents = <EnginePointerEvent>[];
    final container = _viewportInputContainer(pointerEvents: pointerEvents);
    addTearDown(container.dispose);
    await _pumpViewportOnly(tester, container);

    final gesture = await tester.createGesture(kind: PointerDeviceKind.mouse);
    addTearDown(gesture.removePointer);
    final target = find.byKey(const ValueKey('viewport-input-listener-1'));
    await gesture.down(tester.getCenter(target));
    await tester.pump();

    container
        .read(timelinePanelControllerProvider.notifier)
        .applyActiveCompositionLayers(
          EngineCompositionLayerList(
            compositionId: 1,
            activeLayerId: 10,
            layers: [_layer(id: 10, visible: false)],
          ),
        );
    await tester.pump();
    await gesture.moveBy(const Offset(8, 0));
    await gesture.up();
    await tester.pump();

    expect(pointerEvents.map((event) => event.type), [
      EnginePointerEventType.down,
      EnginePointerEventType.cancel,
    ]);
  });

  testWidgets('switching composition mid-stroke posts cancel once', (
    WidgetTester tester,
  ) async {
    final pointerEvents = <EnginePointerEvent>[];
    final container = _viewportInputContainer(pointerEvents: pointerEvents);
    addTearDown(container.dispose);
    await _pumpViewportOnly(tester, container);

    final gesture = await tester.createGesture(kind: PointerDeviceKind.mouse);
    addTearDown(gesture.removePointer);
    final target = find.byKey(const ValueKey('viewport-input-listener-1'));
    await gesture.down(tester.getCenter(target));
    await tester.pump();

    container
        .read(viewportPanelControllerProvider.notifier)
        .applyProjectSnapshot(_twoCompositionSnapshot(activeCompositionId: 2));
    container
        .read(timelinePanelControllerProvider.notifier)
        .applyActiveCompositionLayers(
          EngineCompositionLayerList(
            compositionId: 2,
            activeLayerId: 20,
            layers: [_layer(compositionId: 2, id: 20)],
          ),
        );
    await tester.pump();
    await gesture.moveBy(const Offset(8, 0));
    await gesture.up();
    await tester.pump();

    expect(pointerEvents.map((event) => event.type), [
      EnginePointerEventType.down,
      EnginePointerEventType.cancel,
    ]);
    expect(
      find.byKey(const ValueKey('viewport-input-listener-2')),
      findsOneWidget,
    );
  });

  testWidgets('stale viewport pointer callback after unmount is ignored', (
    WidgetTester tester,
  ) async {
    final pointerEvents = <EnginePointerEvent>[];
    final container = _viewportInputContainer(pointerEvents: pointerEvents);
    addTearDown(container.dispose);
    await _pumpViewportOnly(tester, container);

    final listener = tester.widget<Listener>(
      find.byKey(const ValueKey('viewport-input-listener-1')),
    );
    listener.onPointerDown?.call(
      const PointerDownEvent(pointer: 7, position: Offset(240, 160)),
    );
    await tester.pumpWidget(const SizedBox.shrink());

    Object? staleCallbackError;
    try {
      listener.onPointerCancel?.call(
        const PointerCancelEvent(pointer: 7, position: Offset(240, 160)),
      );
    } catch (error) {
      staleCallbackError = error;
    }

    expect(staleCallbackError, isNull);
    expect(pointerEvents.map((event) => event.type), [
      EnginePointerEventType.down,
    ]);
  });
}

class _CountingSessionStore extends ProjectSessionStore {
  int loadCount = 0;

  @override
  Future<ProjectSessionState> loadSession() async {
    loadCount += 1;
    return const ProjectSessionState();
  }
}

class _MemoryEditorPreferencesStore extends EditorPreferencesStore {
  _MemoryEditorPreferencesStore({EditorPreferences? initialPreferences})
    : preferences = initialPreferences ?? EditorPreferences.defaults();

  EditorPreferences preferences;

  @override
  Future<EditorPreferences> loadPreferences() async => preferences;

  @override
  Future<void> savePreferences(EditorPreferences preferences) async {
    this.preferences = preferences;
  }
}

Future<void> _pumpMediaAndViewport(
  WidgetTester tester,
  ProviderContainer container,
) async {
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
            width: 920,
            height: 420,
            child: Row(
              children: [
                SizedBox(width: 340, child: RightMediaPanel()),
                Expanded(child: ViewportPanel()),
              ],
            ),
          ),
        ),
      ),
    ),
  );
  await tester.pumpAndSettle();
}

Future<void> _pumpViewportOnly(
  WidgetTester tester,
  ProviderContainer container,
) async {
  await _pumpViewportOnlyWidget(tester, container);
  await tester.pumpAndSettle();
}

Future<void> _pumpViewportOnlyBounded(
  WidgetTester tester,
  ProviderContainer container,
) async {
  await _pumpViewportOnlyWidget(tester, container);
  await tester.pump();
  await tester.pump(const Duration(milliseconds: 50));
}

Future<void> _pumpViewportOnlyWidget(
  WidgetTester tester,
  ProviderContainer container,
) async {
  await tester.pumpWidget(
    UncontrolledProviderScope(
      container: container,
      child: shadcn.ShadcnApp(
        theme: shadcn.ThemeData.dark(
          colorScheme: shadcn.ColorSchemes.darkSlate,
          platform: TargetPlatform.windows,
        ),
        home: const EditorComponentThemes(
          child: SizedBox(width: 480, height: 320, child: ViewportPanel()),
        ),
      ),
    ),
  );
}

Future<void> _strokeViewport(WidgetTester tester) async {
  final gesture = await tester.createGesture(kind: PointerDeviceKind.mouse);
  addTearDown(gesture.removePointer);
  final target = find.byKey(const ValueKey('viewport-input-listener-1'));
  await gesture.down(tester.getCenter(target));
  await gesture.moveBy(const Offset(8, 0));
  await gesture.up();
  await tester.pump();
}

ProviderContainer _viewportInputContainer({
  required List<EnginePointerEvent> pointerEvents,
  List<EngineViewportPanCall>? viewportPanCalls,
  ToolId selectedTool = ToolId.brush,
  bool visible = true,
  int startFrame = 0,
  int endFrameExclusive = 600,
}) {
  final layer = _layer(
    id: 10,
    visible: visible,
    startFrame: startFrame,
    endFrameExclusive: endFrameExclusive,
  );
  final container = ProviderContainer.test(
    overrides: [
      readyEngineServiceOverride(
        initialized: true,
        pointerEvents: pointerEvents,
        viewportPanCalls: viewportPanCalls,
        timelineLayers: [layer],
        projectSnapshot: _twoCompositionSnapshot(),
      ),
    ],
  );
  container.read(toolbarControllerProvider.notifier).selectTool(selectedTool);
  container
      .read(viewportPanelControllerProvider.notifier)
      .applyProjectSnapshot(_twoCompositionSnapshot());
  container
      .read(timelinePanelControllerProvider.notifier)
      .applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 10,
          layers: [layer],
        ),
      );
  return container;
}

EngineLayerSnapshot _layer({
  required int id,
  int compositionId = 1,
  bool visible = true,
  EngineLayerKind kind = EngineLayerKind.raster,
  int startFrame = 0,
  int endFrameExclusive = 600,
}) {
  return EngineLayerSnapshot(
    compositionId: compositionId,
    id: id,
    order: 0,
    kind: kind,
    name: 'Layer $id',
    visible: visible,
    locked: false,
    fxCount: 0,
    sourceCompositionId: 0,
    startFrame: startFrame,
    endFrameExclusive: endFrameExclusive,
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

EngineCompositionTimelineSnapshot _blankRasterTimeline(
  EngineLayerSnapshot layer,
) {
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
            drawingId: 0,
            isBlank: true,
          ),
        ],
      ),
    ],
  );
}

EngineProjectSnapshot _twoCompositionSnapshot({
  int activeCompositionId = 1,
  List<EngineImportedMediaSource> importedMedia =
      const <EngineImportedMediaSource>[],
}) {
  return EngineProjectSnapshot(
    defaultCompositionId: 1,
    activeCompositionId: activeCompositionId,
    importedMedia: importedMedia,
    compositions: const [
      EngineCompositionSnapshot(
        id: 1,
        name: 'Root Comp',
        width: 1920,
        height: 1080,
        fpsNumerator: 60,
        fpsDenominator: 1,
        durationFrames: 600,
        backgroundR: 1.0,
        backgroundG: 1.0,
        backgroundB: 1.0,
        backgroundA: 1.0,
      ),
      EngineCompositionSnapshot(
        id: 2,
        name: 'Nested Comp',
        width: 1280,
        height: 720,
        fpsNumerator: 24,
        fpsDenominator: 1,
        durationFrames: 240,
        backgroundR: 0.0,
        backgroundG: 0.0,
        backgroundB: 0.0,
        backgroundA: 1.0,
      ),
    ],
  );
}

EngineImportedMediaSource _importedStill() {
  return const EngineImportedMediaSource(
    sourceId: 1,
    sourceType: EngineMediaSourceType.staticImage,
    timingMode: EngineMediaTimingMode.useCompositionFps,
    alphaMode: EngineMediaAlphaMode.straight,
    hasVideo: false,
    hasAudio: false,
    canCreateMediaLayer: true,
    canCreateAudioLayer: false,
    audioSampleRate: 0,
    audioChannelCount: 0,
    streamIndex: 0,
    width: 1920,
    height: 1080,
    sourceFpsNumerator: 0,
    sourceFpsDenominator: 1,
    interpretFpsNumerator: 60,
    interpretFpsDenominator: 1,
    durationFrames: 1,
    defaultLayerDurationFrames: 1,
    sourceInFrame: 0,
    sourceOutFrameExclusive: 1,
    sourceInSeconds: 0,
    sourceOutSeconds: 0,
    audioDurationSeconds: 0,
    playbackRate: 1,
    sourceRevision: 1,
    primaryUri: 'file:///D:/media/still.png',
    displayName: 'still.png',
    sequencePattern: '',
    sequenceEntries: <String>[],
  );
}

EngineImportedMediaSource _importedVideo() {
  return const EngineImportedMediaSource(
    sourceId: 2,
    sourceType: EngineMediaSourceType.video,
    timingMode: EngineMediaTimingMode.preserveSourceTiming,
    alphaMode: EngineMediaAlphaMode.straight,
    hasVideo: true,
    hasAudio: true,
    canCreateMediaLayer: true,
    canCreateAudioLayer: true,
    audioStreamIndex: 1,
    audioSampleRate: 44100,
    audioChannelCount: 2,
    streamIndex: 1,
    width: 1920,
    height: 1080,
    sourceFpsNumerator: 24,
    sourceFpsDenominator: 1,
    interpretFpsNumerator: 24,
    interpretFpsDenominator: 1,
    durationFrames: 96,
    defaultLayerDurationFrames: 96,
    sourceInFrame: 0,
    sourceOutFrameExclusive: 96,
    sourceInSeconds: 0,
    sourceOutSeconds: 4,
    audioDurationSeconds: 4,
    playbackRate: 1,
    sourceRevision: 1,
    primaryUri: 'file:///D:/media/clip.mp4',
    displayName: 'clip.mp4',
    sequencePattern: '',
    sequenceEntries: <String>[],
  );
}
