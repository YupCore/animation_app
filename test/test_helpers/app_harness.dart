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
}) {
  return engineServiceProvider.overrideWith(
    () => _HarnessEngineService(
      projectReady: projectReady,
      initialized: initialized,
      resizeCalls: resizeCalls,
      timelineLayers: timelineLayers,
      activeLayerCalls: activeLayerCalls,
      visibilityCalls: visibilityCalls,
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

Future<void> pumpAnimationApp(
  WidgetTester tester, {
  ProviderContainer? container,
  bool projectReady = true,
  bool initialized = false,
  List<EngineResizeCall>? resizeCalls,
  List<EngineLayerSnapshot> timelineLayers = const [],
  List<EngineSetActiveLayerCall>? activeLayerCalls,
  List<EngineSetLayerVisibleCall>? visibilityCalls,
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
  }) : timelineLayers = List<EngineLayerSnapshot>.from(timelineLayers),
       activeLayerId = timelineLayers.isEmpty ? 0 : timelineLayers.first.id;

  final bool projectReady;
  final bool initialized;
  final List<EngineResizeCall>? resizeCalls;
  final List<EngineSetActiveLayerCall>? activeLayerCalls;
  final List<EngineSetLayerVisibleCall>? visibilityCalls;
  List<EngineLayerSnapshot> timelineLayers;
  int activeLayerId;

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
