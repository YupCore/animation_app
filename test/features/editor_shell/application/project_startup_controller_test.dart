import 'package:animation_app/features/editor_shell/application/project_file_dialog_client.dart';
import 'package:animation_app/features/editor_shell/application/project_startup_controller.dart';
import 'package:animation_app/features/editor_shell/domain/project_startup_state.dart';
import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/shared/engine/engine_project_settings.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test('project window state allows one active create or settings window', () {
    final container = ProviderContainer.test();
    addTearDown(container.dispose);

    final controller = container.read(
      projectStartupControllerProvider.notifier,
    );

    controller.openCreateWindow();
    expect(
      container.read(projectStartupControllerProvider).activeWindow,
      ProjectWindowKind.create,
    );

    controller.openSettingsWindow();
    expect(
      container.read(projectStartupControllerProvider).activeWindow,
      ProjectWindowKind.settings,
    );

    controller.closeProjectWindow();
    expect(
      container.read(projectStartupControllerProvider).activeWindow,
      isNull,
    );
  });

  test(
    'createProject updates engine and viewport after native success',
    () async {
      final engine = _FakeEngineService(initialized: true);
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => engine)],
      );
      addTearDown(container.dispose);

      const settings = EngineProjectSettings(
        width: 1280,
        height: 720,
        fpsNumerator: 24,
        fpsDenominator: 1,
        durationFrames: 240,
        backgroundR: 0.0,
        backgroundG: 0.0,
        backgroundB: 0.0,
        backgroundA: 1.0,
      );

      await container
          .read(projectStartupControllerProvider.notifier)
          .createProject(settings);

      expect(engine.createdSettings, <EngineProjectSettings>[settings]);
      final viewport = container.read(viewportPanelControllerProvider);
      expect(viewport.activeComposition.width, 1280);
      expect(viewport.activeComposition.height, 720);
      expect(container.read(projectStartupControllerProvider).busy, isFalse);
      expect(
        container.read(projectStartupControllerProvider).errorMessage,
        isNull,
      );
    },
  );

  test('createProject failure leaves viewport unchanged', () async {
    final engine = _FakeEngineService(
      initialized: true,
      createFailure: StateError('native create failed'),
    );
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => engine)],
    );
    addTearDown(container.dispose);

    await expectLater(
      container
          .read(projectStartupControllerProvider.notifier)
          .createProject(const EngineProjectSettings.defaults()),
      throwsA(isA<StateError>()),
    );

    final viewport = container.read(viewportPanelControllerProvider);
    expect(viewport.activeComposition.width, 1920);
    expect(viewport.activeComposition.height, 1080);
    expect(
      container.read(projectStartupControllerProvider).errorMessage,
      contains('native create failed'),
    );
  });

  test(
    'openProjectWithDialog loads picked path and applies loaded settings',
    () async {
      final loadedSettings = const EngineProjectSettings(
        width: 2048,
        height: 1024,
        fpsNumerator: 30,
        fpsDenominator: 1,
        durationFrames: 300,
        backgroundR: 0.0,
        backgroundG: 0.0,
        backgroundB: 0.0,
        backgroundA: 0.0,
      );
      final engine = _FakeEngineService(
        initialized: true,
        loadedSettings: loadedSettings,
      );
      final dialogs = _FakeProjectFileDialogClient(
        openPath: 'D:/projects/open.animproj',
      );
      final container = ProviderContainer.test(
        overrides: [
          engineServiceProvider.overrideWith(() => engine),
          projectFileDialogClientProvider.overrideWithValue(dialogs),
        ],
      );
      addTearDown(container.dispose);

      await container
          .read(projectStartupControllerProvider.notifier)
          .openProjectWithDialog();

      expect(engine.loadedPaths, <String>['D:/projects/open.animproj']);
      final viewport = container.read(viewportPanelControllerProvider);
      expect(viewport.activeComposition.width, 2048);
      expect(viewport.activeComposition.height, 1024);
    },
  );

  test(
    'updateProjectSettings updates engine and viewport after native success',
    () async {
      final engine = _FakeEngineService(
        initialized: true,
        projectSettings: const EngineProjectSettings.defaults(),
      );
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => engine)],
      );
      addTearDown(container.dispose);

      const settings = EngineProjectSettings(
        width: 1440,
        height: 900,
        fpsNumerator: 30,
        fpsDenominator: 1,
        durationFrames: 360,
        backgroundR: 0.2,
        backgroundG: 0.3,
        backgroundB: 0.4,
        backgroundA: 1.0,
      );

      await container
          .read(projectStartupControllerProvider.notifier)
          .updateProjectSettings(settings);

      expect(engine.updatedSettings, <EngineProjectSettings>[settings]);
      final viewport = container.read(viewportPanelControllerProvider);
      expect(viewport.activeComposition.width, 1440);
      expect(viewport.activeComposition.height, 900);
      expect(container.read(projectStartupControllerProvider).busy, isFalse);
      expect(
        container.read(projectStartupControllerProvider).errorMessage,
        isNull,
      );
    },
  );

  test('updateProjectSettings failure leaves viewport unchanged', () async {
    final engine = _FakeEngineService(
      initialized: true,
      projectSettings: const EngineProjectSettings.defaults(),
      updateFailure: StateError('native update failed'),
    );
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => engine)],
    );
    addTearDown(container.dispose);

    await expectLater(
      container
          .read(projectStartupControllerProvider.notifier)
          .updateProjectSettings(
            const EngineProjectSettings(
              width: 1440,
              height: 900,
              fpsNumerator: 30,
              fpsDenominator: 1,
              durationFrames: 360,
              backgroundR: 0.2,
              backgroundG: 0.3,
              backgroundB: 0.4,
              backgroundA: 1.0,
            ),
          ),
      throwsA(isA<StateError>()),
    );

    final viewport = container.read(viewportPanelControllerProvider);
    expect(viewport.activeComposition.width, 1920);
    expect(viewport.activeComposition.height, 1080);
    expect(
      container.read(projectStartupControllerProvider).errorMessage,
      contains('native update failed'),
    );
  });
}

class _FakeProjectFileDialogClient implements ProjectFileDialogClient {
  _FakeProjectFileDialogClient({this.openPath});

  final String? openPath;

  @override
  Future<String?> pickOpenProjectPath() async => openPath;

  @override
  Future<String?> pickSaveProjectPath() async => null;
}

class _FakeEngineService extends EngineService {
  _FakeEngineService({
    required this.initialized,
    this.createFailure,
    this.updateFailure,
    this.loadedSettings,
    this.projectSettings,
  });

  final bool initialized;
  final Object? createFailure;
  final Object? updateFailure;
  final EngineProjectSettings? loadedSettings;
  final EngineProjectSettings? projectSettings;
  final List<EngineProjectSettings> createdSettings = <EngineProjectSettings>[];
  final List<EngineProjectSettings> updatedSettings = <EngineProjectSettings>[];
  final List<String> loadedPaths = <String>[];

  @override
  EngineState build() => EngineState(
    initialized: initialized,
    textureId: initialized ? 1 : -1,
    projectSettings: projectSettings,
  );

  @override
  Future<void> createProject(EngineProjectSettings settings) async {
    final failure = createFailure;
    if (failure != null) {
      throw failure;
    }
    createdSettings.add(settings);
    state = state.copyWith(
      currentFilePath: () => null,
      projectSettings: () => settings,
    );
  }

  @override
  Future<void> updateProjectSettings(EngineProjectSettings settings) async {
    final failure = updateFailure;
    if (failure != null) {
      throw failure;
    }
    updatedSettings.add(settings);
    state = state.copyWith(projectSettings: () => settings);
  }

  @override
  Future<void> load(String path) async {
    loadedPaths.add(path);
    state = state.copyWith(
      currentFilePath: () => path,
      projectSettings: () => loadedSettings,
    );
  }
}
