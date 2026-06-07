import 'dart:ui';

import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/features/viewport/domain/viewport_output_size.dart';
import 'package:animation_app/features/viewport/domain/viewport_transform_tool.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/engine/engine_viewport_sampling_mode.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';

import '../../../test_helpers/app_harness.dart';

void main() {
  test('ViewportPanelController applies native project snapshot', () {
    final container = ProviderContainer.test();
    final notifier = container.read(viewportPanelControllerProvider.notifier);

    notifier.applyProjectSnapshot(
      const EngineProjectSnapshot(
        defaultCompositionId: 2,
        activeCompositionId: 2,
        compositions: [
          EngineCompositionSnapshot(
            id: 1,
            name: 'Composition 1',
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
            width: 640,
            height: 360,
            fpsNumerator: 24,
            fpsDenominator: 1,
            durationFrames: 120,
            backgroundR: 0.0,
            backgroundG: 0.0,
            backgroundB: 0.0,
            backgroundA: 1.0,
          ),
        ],
      ),
    );

    final state = container.read(viewportPanelControllerProvider);
    expect(state.activeCompositionId, 2);
    expect(state.activeCompositionTitle, 'Nested Comp');
    expect(state.compositionWidth, 640);
    expect(state.compositionHeight, 360);
  });

  test(
    'ViewportPanelController falls back to default snapshot composition',
    () {
      final container = ProviderContainer.test();
      final notifier = container.read(viewportPanelControllerProvider.notifier);

      notifier.applyProjectSnapshot(
        const EngineProjectSnapshot(
          defaultCompositionId: 1,
          activeCompositionId: 99,
          compositions: [
            EngineCompositionSnapshot(
              id: 1,
              name: 'Composition 1',
              width: 1280,
              height: 720,
              fpsNumerator: 60,
              fpsDenominator: 1,
              durationFrames: 600,
              backgroundR: 1.0,
              backgroundG: 1.0,
              backgroundB: 1.0,
              backgroundA: 1.0,
            ),
          ],
        ),
      );

      final state = container.read(viewportPanelControllerProvider);
      expect(state.activeCompositionId, 1);
      expect(state.compositionWidth, 1280);
      expect(state.compositionHeight, 720);
    },
  );

  test('syncViewportCameraContext sends typed context payload', () async {
    final contextCalls = <EngineViewportCameraContextCall>[];
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          viewportCameraContextCalls: contextCalls,
        ),
      ],
    );
    addTearDown(container.dispose);
    final notifier = container.read(viewportPanelControllerProvider.notifier);
    notifier.rememberViewportMetrics(
      viewportSize: const Size(1000, 750),
      outputSize: const ViewportOutputSize(width: 1500, height: 1125),
      devicePixelRatio: 1.5,
    );
    notifier.applyProjectSnapshot(defaultHarnessProjectSnapshot());

    await notifier.syncViewportCameraContext();
    await notifier.syncViewportCameraContext();

    expect(contextCalls, hasLength(1));
    expect(contextCalls.single.context.viewportWidth, 1000);
    expect(contextCalls.single.context.viewportHeight, 750);
    expect(contextCalls.single.context.compositionWidth, 1920);
    expect(contextCalls.single.context.compositionHeight, 1080);
    expect(contextCalls.single.context.devicePixelRatio, 1.5);
  });

  test('zoomAt converts logical anchor to output pixels', () async {
    final zoomCalls = <EngineViewportZoomCall>[];
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          viewportZoomCalls: zoomCalls,
        ),
      ],
    );
    addTearDown(container.dispose);
    final notifier = container.read(viewportPanelControllerProvider.notifier);
    notifier.rememberViewportMetrics(
      viewportSize: const Size(800, 600),
      outputSize: const ViewportOutputSize(width: 1600, height: 1200),
      devicePixelRatio: 2.0,
    );

    notifier.zoomAt(anchorLogical: const Offset(100, 50), zoomFactor: 1.25);
    await Future<void>.delayed(Duration.zero);

    expect(zoomCalls, hasLength(1));
    expect(zoomCalls.single.anchorOutputX, 200);
    expect(zoomCalls.single.anchorOutputY, 100);
    expect(zoomCalls.single.zoomFactor, 1.25);
  });

  test('panBy converts logical delta to output pixels', () async {
    final panCalls = <EngineViewportPanCall>[];
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          viewportPanCalls: panCalls,
        ),
      ],
    );
    addTearDown(container.dispose);
    final notifier = container.read(viewportPanelControllerProvider.notifier);
    notifier.rememberViewportMetrics(
      viewportSize: const Size(800, 600),
      outputSize: const ViewportOutputSize(width: 1200, height: 900),
      devicePixelRatio: 1.5,
    );

    notifier.panBy(delta: const Offset(8, -6));
    await Future<void>.delayed(Duration.zero);

    expect(panCalls, hasLength(1));
    expect(panCalls.single.outputDx, 12);
    expect(panCalls.single.outputDy, -9);
  });

  test('resetView and setActualSize route native camera commands', () async {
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
    final notifier = container.read(viewportPanelControllerProvider.notifier);

    notifier.resetView();
    notifier.setActualSize();
    await Future<void>.delayed(Duration.zero);

    expect(commandCalls.map((entry) => entry.command), ['reset', 'actualSize']);
  });

  test('setSamplingMode commits state and routes native command', () async {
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
    final notifier = container.read(viewportPanelControllerProvider.notifier);

    expect(
      container.read(viewportPanelControllerProvider).samplingMode,
      EngineViewportSamplingMode.pixelated,
    );

    notifier.setSamplingMode(EngineViewportSamplingMode.filtered);
    notifier.setSamplingMode(EngineViewportSamplingMode.filtered);
    await Future<void>.delayed(Duration.zero);

    expect(
      container.read(viewportPanelControllerProvider).samplingMode,
      EngineViewportSamplingMode.filtered,
    );
    expect(commandCalls.map((entry) => entry.command), ['sampling:filtered']);
  });

  test('transform controls persist in viewport state', () {
    final container = ProviderContainer.test();
    addTearDown(container.dispose);
    final notifier = container.read(viewportPanelControllerProvider.notifier);

    expect(
      container.read(viewportPanelControllerProvider).transformTool,
      ViewportTransformToolState.defaults,
    );

    notifier.setTransformMode(ViewportTransformMode.rotate);
    notifier.toggleTransformPivotCompensation();

    final transform = container
        .read(viewportPanelControllerProvider)
        .transformTool;
    expect(transform.mode, ViewportTransformMode.rotate);
    expect(transform.pivotCompensationEnabled, isFalse);
  });

  test('cycleTransformMode loops through transform modes', () {
    final container = ProviderContainer.test();
    addTearDown(container.dispose);
    final notifier = container.read(viewportPanelControllerProvider.notifier);

    notifier.setTransformMode(ViewportTransformMode.scale);
    notifier.cycleTransformMode();

    expect(
      container.read(viewportPanelControllerProvider).transformTool.mode,
      ViewportTransformMode.rect,
    );
  });

  test(
    'syncTransformOverlaySettings dedupes and supports force resync',
    () async {
      final overlayCalls = <EngineTransformOverlaySettingsCall>[];
      final container = ProviderContainer.test(
        overrides: [
          readyEngineServiceOverride(
            initialized: true,
            transformOverlaySettingsCalls: overlayCalls,
          ),
        ],
      );
      addTearDown(container.dispose);
      final notifier = container.read(viewportPanelControllerProvider.notifier);
      notifier.applyProjectSnapshot(defaultHarnessProjectSnapshot());

      await notifier.syncTransformOverlaySettings(
        enabled: true,
        activeLayerId: 12,
        transformTool: ViewportTransformToolState.defaults.copyWith(
          mode: ViewportTransformMode.scale,
          space: ViewportTransformSpace.world,
          pivotCompensationEnabled: false,
          snapEnabled: true,
        ),
      );
      await notifier.syncTransformOverlaySettings(
        enabled: true,
        activeLayerId: 12,
        transformTool: ViewportTransformToolState.defaults.copyWith(
          mode: ViewportTransformMode.scale,
          space: ViewportTransformSpace.world,
          pivotCompensationEnabled: false,
          snapEnabled: true,
        ),
      );
      await notifier.syncTransformOverlaySettings(
        enabled: true,
        activeLayerId: 12,
        transformTool: ViewportTransformToolState.defaults.copyWith(
          mode: ViewportTransformMode.scale,
          space: ViewportTransformSpace.world,
          pivotCompensationEnabled: false,
          snapEnabled: true,
        ),
        force: true,
      );

      expect(overlayCalls, hasLength(2));
      final first = overlayCalls.first.settings;
      final second = overlayCalls.last.settings;
      expect(first.enabled, isTrue);
      expect(first.mode, EngineTransformOverlayMode.scale);
      expect(first.space, EngineTransformOverlaySpace.world);
      expect(first.pivotCompensationEnabled, isFalse);
      expect(first.snapEnabled, isTrue);
      expect(first.activeCompositionId, 1);
      expect(first.activeLayerId, 12);
      expect(second, first);
    },
  );

  test(
    'syncTransformOverlaySettings forces local space and disables pivot compensation for cel target',
    () async {
      final overlayCalls = <EngineTransformOverlaySettingsCall>[];
      final container = ProviderContainer.test(
        overrides: [
          readyEngineServiceOverride(
            initialized: true,
            transformOverlaySettingsCalls: overlayCalls,
          ),
        ],
      );
      addTearDown(container.dispose);
      final notifier = container.read(viewportPanelControllerProvider.notifier);
      notifier.applyProjectSnapshot(defaultHarnessProjectSnapshot());

      await notifier.syncTransformOverlaySettings(
        enabled: true,
        activeLayerId: 12,
        transformTool: ViewportTransformToolState.defaults.copyWith(
          target: ViewportTransformTarget.cel,
          mode: ViewportTransformMode.scale,
          space: ViewportTransformSpace.world,
          pivotCompensationEnabled: true,
          snapEnabled: true,
        ),
      );

      expect(overlayCalls, hasLength(1));
      final settings = overlayCalls.single.settings;
      expect(settings.enabled, isTrue);
      expect(settings.targetKind, EngineTransformTargetKind.sourceInstance);
      expect(settings.space, EngineTransformOverlaySpace.local);
      expect(settings.pivotCompensationEnabled, isFalse);
      expect(settings.snapEnabled, isTrue);
    },
  );
}
