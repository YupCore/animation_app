import 'package:animation_app/features/editor_shell/application/active_editor_window_controller.dart';
import 'package:animation_app/features/editor_shell/application/editor_dock_controller.dart';
import 'package:animation_app/features/editor_shell/application/editor_history_controller.dart';
import 'package:animation_app/features/editor_shell/application/editor_hotkey_controller.dart';
import 'package:animation_app/features/editor_shell/application/project_startup_controller.dart';
import 'package:animation_app/features/editor_shell/domain/editor_dock_models.dart';
import 'package:animation_app/features/editor_shell/domain/project_startup_state.dart';
import 'package:animation_app/features/editor_shell/domain/editor_history_models.dart';
import 'package:animation_app/features/right_panel/application/right_panel_brush_controller.dart';
import 'package:animation_app/features/timeline/application/timeline_selection_controller.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/domain/timeline_virtualization.dart';
import 'package:animation_app/features/toolbar/application/toolbar_controller.dart';
import 'package:animation_app/features/toolbar/domain/toolbar_models.dart';
import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/features/viewport/domain/viewport_output_size.dart';
import 'package:animation_app/features/viewport/domain/viewport_transform_tool.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:flutter/services.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';

import '../../../test_helpers/app_harness.dart';
import '../../../test_helpers/timeline_test_accessors.dart';

void main() {
  testWidgets('Ctrl+Q routes to app exit client', (tester) async {
    final exitClient = _FakeExitClient();
    final container = ProviderContainer(
      overrides: [
        readyEngineServiceOverride(initialized: true),
        editorAppExitClientProvider.overrideWithValue(exitClient),
      ],
    );
    addTearDown(container.dispose);
    await _pumpHotkeyHost(tester, container);

    await _sendShortcut(tester, LogicalKeyboardKey.keyQ, ctrl: true);

    expect(exitClient.quitCalls, 1);
  });

  testWidgets('Ctrl+Z and Ctrl+Y dispatch undo redo through history', (
    tester,
  ) async {
    final calls = <String>[];
    final container = ProviderContainer(
      overrides: [readyEngineServiceOverride(initialized: true)],
    );
    addTearDown(container.dispose);
    container
        .read(editorHistoryControllerProvider.notifier)
        .recordApplied(
          CallbackHistoryCommand(
            label: 'Test Edit',
            undo: (_) => calls.add('undo'),
            redo: (_) => calls.add('redo'),
          ),
        );
    await _pumpHotkeyHost(tester, container);

    await _sendShortcut(tester, LogicalKeyboardKey.keyZ, ctrl: true);
    await _sendShortcut(tester, LogicalKeyboardKey.keyY, ctrl: true);

    expect(calls, <String>['undo', 'redo']);
  });

  testWidgets(
    'timeline keyframe clipboard hotkeys paste and undo through selection changes',
    (tester) async {
      final layer = _layer(id: 12);
      final otherLayer = _layer(id: 13);
      final animatedGroups = {
        12: [
          _animatedGroup(
            layerId: 12,
            propertyId: TimelineTransformPropertyId.position,
            valuesByFrame: const {
              2: [10, 20],
              6: [30, 40],
            },
          ),
        ],
      };
      final container = ProviderContainer(
        overrides: [
          readyEngineServiceOverride(
            initialized: true,
            timelineLayers: [layer, otherLayer],
            animatedPropertyGroups: animatedGroups,
          ),
        ],
      );
      addTearDown(container.dispose);
      final timelineController = container.read(
        timelinePanelControllerProvider.notifier,
      );
      timelineController.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 12,
          layers: [layer, otherLayer],
        ),
        timeline: _timelineWithAnimatedGroups(
          activeLayerId: 12,
          activeFrame: 2,
          animatedPropertyGroups: animatedGroups[12]!,
        ),
      );
      await container
          .read(timelineSelectionControllerProvider.notifier)
          .selectKeyframe(
            layer: layer,
            propertyId: TimelineTransformPropertyId.position.animatedProperty,
            frameIndex: 2,
          );
      await _pumpHotkeyHost(tester, container);

      container
          .read(activeEditorWindowControllerProvider.notifier)
          .activate(EditorDockPanelId.timeline);
      await _sendShortcut(tester, LogicalKeyboardKey.keyC, ctrl: true);

      await timelineController.selectLayer(otherLayer);
      await timelineController.setActiveFrame(10);
      await _sendShortcut(tester, LogicalKeyboardKey.keyV, ctrl: true);

      var state = container.read(timelinePanelControllerProvider);
      var groups = state.animatedPropertyGroupsByLayerId[12] ?? const [];
      expect(timelineSelectionState(container).selectedKeyframes, {
        TimelineKeyframeSelection(
          layerId: 12,
          propertyId: TimelineTransformPropertyId.position.animatedProperty,
          frameIndex: 10,
        ),
      });
      expect(
        timelinePropertyHasKeyAtFrame(
          groups: groups,
          propertyId: TimelineTransformPropertyId.position.animatedProperty,
          frameIndex: 10,
        ),
        isTrue,
      );

      await _sendShortcut(tester, LogicalKeyboardKey.delete);
      state = container.read(timelinePanelControllerProvider);
      expect(timelineSelectionState(container).selectedKeyframes, isEmpty);
      groups = state.animatedPropertyGroupsByLayerId[12] ?? const [];
      expect(
        timelinePropertyHasKeyAtFrame(
          groups: groups,
          propertyId: TimelineTransformPropertyId.position.animatedProperty,
          frameIndex: 10,
        ),
        isFalse,
      );

      await _sendShortcut(tester, LogicalKeyboardKey.keyZ, ctrl: true);
      state = container.read(timelinePanelControllerProvider);
      groups = state.animatedPropertyGroupsByLayerId[12] ?? const [];
      expect(timelineSelectionState(container).selectedKeyframes, {
        TimelineKeyframeSelection(
          layerId: 12,
          propertyId: TimelineTransformPropertyId.position.animatedProperty,
          frameIndex: 10,
        ),
      });
      expect(
        timelinePropertyHasKeyAtFrame(
          groups: groups,
          propertyId: TimelineTransformPropertyId.position.animatedProperty,
          frameIndex: 10,
        ),
        isTrue,
      );
    },
  );

  testWidgets('Ctrl+N opens the create composition window', (tester) async {
    final container = ProviderContainer(
      overrides: [readyEngineServiceOverride(initialized: true)],
    );
    addTearDown(container.dispose);
    await _pumpHotkeyHost(tester, container);

    await _sendShortcut(tester, LogicalKeyboardKey.keyN, ctrl: true);

    expect(
      container.read(projectStartupControllerProvider).activeWindow,
      ProjectWindowKind.createComposition,
    );
  });

  testWidgets('Ctrl+Shift+N opens the create project window', (tester) async {
    final container = ProviderContainer(
      overrides: [readyEngineServiceOverride(initialized: true)],
    );
    addTearDown(container.dispose);
    await _pumpHotkeyHost(tester, container);

    await _sendShortcut(
      tester,
      LogicalKeyboardKey.keyN,
      ctrl: true,
      shift: true,
    );

    expect(
      container.read(projectStartupControllerProvider).activeWindow,
      ProjectWindowKind.create,
    );
  });

  testWidgets('Ctrl+Alt+P creates a paint layer', (tester) async {
    final createCalls = <EngineCreateRasterLayerCall>[];
    final container = ProviderContainer(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          createRasterLayerCalls: createCalls,
        ),
      ],
    );
    addTearDown(container.dispose);
    await _pumpHotkeyHost(tester, container);

    await _sendShortcut(tester, LogicalKeyboardKey.keyP, ctrl: true, alt: true);

    expect(createCalls, hasLength(1));
    expect(createCalls.single.compositionId, 1);
  });

  testWidgets('tool shortcuts select tools with selection on A', (
    tester,
  ) async {
    final container = ProviderContainer(
      overrides: [readyEngineServiceOverride(initialized: false)],
    );
    addTearDown(container.dispose);
    await _pumpHotkeyHost(tester, container);

    await _sendShortcut(tester, LogicalKeyboardKey.keyB);
    expect(
      container.read(toolbarControllerProvider).selectedTool,
      ToolId.brush,
    );

    await _sendShortcut(tester, LogicalKeyboardKey.keyA);
    expect(
      container.read(toolbarControllerProvider).selectedTool,
      ToolId.cursor,
    );
  });

  testWidgets('tool shortcuts are ignored while editable text has focus', (
    tester,
  ) async {
    final textController = TextEditingController();
    final textFocusNode = FocusNode();
    addTearDown(textController.dispose);
    addTearDown(textFocusNode.dispose);
    final container = ProviderContainer(
      overrides: [readyEngineServiceOverride(initialized: false)],
    );
    addTearDown(container.dispose);
    await _pumpHotkeyHost(
      tester,
      container,
      child: EditableText(
        controller: textController,
        focusNode: textFocusNode,
        style: const TextStyle(fontSize: 12),
        cursorColor: const Color(0xffffffff),
        backgroundCursorColor: const Color(0xff000000),
      ),
    );

    textFocusNode.requestFocus();
    await tester.pump();
    await _sendShortcut(tester, LogicalKeyboardKey.keyT);

    // T is the transform tool shortcut; with editable text focused it is
    // suppressed, so the toolbar selection stays at the default
    // (Selection / cursor).
    expect(
      container.read(toolbarControllerProvider).selectedTool,
      ToolId.cursor,
    );
  });

  testWidgets('viewport shortcuts require active viewport window', (
    tester,
  ) async {
    final zoomCalls = <EngineViewportZoomCall>[];
    final commandCalls = <EngineViewportCommandCall>[];
    final container = ProviderContainer(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          viewportZoomCalls: zoomCalls,
          viewportCommandCalls: commandCalls,
        ),
      ],
    );
    addTearDown(container.dispose);
    container
        .read(viewportPanelControllerProvider.notifier)
        .rememberViewportMetrics(
          viewportSize: const Size(800, 600),
          outputSize: const ViewportOutputSize(width: 1600, height: 1200),
          devicePixelRatio: 2.0,
        );
    await _pumpHotkeyHost(tester, container);

    container
        .read(activeEditorWindowControllerProvider.notifier)
        .activate(EditorDockPanelId.timeline);
    await _sendShortcut(tester, LogicalKeyboardKey.equal, ctrl: true);
    expect(zoomCalls, isEmpty);
    expect(commandCalls, isEmpty);

    container
        .read(activeEditorWindowControllerProvider.notifier)
        .activate(EditorDockPanelId.viewport);
    await _sendShortcut(tester, LogicalKeyboardKey.equal, ctrl: true);
    expect(zoomCalls, hasLength(1));
    expect(zoomCalls.single.anchorOutputX, 800);
    expect(zoomCalls.single.anchorOutputY, 600);

    await _sendShortcut(tester, LogicalKeyboardKey.digit1, ctrl: true);
    expect(commandCalls.map((entry) => entry.command), ['actualSize']);
  });

  testWidgets('transform mode shortcuts are viewport-scoped and tool-scoped', (
    tester,
  ) async {
    final container = ProviderContainer(
      overrides: [readyEngineServiceOverride(initialized: true)],
    );
    addTearDown(container.dispose);
    await _pumpHotkeyHost(tester, container);

    container
        .read(activeEditorWindowControllerProvider.notifier)
        .activate(EditorDockPanelId.viewport);
    container
        .read(toolbarControllerProvider.notifier)
        .selectTool(ToolId.transform);

    await _sendShortcut(tester, LogicalKeyboardKey.digit2);
    await _sendShortcut(tester, LogicalKeyboardKey.backquote);
    await _sendShortcut(tester, LogicalKeyboardKey.keyP);

    final transform = container
        .read(viewportPanelControllerProvider)
        .transformTool;
    expect(transform.mode, ViewportTransformMode.rotate);
    expect(transform.pivotCompensationEnabled, isFalse);

    container.read(toolbarControllerProvider.notifier).selectTool(ToolId.brush);
    await _sendShortcut(tester, LogicalKeyboardKey.digit4);
    expect(
      container.read(viewportPanelControllerProvider).transformTool.mode,
      ViewportTransformMode.rotate,
    );
  });

  testWidgets('brush adjustment shortcuts require active viewport window', (
    tester,
  ) async {
    final container = ProviderContainer(
      overrides: [readyEngineServiceOverride(initialized: false)],
    );
    addTearDown(container.dispose);
    await _pumpHotkeyHost(tester, container);
    final initial = container.read(rightPanelBrushControllerProvider).settings;

    container
        .read(activeEditorWindowControllerProvider.notifier)
        .activate(EditorDockPanelId.timeline);
    await _sendShortcut(tester, LogicalKeyboardKey.bracketRight);
    expect(
      container.read(rightPanelBrushControllerProvider).settings.size.baseValue,
      initial.size.baseValue,
    );

    container
        .read(activeEditorWindowControllerProvider.notifier)
        .activate(EditorDockPanelId.viewport);
    await _sendShortcut(tester, LogicalKeyboardKey.bracketRight);
    await _sendShortcut(tester, LogicalKeyboardKey.bracketLeft, shift: true);
    await _sendShortcut(tester, LogicalKeyboardKey.bracketLeft, alt: true);

    final settings = container.read(rightPanelBrushControllerProvider).settings;
    expect(settings.size.baseValue, initial.size.baseValue + 2.0);
    expect(settings.hardness.baseValue, initial.hardness.baseValue - 0.05);
    expect(settings.opacity.baseValue, initial.opacity.baseValue - 0.05);
  });

  testWidgets('panel shortcuts toggle layout panels', (tester) async {
    final container = ProviderContainer(
      overrides: [readyEngineServiceOverride(initialized: true)],
    );
    addTearDown(container.dispose);
    await _pumpHotkeyHost(tester, container);

    expect(
      container.read(editorDockControllerProvider).timelineVisible,
      isTrue,
    );
    await _sendShortcut(
      tester,
      LogicalKeyboardKey.digit3,
      ctrl: true,
      alt: true,
    );
    expect(
      container.read(editorDockControllerProvider).timelineVisible,
      isFalse,
    );
  });

  testWidgets('visibility shortcut is global for the active layer', (
    tester,
  ) async {
    final visibilityCalls = <EngineSetLayerVisibleCall>[];
    final layer = _layer(id: 12);
    final container = ProviderContainer(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [layer],
          visibilityCalls: visibilityCalls,
        ),
      ],
    );
    addTearDown(container.dispose);
    container
        .read(timelinePanelControllerProvider.notifier)
        .applyActiveCompositionLayers(
          EngineCompositionLayerList(
            compositionId: 1,
            activeLayerId: 12,
            layers: [layer],
          ),
          timeline: const EngineCompositionTimelineSnapshot(
            compositionId: 1,
            activeLayerId: 12,
            activeFrame: 0,
            durationFrames: 10,
            fpsNumerator: 60,
            fpsDenominator: 1,
            onionSkin: EngineOnionSkinSettingsSnapshot.defaults,
            rasterLayers: [],
          ),
        );
    await _pumpHotkeyHost(tester, container);

    container
        .read(activeEditorWindowControllerProvider.notifier)
        .activate(EditorDockPanelId.viewport);
    await _sendShortcut(tester, LogicalKeyboardKey.keyV);
    expect(visibilityCalls, hasLength(1));
    expect(visibilityCalls.single.compositionId, 1);
    expect(visibilityCalls.single.layerId, 12);

    visibilityCalls.clear();
    container
        .read(activeEditorWindowControllerProvider.notifier)
        .activate(EditorDockPanelId.timeline);
    await _sendShortcut(tester, LogicalKeyboardKey.keyV);

    expect(visibilityCalls, hasLength(1));
    expect(visibilityCalls.single.compositionId, 1);
    expect(visibilityCalls.single.layerId, 12);
  });

  testWidgets('timeline precompose shortcut opens dialog only in timeline', (
    tester,
  ) async {
    final layers = [_layer(id: 12), _layer(id: 13)];
    final container = ProviderContainer(
      overrides: [
        readyEngineServiceOverride(initialized: true, timelineLayers: layers),
      ],
    );
    addTearDown(container.dispose);
    final timelineController = container.read(
      timelinePanelControllerProvider.notifier,
    );
    timelineController.applyActiveCompositionLayers(
      EngineCompositionLayerList(
        compositionId: 1,
        activeLayerId: 12,
        layers: layers,
      ),
      timeline: const EngineCompositionTimelineSnapshot(
        compositionId: 1,
        activeLayerId: 12,
        activeFrame: 0,
        durationFrames: 10,
        fpsNumerator: 60,
        fpsDenominator: 1,
        onionSkin: EngineOnionSkinSettingsSnapshot.defaults,
        rasterLayers: [],
      ),
    );
    await timelineController.toggleLayerMultiSelection(layers[1]);
    await _pumpHotkeyHost(tester, container);

    container
        .read(activeEditorWindowControllerProvider.notifier)
        .activate(EditorDockPanelId.viewport);
    await _sendShortcut(
      tester,
      LogicalKeyboardKey.keyC,
      ctrl: true,
      shift: true,
    );
    expect(
      container.read(timelinePanelControllerProvider).precomposeDialogOpen,
      isFalse,
    );

    container
        .read(activeEditorWindowControllerProvider.notifier)
        .activate(EditorDockPanelId.timeline);
    await _sendShortcut(
      tester,
      LogicalKeyboardKey.keyC,
      ctrl: true,
      shift: true,
    );
    expect(
      container.read(timelinePanelControllerProvider).precomposeDialogOpen,
      isTrue,
    );
  });

  testWidgets('Space toggles playback only in timeline or viewport windows', (
    tester,
  ) async {
    final container = ProviderContainer(
      overrides: [readyEngineServiceOverride(initialized: true)],
    );
    addTearDown(container.dispose);
    container
        .read(timelinePanelControllerProvider.notifier)
        .applyActiveCompositionLayers(
          const EngineCompositionLayerList(
            compositionId: 1,
            activeLayerId: 0,
            layers: [],
          ),
          timeline: const EngineCompositionTimelineSnapshot(
            compositionId: 1,
            activeLayerId: 0,
            activeFrame: 0,
            durationFrames: 10,
            fpsNumerator: 60,
            fpsDenominator: 1,
            onionSkin: EngineOnionSkinSettingsSnapshot.defaults,
            rasterLayers: [],
          ),
        );
    await _pumpHotkeyHost(tester, container);

    container
        .read(activeEditorWindowControllerProvider.notifier)
        .activate(EditorDockPanelId.properties);
    await _sendShortcut(tester, LogicalKeyboardKey.space);
    expect(
      container.read(timelinePanelControllerProvider).playbackActive,
      isFalse,
    );

    container
        .read(activeEditorWindowControllerProvider.notifier)
        .activate(EditorDockPanelId.viewport);
    await _sendShortcut(tester, LogicalKeyboardKey.space);
    expect(
      container.read(timelinePanelControllerProvider).playbackActive,
      isTrue,
    );

    container
        .read(activeEditorWindowControllerProvider.notifier)
        .activate(EditorDockPanelId.timeline);
    await _sendShortcut(tester, LogicalKeyboardKey.space);
    expect(
      container.read(timelinePanelControllerProvider).playbackActive,
      isFalse,
    );
  });

  testWidgets('timeline Ctrl+arrow shortcuts require active timeline window', (
    tester,
  ) async {
    final frameCalls = <EngineSetActiveFrameCall>[];
    final moveCalls = <EngineMoveLayerCall>[];
    final layers = [_layer(id: 10), _layer(id: 11), _layer(id: 12)];
    final container = ProviderContainer(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: layers,
          activeFrameCalls: frameCalls,
          moveLayerCalls: moveCalls,
        ),
      ],
    );
    addTearDown(container.dispose);
    container
        .read(timelinePanelControllerProvider.notifier)
        .applyActiveCompositionLayers(
          EngineCompositionLayerList(
            compositionId: 1,
            activeLayerId: 11,
            layers: layers,
          ),
          timeline: const EngineCompositionTimelineSnapshot(
            compositionId: 1,
            activeLayerId: 11,
            activeFrame: 0,
            durationFrames: 10,
            fpsNumerator: 60,
            fpsDenominator: 1,
            onionSkin: EngineOnionSkinSettingsSnapshot.defaults,
            rasterLayers: [],
          ),
        );
    await _pumpHotkeyHost(tester, container);

    container
        .read(activeEditorWindowControllerProvider.notifier)
        .activate(EditorDockPanelId.viewport);
    await _sendShortcut(tester, LogicalKeyboardKey.arrowRight, ctrl: true);
    expect(frameCalls, isEmpty);

    container
        .read(activeEditorWindowControllerProvider.notifier)
        .activate(EditorDockPanelId.timeline);
    await _sendShortcut(tester, LogicalKeyboardKey.arrowRight, ctrl: true);
    await _sendShortcut(tester, LogicalKeyboardKey.arrowLeft, ctrl: true);
    await _sendShortcut(tester, LogicalKeyboardKey.arrowUp, ctrl: true);
    await tester.pumpAndSettle();

    expect(frameCalls.map((call) => call.frameIndex), [1, 0]);
    expect(moveCalls, hasLength(1));
    expect(moveCalls.single.layerId, 11);
    expect(moveCalls.single.beforeLayerId, 0);
  });

  testWidgets('timeline U J K shortcuts reveal and jump animated properties', (
    tester,
  ) async {
    final frameCalls = <EngineSetActiveFrameCall>[];
    final layer = _layer(id: 12);
    final animatedGroups = {
      12: [
        _animatedGroup(
          layerId: 12,
          propertyId: TimelineTransformPropertyId.position,
          valuesByFrame: const {
            2: [10, 20],
            6: [30, 40],
          },
        ),
      ],
    };
    final container = ProviderContainer(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [layer],
          animatedPropertyGroups: animatedGroups,
          activeFrameCalls: frameCalls,
        ),
      ],
    );
    addTearDown(container.dispose);
    container
        .read(timelinePanelControllerProvider.notifier)
        .applyActiveCompositionLayers(
          EngineCompositionLayerList(
            compositionId: 1,
            activeLayerId: 12,
            layers: [layer],
          ),
          timeline: _timelineWithAnimatedGroups(
            activeLayerId: 12,
            activeFrame: 4,
            animatedPropertyGroups: animatedGroups[12]!,
          ),
        );
    await _pumpHotkeyHost(tester, container);

    container
        .read(activeEditorWindowControllerProvider.notifier)
        .activate(EditorDockPanelId.viewport);
    await _sendShortcut(tester, LogicalKeyboardKey.keyU);
    await _sendShortcut(tester, LogicalKeyboardKey.keyJ);
    await _sendShortcut(tester, LogicalKeyboardKey.keyK);
    expect(frameCalls, isEmpty);
    expect(timelineSelectionState(container).primaryProperty, isNull);

    container
        .read(activeEditorWindowControllerProvider.notifier)
        .activate(EditorDockPanelId.timeline);
    await _sendShortcut(tester, LogicalKeyboardKey.keyU);
    await _sendShortcut(tester, LogicalKeyboardKey.keyJ);
    await _sendShortcut(tester, LogicalKeyboardKey.keyK);
    await tester.pumpAndSettle();

    final state = container.read(timelinePanelControllerProvider);
    expect(state.expandedLayerIds, contains(12));
    expect(
      timelineSelectionState(container).primaryProperty?.propertyId,
      TimelineTransformPropertyId.position.animatedProperty,
    );
    expect(frameCalls.map((call) => call.frameIndex), [2, 6]);
    expect(state.activeFrame, 6);
  });
}

EngineLayerSnapshot _layer({int compositionId = 1, required int id}) {
  return EngineLayerSnapshot(
    compositionId: compositionId,
    id: id,
    order: 0,
    kind: EngineLayerKind.raster,
    name: 'Paint $id',
    visible: true,
    locked: false,
    fxCount: 0,
    sourceCompositionId: 0,
    startFrame: 0,
    endFrameExclusive: 60,
  );
}

EngineCompositionTimelineSnapshot _timelineWithAnimatedGroups({
  int compositionId = 1,
  required int activeLayerId,
  int activeFrame = 0,
  int durationFrames = 60,
  List<EngineAnimatedPropertyGroupSnapshot> animatedPropertyGroups = const [],
}) {
  return EngineCompositionTimelineSnapshot(
    compositionId: compositionId,
    activeLayerId: activeLayerId,
    activeFrame: activeFrame,
    durationFrames: durationFrames,
    fpsNumerator: 24,
    fpsDenominator: 1,
    rasterLayers: const [],
    animatedPropertyGroups: animatedPropertyGroups,
  );
}

EngineAnimatedPropertyGroupSnapshot _animatedGroup({
  int compositionId = 1,
  required int layerId,
  required TimelineTransformPropertyId propertyId,
  required Map<int, List<double>> valuesByFrame,
}) {
  final sortedFrames = valuesByFrame.keys.toList()..sort();
  return EngineAnimatedPropertyGroupSnapshot(
    compositionId: compositionId,
    layerId: layerId,
    domain: propertyId.domain,
    slotIndex: propertyId.slotIndex,
    channels: [
      for (
        var componentIndex = 0;
        componentIndex < propertyId.componentCount;
        componentIndex += 1
      )
        EngineAnimatedPropertyChannelSnapshot(
          compositionId: compositionId,
          layerId: layerId,
          domain: propertyId.domain,
          slotIndex: propertyId.slotIndex,
          componentIndex: componentIndex,
          keyframes: [
            for (final frameIndex in sortedFrames)
              EngineAnimationKeyframeSnapshot(
                compositionId: compositionId,
                layerId: layerId,
                domain: propertyId.domain,
                slotIndex: propertyId.slotIndex,
                componentIndex: componentIndex,
                frameIndex: frameIndex,
                value: valuesByFrame[frameIndex]![componentIndex],
                interpolation: EngineAnimationInterpolationMode.linear,
                inTangentMode: EngineAnimationTangentMode.auto,
                outTangentMode: EngineAnimationTangentMode.auto,
                inTangentSlope: 0,
                outTangentSlope: 0,
              ),
          ],
        ),
    ],
  );
}

Future<void> _pumpHotkeyHost(
  WidgetTester tester,
  ProviderContainer container, {
  Widget child = const SizedBox(width: 100, height: 100),
}) async {
  await tester.pumpWidget(
    UncontrolledProviderScope(
      container: container,
      child: Directionality(
        textDirection: TextDirection.ltr,
        child: _HotkeyHost(child: child),
      ),
    ),
  );
  await tester.pump();
}

Future<void> _sendShortcut(
  WidgetTester tester,
  LogicalKeyboardKey key, {
  bool ctrl = false,
  bool alt = false,
  bool shift = false,
}) async {
  if (ctrl) {
    await tester.sendKeyDownEvent(LogicalKeyboardKey.controlLeft);
  }
  if (alt) {
    await tester.sendKeyDownEvent(LogicalKeyboardKey.altLeft);
  }
  if (shift) {
    await tester.sendKeyDownEvent(LogicalKeyboardKey.shiftLeft);
  }
  await tester.sendKeyEvent(key);
  if (shift) {
    await tester.sendKeyUpEvent(LogicalKeyboardKey.shiftLeft);
  }
  if (alt) {
    await tester.sendKeyUpEvent(LogicalKeyboardKey.altLeft);
  }
  if (ctrl) {
    await tester.sendKeyUpEvent(LogicalKeyboardKey.controlLeft);
  }
  await tester.pump();
}

class _HotkeyHost extends ConsumerWidget {
  const _HotkeyHost({required this.child});

  final Widget child;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    return Focus(
      autofocus: true,
      onKeyEvent: (_, event) =>
          ref.read(editorHotkeyDispatcherProvider).handle(event),
      child: child,
    );
  }
}

class _FakeExitClient extends EditorAppExitClient {
  int quitCalls = 0;

  @override
  Future<void> quitEditor() async {
    quitCalls++;
  }
}
