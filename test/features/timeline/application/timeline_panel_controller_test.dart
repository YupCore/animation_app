import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_project_settings.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test(
    'refreshActiveCompositionLayers reads native rows for active comp',
    () async {
      final fakeEngine = _TimelineEngineService(layers: [_layer(id: 10)]);
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );

      await container
          .read(timelinePanelControllerProvider.notifier)
          .refreshActiveCompositionLayers();

      final state = container.read(timelinePanelControllerProvider);
      expect(fakeEngine.layerQueries, [1]);
      expect(state.activeCompositionId, 1);
      expect(state.activeLayerId, 10);
      expect(state.layers, [_layer(id: 10)]);
      expect(state.errorMessage, isNull);
    },
  );

  test(
    'refreshActiveCompositionLayers clears rows when project is not ready',
    () async {
      final fakeEngine = _TimelineEngineService(
        initialized: true,
        projectReady: false,
        layers: [_layer(id: 10)],
      );
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 10,
          layers: [_layer(id: 10)],
        ),
      );

      await controller.refreshActiveCompositionLayers();

      final state = container.read(timelinePanelControllerProvider);
      expect(state.layers, isEmpty);
      expect(state.activeLayerId, 0);
      expect(fakeEngine.layerQueries, isEmpty);
    },
  );

  test(
    'selectLayer calls native setActiveLayer and updates active id',
    () async {
      final layer = _layer(id: 12);
      final fakeEngine = _TimelineEngineService(layers: [layer]);
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 0,
          layers: [layer],
        ),
      );

      await controller.selectLayer(layer);

      expect(fakeEngine.activeLayerCalls, [const (1, 12)]);
      expect(container.read(timelinePanelControllerProvider).activeLayerId, 12);
    },
  );

  test(
    'toggleLayerVisibility commits native command then refreshes row',
    () async {
      final layer = _layer(id: 12, visible: true);
      final fakeEngine = _TimelineEngineService(layers: [layer]);
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 12,
          layers: [layer],
        ),
      );

      await controller.toggleLayerVisibility(layer);

      final state = container.read(timelinePanelControllerProvider);
      expect(fakeEngine.visibilityCalls, [const (1, 12, false)]);
      expect(fakeEngine.layerQueries, [1]);
      expect(state.layers.single.visible, isFalse);
    },
  );
}

EngineLayerSnapshot _layer({required int id, bool visible = true}) {
  return EngineLayerSnapshot(
    compositionId: 1,
    id: id,
    order: 0,
    kind: EngineLayerKind.raster,
    name: 'Paint $id',
    visible: visible,
    locked: false,
    fxCount: 0,
    sourceCompositionId: 0,
  );
}

EngineLayerSnapshot _copyLayer(EngineLayerSnapshot layer, {bool? visible}) {
  return EngineLayerSnapshot(
    compositionId: layer.compositionId,
    id: layer.id,
    order: layer.order,
    kind: layer.kind,
    name: layer.name,
    visible: visible ?? layer.visible,
    locked: layer.locked,
    fxCount: layer.fxCount,
    sourceCompositionId: layer.sourceCompositionId,
  );
}

class _TimelineEngineService extends EngineService {
  _TimelineEngineService({
    this.initialized = true,
    this.projectReady = true,
    required List<EngineLayerSnapshot> layers,
  }) : layers = List<EngineLayerSnapshot>.from(layers),
       activeLayerId = layers.isEmpty ? 0 : layers.first.id;

  final bool initialized;
  final bool projectReady;
  List<EngineLayerSnapshot> layers;
  int activeLayerId;
  final List<int> layerQueries = [];
  final List<(int compositionId, int layerId)> activeLayerCalls = [];
  final List<(int compositionId, int layerId, bool visible)> visibilityCalls =
      [];

  @override
  EngineState build() => EngineState(
    initialized: initialized,
    textureId: initialized ? 1 : -1,
    projectSettings: projectReady
        ? const EngineProjectSettings.defaults()
        : null,
  );

  @override
  Future<EngineCompositionLayerList> getCompositionLayers(
    int compositionId,
  ) async {
    layerQueries.add(compositionId);
    return EngineCompositionLayerList(
      compositionId: compositionId,
      activeLayerId: activeLayerId,
      layers: layers,
    );
  }

  @override
  Future<void> setActiveLayer({
    required int compositionId,
    required int layerId,
  }) async {
    activeLayerCalls.add((compositionId, layerId));
    activeLayerId = layerId;
  }

  @override
  Future<void> setLayerVisible({
    required int compositionId,
    required int layerId,
    required bool visible,
  }) async {
    visibilityCalls.add((compositionId, layerId, visible));
    layers = [
      for (final layer in layers)
        if (layer.id == layerId) _copyLayer(layer, visible: visible) else layer,
    ];
  }
}
