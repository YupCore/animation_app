import 'dart:ui';

import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/features/viewport/domain/viewport_panel_state.dart';
import 'package:animation_app/features/viewport/domain/viewport_transform.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test('ViewportPanelController sets active composition by id', () {
    final container = ProviderContainer.test();
    final notifier = container.read(viewportPanelControllerProvider.notifier);

    notifier.addComposition('Composition 2');
    notifier.setActiveComposition('comp-1');

    expect(
      container.read(viewportPanelControllerProvider).activeCompositionId,
      'comp-1',
    );
  });

  test('ViewportPanelController ignores unknown composition id', () {
    final container = ProviderContainer.test();
    final notifier = container.read(viewportPanelControllerProvider.notifier);
    final initial = container.read(viewportPanelControllerProvider);

    notifier.setActiveComposition('unknown-id');

    expect(
      container.read(viewportPanelControllerProvider).activeCompositionId,
      initial.activeCompositionId,
    );
  });

  test(
    'ViewportPanelController addComposition appends and selects new one',
    () {
      final container = ProviderContainer.test();
      final notifier = container.read(viewportPanelControllerProvider.notifier);

      notifier.addComposition('Composition 2');

      final state = container.read(viewportPanelControllerProvider);
      expect(state.compositions.length, 2);
      expect(state.activeComposition.title, 'Composition 2');
      expect(state.activeComposition.width, 1920);
      expect(state.activeComposition.height, 1080);
      expect(state.activeComposition.nativeCompositionId, 2);
      expect(
        state.compositions.last,
        isA<ViewportComposition>().having((c) => c.id, 'id', 'comp-2'),
      );
    },
  );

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
    expect(state.compositions.length, 2);
    expect(state.activeCompositionId, 'comp-2');
    expect(state.activeComposition.title, 'Nested Comp');
    expect(state.activeComposition.nativeCompositionId, 2);
    expect(state.activeComposition.width, 640);
    expect(state.activeComposition.height, 360);
  });

  test('ViewportPanelController stores texture per composition tab', () {
    final container = ProviderContainer.test();
    final notifier = container.read(viewportPanelControllerProvider.notifier);

    notifier.addComposition('Composition 2');
    notifier.setViewportTexture(
      compositionId: 'comp-1',
      texture: const EngineViewportTexture(
        textureId: 10,
        nativeViewportId: 100,
        compositionId: 1,
        requestedFrame: 0,
        outputWidth: 960,
        outputHeight: 540,
      ),
    );
    notifier.setViewportTexture(
      compositionId: 'comp-2',
      texture: const EngineViewportTexture(
        textureId: 11,
        nativeViewportId: 101,
        compositionId: 2,
        requestedFrame: 5,
        outputWidth: 960,
        outputHeight: 540,
      ),
    );

    final state = container.read(viewportPanelControllerProvider);
    expect(state.compositions[0].viewportTexture?.textureId, 10);
    expect(state.compositions[1].viewportTexture?.textureId, 11);
    expect(state.compositions[1].requestedFrame, 5);
  });

  test('ViewportPanelController updates frame without changing texture id', () {
    final container = ProviderContainer.test();
    final notifier = container.read(viewportPanelControllerProvider.notifier);

    notifier.setViewportTexture(
      compositionId: 'comp-1',
      texture: const EngineViewportTexture(
        textureId: 10,
        nativeViewportId: 100,
        compositionId: 1,
        requestedFrame: 0,
        outputWidth: 960,
        outputHeight: 540,
      ),
    );

    notifier.setRequestedFrame(compositionId: 'comp-1', requestedFrame: 12);

    final texture = container
        .read(viewportPanelControllerProvider)
        .activeComposition
        .viewportTexture;
    expect(texture?.textureId, 10);
    expect(texture?.requestedFrame, 12);
  });

  test('ViewportPanelController clears destroyed viewport textures', () {
    final container = ProviderContainer.test();
    final notifier = container.read(viewportPanelControllerProvider.notifier);

    notifier.setViewportTexture(
      compositionId: 'comp-1',
      texture: const EngineViewportTexture(
        textureId: 10,
        nativeViewportId: 100,
        compositionId: 1,
        requestedFrame: 0,
        outputWidth: 960,
        outputHeight: 540,
      ),
    );
    notifier.clearViewportTexture(compositionId: 'comp-1', textureId: 10);

    expect(
      container
          .read(viewportPanelControllerProvider)
          .activeComposition
          .viewportTexture,
      isNull,
    );
  });

  test('ViewportPanelController resetView restores fit transform', () {
    final container = ProviderContainer.test();
    final notifier = container.read(viewportPanelControllerProvider.notifier);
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
