import 'dart:ui';

import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/features/viewport/domain/viewport_transform.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';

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

  test('ViewportPanelController resetView restores fit transform', () {
    final container = ProviderContainer.test();
    final notifier = container.read(viewportPanelControllerProvider.notifier);
    _seedViewport(notifier);
    notifier.panBy(
      delta: const Offset(15, 20),
      viewportSize: const Size(1200, 800),
    );
    notifier.zoomAt(
      anchor: const Offset(400, 200),
      viewportSize: const Size(1200, 800),
      zoomFactor: 1.2,
    );

    notifier.resetView();

    final state = container.read(viewportPanelControllerProvider);
    expect(state.transform.zoomMode, ViewportZoomMode.fit);
    expect(state.transform.pan, Offset.zero);
    expect(state.transform.manualScale, 1.0);
  });

  test('ViewportPanelController zoomAt clamps manual scale', () {
    final container = ProviderContainer.test();
    final notifier = container.read(viewportPanelControllerProvider.notifier);
    _seedViewport(notifier);

    notifier.zoomAt(
      anchor: const Offset(300, 200),
      viewportSize: const Size(1200, 800),
      zoomFactor: 1000.0,
    );
    var state = container.read(viewportPanelControllerProvider);
    expect(state.transform.zoomMode, ViewportZoomMode.manual);
    expect(state.transform.manualScale, ViewportPanelController.maxManualScale);

    notifier.zoomAt(
      anchor: const Offset(300, 200),
      viewportSize: const Size(1200, 800),
      zoomFactor: 0.00001,
    );
    state = container.read(viewportPanelControllerProvider);
    expect(state.transform.manualScale, ViewportPanelController.minManualScale);
  });

  test('ViewportPanelController panBy keeps current fit scale', () {
    final container = ProviderContainer.test();
    final notifier = container.read(viewportPanelControllerProvider.notifier);
    _seedViewport(notifier);

    notifier.panBy(
      delta: const Offset(24, 12),
      viewportSize: const Size(960, 540),
    );

    final state = container.read(viewportPanelControllerProvider);
    expect(state.transform.zoomMode, ViewportZoomMode.manual);
    expect(state.transform.manualScale, closeTo(0.5, 0.0001));
    expect(state.transform.pan, const Offset(24, 12));
  });

  test('ViewportPanelController zoomAt snaps near actual size', () {
    final container = ProviderContainer.test();
    final notifier = container.read(viewportPanelControllerProvider.notifier);
    _seedViewport(notifier);

    notifier.zoomAt(
      anchor: const Offset(480, 270),
      viewportSize: const Size(960, 540),
      zoomFactor: 2.02,
    );

    final state = container.read(viewportPanelControllerProvider);
    expect(state.transform.zoomMode, ViewportZoomMode.manual);
    expect(state.transform.manualScale, 1.0);
  });

  test('ViewportPanelController zoomAt snaps close to fit mode', () {
    final container = ProviderContainer.test();
    final notifier = container.read(viewportPanelControllerProvider.notifier);
    _seedViewport(notifier);

    notifier.zoomAt(
      anchor: const Offset(480, 270),
      viewportSize: const Size(960, 540),
      zoomFactor: 2.0,
    );
    notifier.panBy(
      delta: const Offset(20, 10),
      viewportSize: const Size(960, 540),
    );
    notifier.zoomAt(
      anchor: const Offset(480, 270),
      viewportSize: const Size(960, 540),
      zoomFactor: 0.51,
    );

    final state = container.read(viewportPanelControllerProvider);
    expect(state.transform.zoomMode, ViewportZoomMode.fit);
    expect(state.transform.manualScale, 1.0);
    expect(state.transform.pan, Offset.zero);
  });
}

void _seedViewport(ViewportPanelController notifier) {
  notifier.applyProjectSnapshot(
    const EngineProjectSnapshot(
      defaultCompositionId: 1,
      activeCompositionId: 1,
      compositions: [
        EngineCompositionSnapshot(
          id: 1,
          name: 'Composition 1',
          width: 1920,
          height: 1080,
          fpsNumerator: 60,
          fpsDenominator: 1,
          durationFrames: 600,
          backgroundR: 0.0,
          backgroundG: 0.0,
          backgroundB: 0.0,
          backgroundA: 0.0,
        ),
      ],
    ),
  );
}
