import 'package:animation_app/app.dart';
import 'package:animation_app/shared/engine/engine_project_settings.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart' show Override;

Override readyEngineServiceOverride({bool projectReady = true}) {
  return engineServiceProvider.overrideWith(
    () => _HarnessEngineService(projectReady: projectReady),
  );
}

Future<void> pumpAnimationApp(
  WidgetTester tester, {
  ProviderContainer? container,
  bool projectReady = true,
}) async {
  final Widget root = container == null
      ? ProviderScope(
          overrides: [readyEngineServiceOverride(projectReady: projectReady)],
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
  _HarnessEngineService({required this.projectReady});

  final bool projectReady;

  @override
  EngineState build() => EngineState(
    initialized: false,
    textureId: -1,
    projectSettings: projectReady
        ? const EngineProjectSettings.defaults()
        : null,
  );

  @override
  Future<int> init(int width, int height) async => -1;

  @override
  Future<void> resizeOutput(int width, int height) async {}
}
