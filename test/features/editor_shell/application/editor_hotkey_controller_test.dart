import 'package:animation_app/features/editor_shell/application/active_editor_window_controller.dart';
import 'package:animation_app/features/editor_shell/application/editor_hotkey_controller.dart';
import 'package:animation_app/features/editor_shell/application/project_startup_controller.dart';
import 'package:animation_app/features/editor_shell/domain/editor_dock_models.dart';
import 'package:animation_app/features/editor_shell/domain/project_startup_state.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:flutter/services.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';

import '../../../test_helpers/app_harness.dart';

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

  testWidgets('timeline frame hotkeys require active timeline window', (
    tester,
  ) async {
    final frameCalls = <EngineSetActiveFrameCall>[];
    final layer = _layer(id: 12);
    final container = ProviderContainer(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [layer],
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
    await _sendShortcut(tester, LogicalKeyboardKey.arrowRight, ctrl: true);
    expect(frameCalls, isEmpty);

    container
        .read(activeEditorWindowControllerProvider.notifier)
        .activate(EditorDockPanelId.timeline);
    await _sendShortcut(tester, LogicalKeyboardKey.arrowRight, ctrl: true);
    await _sendShortcut(tester, LogicalKeyboardKey.arrowLeft, ctrl: true);

    expect(frameCalls, hasLength(2));
    expect(frameCalls[0].compositionId, 1);
    expect(frameCalls[0].frameIndex, 1);
    expect(frameCalls[1].compositionId, 1);
    expect(frameCalls[1].frameIndex, 0);
  });
}

Future<void> _pumpHotkeyHost(
  WidgetTester tester,
  ProviderContainer container,
) async {
  await tester.pumpWidget(
    UncontrolledProviderScope(
      container: container,
      child: const Directionality(
        textDirection: TextDirection.ltr,
        child: _HotkeyHost(),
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
}) async {
  if (ctrl) {
    await tester.sendKeyDownEvent(LogicalKeyboardKey.controlLeft);
  }
  if (alt) {
    await tester.sendKeyDownEvent(LogicalKeyboardKey.altLeft);
  }
  await tester.sendKeyEvent(key);
  if (alt) {
    await tester.sendKeyUpEvent(LogicalKeyboardKey.altLeft);
  }
  if (ctrl) {
    await tester.sendKeyUpEvent(LogicalKeyboardKey.controlLeft);
  }
  await tester.pump();
}

class _HotkeyHost extends ConsumerWidget {
  const _HotkeyHost();

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    return Focus(
      autofocus: true,
      onKeyEvent: (_, event) =>
          ref.read(editorHotkeyDispatcherProvider).handle(event),
      child: const SizedBox(width: 100, height: 100),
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

EngineLayerSnapshot _layer({required int id}) {
  return EngineLayerSnapshot(
    compositionId: 1,
    id: id,
    order: 0,
    kind: EngineLayerKind.raster,
    name: 'Layer $id',
    visible: true,
    locked: false,
    fxCount: 0,
    sourceCompositionId: 0,
  );
}
