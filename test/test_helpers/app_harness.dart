import 'package:animation_app/app.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/engine/engine_project_settings.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart' show Override;

Override readyEngineServiceOverride({
  bool projectReady = true,
  bool initialized = false,
  List<EngineResizeCall>? resizeCalls,
  List<EngineLayerSnapshot> timelineLayers = const [],
  List<EngineSetActiveLayerCall>? activeLayerCalls,
  List<EngineSetLayerVisibleCall>? visibilityCalls,
  List<EngineCreateRasterLayerCall>? createRasterLayerCalls,
  List<EngineRenameLayerCall>? renameLayerCalls,
  List<EngineDeleteLayerCall>? deleteLayerCalls,
  List<EngineMoveLayerCall>? moveLayerCalls,
}) {
  return engineServiceProvider.overrideWith(
    () => _HarnessEngineService(
      projectReady: projectReady,
      initialized: initialized,
      resizeCalls: resizeCalls,
      timelineLayers: timelineLayers,
      activeLayerCalls: activeLayerCalls,
      visibilityCalls: visibilityCalls,
      createRasterLayerCalls: createRasterLayerCalls,
      renameLayerCalls: renameLayerCalls,
      deleteLayerCalls: deleteLayerCalls,
      moveLayerCalls: moveLayerCalls,
    ),
  );
}

class EngineResizeCall {
  const EngineResizeCall({
    required this.width,
    required this.height,
    required this.init,
  });

  final int width;
  final int height;
  final bool init;
}

class EngineSetActiveLayerCall {
  const EngineSetActiveLayerCall({
    required this.compositionId,
    required this.layerId,
  });

  final int compositionId;
  final int layerId;
}

class EngineSetLayerVisibleCall {
  const EngineSetLayerVisibleCall({
    required this.compositionId,
    required this.layerId,
    required this.visible,
  });

  final int compositionId;
  final int layerId;
  final bool visible;
}

class EngineCreateRasterLayerCall {
  const EngineCreateRasterLayerCall({required this.compositionId});

  final int compositionId;
}

class EngineRenameLayerCall {
  const EngineRenameLayerCall({
    required this.compositionId,
    required this.layerId,
    required this.name,
  });

  final int compositionId;
  final int layerId;
  final String name;
}

class EngineDeleteLayerCall {
  const EngineDeleteLayerCall({
    required this.compositionId,
    required this.layerId,
  });

  final int compositionId;
  final int layerId;
}

class EngineMoveLayerCall {
  const EngineMoveLayerCall({
    required this.compositionId,
    required this.layerId,
    required this.beforeLayerId,
  });

  final int compositionId;
  final int layerId;
  final int beforeLayerId;
}

Future<void> pumpAnimationApp(
  WidgetTester tester, {
  ProviderContainer? container,
  bool projectReady = true,
  bool initialized = false,
  List<EngineResizeCall>? resizeCalls,
  List<EngineLayerSnapshot> timelineLayers = const [],
  List<EngineSetActiveLayerCall>? activeLayerCalls,
  List<EngineSetLayerVisibleCall>? visibilityCalls,
  List<EngineCreateRasterLayerCall>? createRasterLayerCalls,
  List<EngineRenameLayerCall>? renameLayerCalls,
  List<EngineDeleteLayerCall>? deleteLayerCalls,
  List<EngineMoveLayerCall>? moveLayerCalls,
}) async {
  final Widget root = container == null
      ? ProviderScope(
          overrides: [
            readyEngineServiceOverride(
              projectReady: projectReady,
              initialized: initialized,
              resizeCalls: resizeCalls,
              timelineLayers: timelineLayers,
              activeLayerCalls: activeLayerCalls,
              visibilityCalls: visibilityCalls,
              createRasterLayerCalls: createRasterLayerCalls,
              renameLayerCalls: renameLayerCalls,
              deleteLayerCalls: deleteLayerCalls,
              moveLayerCalls: moveLayerCalls,
            ),
          ],
          child: const AnimationApp(),
        )
      : UncontrolledProviderScope(
          container: container,
          child: const AnimationApp(),
        );

  await tester.pumpWidget(root);
  await tester.pumpAndSettle();
}

class _HarnessEngineService extends EngineService {
  _HarnessEngineService({
    required this.projectReady,
    required this.initialized,
    required this.resizeCalls,
    required List<EngineLayerSnapshot> timelineLayers,
    required this.activeLayerCalls,
    required this.visibilityCalls,
    required this.createRasterLayerCalls,
    required this.renameLayerCalls,
    required this.deleteLayerCalls,
    required this.moveLayerCalls,
  }) : timelineLayers = List<EngineLayerSnapshot>.from(timelineLayers),
       activeLayerId = timelineLayers.isEmpty ? 0 : timelineLayers.first.id,
       nextLayerId = timelineLayers.isEmpty
           ? 100
           : timelineLayers
                     .map((layer) => layer.id)
                     .reduce((left, right) => left > right ? left : right) +
                 1;

  final bool projectReady;
  final bool initialized;
  final List<EngineResizeCall>? resizeCalls;
  final List<EngineSetActiveLayerCall>? activeLayerCalls;
  final List<EngineSetLayerVisibleCall>? visibilityCalls;
  final List<EngineCreateRasterLayerCall>? createRasterLayerCalls;
  final List<EngineRenameLayerCall>? renameLayerCalls;
  final List<EngineDeleteLayerCall>? deleteLayerCalls;
  final List<EngineMoveLayerCall>? moveLayerCalls;
  List<EngineLayerSnapshot> timelineLayers;
  int activeLayerId;
  int nextLayerId;

  @override
  EngineState build() => EngineState(
    initialized: initialized,
    textureId: initialized ? 1 : -1,
    projectSettings: projectReady
        ? const EngineProjectSettings.defaults()
        : null,
    projectSnapshot: projectReady
        ? const EngineProjectSnapshot(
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
                backgroundR: 1.0,
                backgroundG: 1.0,
                backgroundB: 1.0,
                backgroundA: 1.0,
              ),
            ],
          )
        : null,
  );

  @override
  Future<int> init(int width, int height) async {
    resizeCalls?.add(
      EngineResizeCall(width: width, height: height, init: true),
    );
    return -1;
  }

  @override
  Future<void> resizeOutput(int width, int height) async {
    resizeCalls?.add(
      EngineResizeCall(width: width, height: height, init: false),
    );
  }

  @override
  Future<void> setActiveComposition(int compositionId) async {}

  @override
  Future<EngineCompositionLayerList> getCompositionLayers(
    int compositionId,
  ) async {
    return EngineCompositionLayerList(
      compositionId: compositionId,
      activeLayerId: activeLayerId,
      layers: timelineLayers,
    );
  }

  @override
  Future<void> setActiveLayer({
    required int compositionId,
    required int layerId,
  }) async {
    activeLayerCalls?.add(
      EngineSetActiveLayerCall(compositionId: compositionId, layerId: layerId),
    );
    activeLayerId = layerId;
  }

  @override
  Future<void> setLayerVisible({
    required int compositionId,
    required int layerId,
    required bool visible,
  }) async {
    visibilityCalls?.add(
      EngineSetLayerVisibleCall(
        compositionId: compositionId,
        layerId: layerId,
        visible: visible,
      ),
    );
    timelineLayers = [
      for (final layer in timelineLayers)
        if (layer.id == layerId) _copyLayer(layer, visible: visible) else layer,
    ];
  }

  @override
  Future<int> createRasterLayer({
    required int compositionId,
    EngineRasterExposureMode exposureMode =
        EngineRasterExposureMode.holdUntilNext,
  }) async {
    createRasterLayerCalls?.add(
      EngineCreateRasterLayerCall(compositionId: compositionId),
    );
    final layerId = nextLayerId++;
    timelineLayers = [
      ...timelineLayers,
      EngineLayerSnapshot(
        compositionId: compositionId,
        id: layerId,
        order: timelineLayers.length,
        kind: EngineLayerKind.raster,
        name: 'Layer $layerId',
        visible: true,
        locked: false,
        fxCount: 0,
        sourceCompositionId: 0,
      ),
    ];
    activeLayerId = layerId;
    return layerId;
  }

  @override
  Future<void> renameLayer({
    required int compositionId,
    required int layerId,
    required String name,
  }) async {
    renameLayerCalls?.add(
      EngineRenameLayerCall(
        compositionId: compositionId,
        layerId: layerId,
        name: name,
      ),
    );
    timelineLayers = [
      for (final layer in timelineLayers)
        if (layer.id == layerId) _copyLayer(layer, name: name) else layer,
    ];
  }

  @override
  Future<void> deleteLayer({
    required int compositionId,
    required int layerId,
  }) async {
    deleteLayerCalls?.add(
      EngineDeleteLayerCall(compositionId: compositionId, layerId: layerId),
    );
    timelineLayers = _normalizeLayerOrders([
      for (final layer in timelineLayers)
        if (layer.id != layerId) layer,
    ]);
    if (activeLayerId == layerId) {
      activeLayerId = timelineLayers.isEmpty ? 0 : timelineLayers.first.id;
    }
  }

  @override
  Future<void> moveLayer({
    required int compositionId,
    required int layerId,
    required int beforeLayerId,
  }) async {
    moveLayerCalls?.add(
      EngineMoveLayerCall(
        compositionId: compositionId,
        layerId: layerId,
        beforeLayerId: beforeLayerId,
      ),
    );
    final movingIndex = timelineLayers.indexWhere(
      (layer) => layer.id == layerId,
    );
    if (movingIndex < 0) {
      return;
    }
    final moving = timelineLayers[movingIndex];
    final reordered = [
      for (final layer in timelineLayers)
        if (layer.id != layerId) layer,
    ];
    final insertionIndex = beforeLayerId == 0
        ? reordered.length
        : reordered.indexWhere((layer) => layer.id == beforeLayerId);
    reordered.insert(
      insertionIndex < 0 ? reordered.length : insertionIndex,
      moving,
    );
    timelineLayers = _normalizeLayerOrders(reordered);
  }
}

EngineLayerSnapshot _copyLayer(
  EngineLayerSnapshot layer, {
  bool? visible,
  String? name,
  int? order,
}) {
  return EngineLayerSnapshot(
    compositionId: layer.compositionId,
    id: layer.id,
    order: order ?? layer.order,
    kind: layer.kind,
    name: name ?? layer.name,
    visible: visible ?? layer.visible,
    locked: layer.locked,
    fxCount: layer.fxCount,
    sourceCompositionId: layer.sourceCompositionId,
  );
}

List<EngineLayerSnapshot> _normalizeLayerOrders(
  List<EngineLayerSnapshot> layers,
) {
  return [
    for (var index = 0; index < layers.length; index += 1)
      _copyLayer(layers[index], order: index),
  ];
}
