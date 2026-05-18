import 'package:animation_app/app.dart';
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
}) {
  return engineServiceProvider.overrideWith(
    () => _HarnessEngineService(
      projectReady: projectReady,
      initialized: initialized,
      resizeCalls: resizeCalls,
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

Future<void> pumpAnimationApp(
  WidgetTester tester, {
  ProviderContainer? container,
  bool projectReady = true,
  bool initialized = false,
  List<EngineResizeCall>? resizeCalls,
}) async {
  final Widget root = container == null
      ? ProviderScope(
          overrides: [
            readyEngineServiceOverride(
              projectReady: projectReady,
              initialized: initialized,
              resizeCalls: resizeCalls,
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
  });

  final bool projectReady;
  final bool initialized;
  final List<EngineResizeCall>? resizeCalls;
  int _nextTextureId = 10;
  int _nextViewportId = 100;

  @override
  EngineState build() => EngineState(
    initialized: initialized,
    textureId: initialized ? 1 : -1,
    projectSettings: projectReady
        ? const EngineProjectSettings.defaults()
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
  Future<EngineViewportTexture> createViewportTexture({
    required int width,
    required int height,
    required int compositionId,
    int requestedFrame = 0,
  }) async {
    return EngineViewportTexture(
      textureId: _nextTextureId++,
      nativeViewportId: _nextViewportId++,
      compositionId: compositionId,
      requestedFrame: requestedFrame,
      outputWidth: width,
      outputHeight: height,
    );
  }

  @override
  Future<void> resizeViewportTexture({
    required int textureId,
    required int width,
    required int height,
  }) async {
    resizeCalls?.add(
      EngineResizeCall(width: width, height: height, init: false),
    );
  }

  @override
  Future<void> setViewportComposition({
    required int nativeViewportId,
    required int compositionId,
    int requestedFrame = 0,
  }) async {}

  @override
  Future<void> setActiveComposition(int compositionId) async {}

  @override
  Future<void> destroyViewportTexture(int textureId) async {}
}
