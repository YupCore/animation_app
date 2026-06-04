import 'dart:async';
import 'dart:io';

import 'package:animation_app/features/editor_shell/application/project_file_dialog_client.dart';
import 'package:animation_app/features/editor_shell/application/project_session_store.dart';
import 'package:animation_app/features/editor_shell/application/project_startup_controller.dart';
import 'package:animation_app/features/editor_shell/domain/project_session_state.dart';
import 'package:animation_app/features/editor_shell/domain/project_startup_state.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/engine/engine_composition_settings.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:path/path.dart' as p;

void main() {
  TestWidgetsFlutterBinding.ensureInitialized();

  test('project window state allows one active create or settings window', () {
    final engine = _FakeEngineService(
      initialized: true,
      initialSettings: const EngineCompositionSettings.defaults(),
    );
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => engine)],
    );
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
      ProjectWindowKind.compositionSettings,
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

      const settings = EngineCompositionSettings(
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

      expect(engine.createdSettings, <EngineCompositionSettings>[settings]);
      final viewport = container.read(viewportPanelControllerProvider);
      expect(viewport.compositionWidth, 1280);
      expect(viewport.compositionHeight, 720);
      expect(engine.layerQueries, [1]);
      expect(container.read(timelinePanelControllerProvider).layers, isEmpty);
      expect(container.read(projectStartupControllerProvider).busy, isFalse);
      expect(
        container.read(projectStartupControllerProvider).errorMessage,
        isNull,
      );
    },
  );

  test('createProject with name renames root composition', () async {
    final engine = _FakeEngineService(initialized: true);
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => engine)],
    );
    addTearDown(container.dispose);

    await container
        .read(projectStartupControllerProvider.notifier)
        .createProject(
          const EngineCompositionSettings.defaults(),
          projectName: 'Demo',
        );

    expect(engine.renamedCompositions, <_RenameCompositionCall>[
      const _RenameCompositionCall(compositionId: 1, name: 'Demo'),
    ]);
    final snapshot = container.read(engineServiceProvider).projectSnapshot;
    expect(snapshot?.compositions.single.name, 'Demo');
    expect(
      container.read(viewportPanelControllerProvider).activeCompositionTitle,
      'Demo',
    );
    expect(engine.layerQueries, [1]);
  });

  test(
    'createComposition creates, renames, opens, and refreshes timeline',
    () async {
      final engine = _FakeEngineService(
        initialized: true,
        initialSettings: const EngineCompositionSettings.defaults(),
      );
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => engine)],
      );
      addTearDown(container.dispose);

      const settings = EngineCompositionSettings(
        width: 640,
        height: 360,
        fpsNumerator: 24,
        fpsDenominator: 1,
        durationFrames: 120,
        backgroundR: 0,
        backgroundG: 0,
        backgroundB: 0,
        backgroundA: 0,
      );

      await container
          .read(projectStartupControllerProvider.notifier)
          .createComposition(settings, compositionName: 'Scene A');

      expect(engine.createdCompositions, [settings]);
      expect(engine.updatedCompositionSettings, isEmpty);
      expect(engine.renamedCompositions, [
        const _RenameCompositionCall(compositionId: 2, name: 'Scene A'),
      ]);
      expect(engine.activeCompositionIds, [2]);
      expect(
        container.read(viewportPanelControllerProvider).activeCompositionId,
        2,
      );
      expect(
        container.read(viewportPanelControllerProvider).activeCompositionTitle,
        'Scene A',
      );
      expect(engine.layerQueries, [2]);
      expect(
        container.read(projectStartupControllerProvider).activeWindow,
        isNull,
      );
    },
  );

  test('openCreateCompositionWindow requires a ready project', () {
    final engine = _FakeEngineService(initialized: true);
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => engine)],
    );
    addTearDown(container.dispose);

    container
        .read(projectStartupControllerProvider.notifier)
        .openCreateCompositionWindow();

    expect(
      container.read(projectStartupControllerProvider).activeWindow,
      isNull,
    );
  });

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
          .createProject(const EngineCompositionSettings.defaults()),
      throwsA(isA<StateError>()),
    );

    final viewport = container.read(viewportPanelControllerProvider);
    expect(viewport.compositionWidth, 0);
    expect(viewport.compositionHeight, 0);
    expect(
      container.read(projectStartupControllerProvider).errorMessage,
      contains('native create failed'),
    );
  });

  test(
    'openProjectWithDialog loads picked path and applies loaded settings',
    () async {
      final loadedSettings = const EngineCompositionSettings(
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
      expect(viewport.compositionWidth, 2048);
      expect(viewport.compositionHeight, 1024);
      expect(engine.layerQueries, [1]);
      expect(container.read(timelinePanelControllerProvider).layers, isEmpty);
    },
  );

  test('loadRestoreCandidate exposes existing last project path', () async {
    final dir = await Directory.systemTemp.createTemp('animation_app_session_');
    addTearDown(() => dir.delete(recursive: true));
    final sessionFile = File(p.join(dir.path, 'project_session.ini'));
    final projectFile = File(p.join(dir.path, 'restorable.animproj'));
    await projectFile.writeAsString('placeholder');
    final store = ProjectSessionStore(fileResolver: () async => sessionFile);
    await store.saveSession(
      ProjectSessionState(lastProjectPath: projectFile.path),
    );
    final engine = _FakeEngineService(initialized: true);
    final container = ProviderContainer.test(
      overrides: [
        engineServiceProvider.overrideWith(() => engine),
        projectSessionStoreProvider.overrideWithValue(store),
      ],
    );
    addTearDown(container.dispose);

    await container
        .read(projectStartupControllerProvider.notifier)
        .loadRestoreCandidate();

    final state = container.read(projectStartupControllerProvider);
    expect(state.restoreCandidateLoading, isFalse);
    expect(state.lastProjectPath, projectFile.path);
  });

  test('loadRestoreCandidate clears missing last project path', () async {
    final dir = await Directory.systemTemp.createTemp('animation_app_session_');
    addTearDown(() => dir.delete(recursive: true));
    final sessionFile = File(p.join(dir.path, 'project_session.ini'));
    final missingProject = File(p.join(dir.path, 'missing.animproj'));
    final store = ProjectSessionStore(fileResolver: () async => sessionFile);
    await store.saveSession(
      ProjectSessionState(lastProjectPath: missingProject.path),
    );
    final engine = _FakeEngineService(initialized: true);
    final container = ProviderContainer.test(
      overrides: [
        engineServiceProvider.overrideWith(() => engine),
        projectSessionStoreProvider.overrideWithValue(store),
      ],
    );
    addTearDown(container.dispose);

    await container
        .read(projectStartupControllerProvider.notifier)
        .loadRestoreCandidate();

    expect(
      container.read(projectStartupControllerProvider).lastProjectPath,
      isNull,
    );
    expect((await store.loadSession()).lastProjectPath, isNull);
  });

  test(
    'in-flight restore candidate does not overwrite explicitly recorded path',
    () async {
      final store = _ControlledSessionStore();
      final engine = _FakeEngineService(initialized: true);
      final container = ProviderContainer.test(
        overrides: [
          engineServiceProvider.overrideWith(() => engine),
          projectSessionStoreProvider.overrideWithValue(store),
        ],
      );
      addTearDown(container.dispose);

      final controller = container.read(
        projectStartupControllerProvider.notifier,
      );
      final pendingCandidate = controller.loadRestoreCandidate();
      await Future<void>.delayed(Duration.zero);

      await controller.recordProjectPath('D:/projects/new.animproj');
      store.completeLoad(
        const ProjectSessionState(lastProjectPath: 'D:/projects/old.animproj'),
      );
      await pendingCandidate;

      final state = container.read(projectStartupControllerProvider);
      expect(state.restoreCandidateLoading, isFalse);
      expect(state.lastProjectPath, 'D:/projects/new.animproj');
      expect(store.savedSessions.map((session) => session.lastProjectPath), [
        'D:/projects/new.animproj',
      ]);
    },
  );

  test('restoreLastProject loads saved path and applies project', () async {
    final dir = await Directory.systemTemp.createTemp('animation_app_session_');
    addTearDown(() => dir.delete(recursive: true));
    final sessionFile = File(p.join(dir.path, 'project_session.ini'));
    final projectFile = File(p.join(dir.path, 'restore.animproj'));
    await projectFile.writeAsString('placeholder');
    final store = ProjectSessionStore(fileResolver: () async => sessionFile);
    await store.saveSession(
      ProjectSessionState(lastProjectPath: projectFile.path),
    );
    final loadedSettings = const EngineCompositionSettings(
      width: 1280,
      height: 720,
      fpsNumerator: 24,
      fpsDenominator: 1,
      durationFrames: 240,
      backgroundR: 0,
      backgroundG: 0,
      backgroundB: 0,
      backgroundA: 0,
    );
    final engine = _FakeEngineService(
      initialized: true,
      loadedSettings: loadedSettings,
    );
    final container = ProviderContainer.test(
      overrides: [
        engineServiceProvider.overrideWith(() => engine),
        projectSessionStoreProvider.overrideWithValue(store),
      ],
    );
    addTearDown(container.dispose);

    final controller = container.read(
      projectStartupControllerProvider.notifier,
    );
    await controller.loadRestoreCandidate();
    await controller.restoreLastProject();

    expect(engine.loadedPaths, [projectFile.path]);
    expect(
      container.read(viewportPanelControllerProvider).compositionWidth,
      1280,
    );
    expect(container.read(projectStartupControllerProvider).busy, isFalse);
    expect(
      container.read(projectStartupControllerProvider).errorMessage,
      isNull,
    );
    expect((await store.loadSession()).lastProjectPath, projectFile.path);
  });

  test('restoreLastProject failure clears candidate and shows error', () async {
    final dir = await Directory.systemTemp.createTemp('animation_app_session_');
    addTearDown(() => dir.delete(recursive: true));
    final sessionFile = File(p.join(dir.path, 'project_session.ini'));
    final projectFile = File(p.join(dir.path, 'restore-fails.animproj'));
    await projectFile.writeAsString('placeholder');
    final store = ProjectSessionStore(fileResolver: () async => sessionFile);
    await store.saveSession(
      ProjectSessionState(lastProjectPath: projectFile.path),
    );
    final engine = _FakeEngineService(
      initialized: true,
      loadFailure: StateError('native load failed'),
    );
    final container = ProviderContainer.test(
      overrides: [
        engineServiceProvider.overrideWith(() => engine),
        projectSessionStoreProvider.overrideWithValue(store),
      ],
    );
    addTearDown(container.dispose);

    final controller = container.read(
      projectStartupControllerProvider.notifier,
    );
    await controller.loadRestoreCandidate();
    await controller.restoreLastProject();

    expect(engine.loadedPaths, [projectFile.path]);
    final state = container.read(projectStartupControllerProvider);
    expect(state.busy, isFalse);
    expect(state.lastProjectPath, isNull);
    expect(state.errorMessage, contains('native load failed'));
    expect(container.read(engineServiceProvider).projectSnapshot, isNull);
    expect((await store.loadSession()).lastProjectPath, isNull);
  });

  test(
    'updateDefaultCompositionSettings reapplies root composition settings',
    () async {
      final engine = _FakeEngineService(
        initialized: true,
        initialSettings: const EngineCompositionSettings.defaults(),
      );
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => engine)],
      );
      addTearDown(container.dispose);

      const settings = EngineCompositionSettings(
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
          .updateDefaultCompositionSettings(settings);

      expect(engine.updatedCompositionSettings, [const (1, settings)]);
      expect(engine.snapshotQueries, 1);
      final viewport = container.read(viewportPanelControllerProvider);
      expect(viewport.compositionWidth, 1440);
      expect(viewport.compositionHeight, 900);
      expect(
        container.read(timelinePanelControllerProvider).durationFrames,
        360,
      );
      expect(container.read(projectStartupControllerProvider).busy, isFalse);
      expect(
        container.read(projectStartupControllerProvider).errorMessage,
        isNull,
      );
    },
  );

  test(
    'updateDefaultCompositionSettings failure leaves viewport unchanged',
    () async {
      final engine = _FakeEngineService(
        initialized: true,
        initialSettings: const EngineCompositionSettings.defaults(),
        updateFailure: StateError('native update failed'),
      );
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => engine)],
      );
      addTearDown(container.dispose);

      await expectLater(
        container
            .read(projectStartupControllerProvider.notifier)
            .updateDefaultCompositionSettings(
              const EngineCompositionSettings(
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
      expect(viewport.compositionWidth, 1920);
      expect(viewport.compositionHeight, 1080);
      expect(
        container.read(projectStartupControllerProvider).errorMessage,
        contains('native update failed'),
      );
    },
  );
}

class _ControlledSessionStore extends ProjectSessionStore {
  final Completer<ProjectSessionState> _loadCompleter =
      Completer<ProjectSessionState>();
  final List<ProjectSessionState> savedSessions = <ProjectSessionState>[];

  @override
  Future<ProjectSessionState> loadSession() => _loadCompleter.future;

  @override
  Future<void> saveSession(ProjectSessionState session) async {
    savedSessions.add(session);
  }

  void completeLoad(ProjectSessionState session) {
    _loadCompleter.complete(session);
  }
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
    this.loadFailure,
    this.loadedSettings,
    this.initialSettings,
  });

  final bool initialized;
  final Object? createFailure;
  final Object? updateFailure;
  final Object? loadFailure;
  final EngineCompositionSettings? loadedSettings;
  final EngineCompositionSettings? initialSettings;
  final List<EngineCompositionSettings> createdSettings =
      <EngineCompositionSettings>[];
  final List<EngineCompositionSettings> createdCompositions =
      <EngineCompositionSettings>[];
  final List<(int compositionId, EngineCompositionSettings settings)>
  updatedCompositionSettings =
      <(int compositionId, EngineCompositionSettings settings)>[];
  final List<int> activeCompositionIds = <int>[];
  final List<_RenameCompositionCall> renamedCompositions =
      <_RenameCompositionCall>[];
  final List<String> loadedPaths = <String>[];
  final List<int> layerQueries = <int>[];
  int snapshotQueries = 0;

  @override
  EngineState build() => EngineState(
    initialized: initialized,
    textureId: initialized ? 1 : -1,
    projectSnapshot: initialSettings == null
        ? null
        : _snapshotFromSettings(initialSettings!),
  );

  @override
  Future<void> createProject(EngineCompositionSettings settings) async {
    final failure = createFailure;
    if (failure != null) {
      throw failure;
    }
    createdSettings.add(settings);
    state = state.copyWith(
      currentFilePath: () => null,
      projectSnapshot: () => EngineProjectSnapshot(
        defaultCompositionId: 1,
        activeCompositionId: 1,
        compositions: [
          EngineCompositionSnapshot(
            id: 1,
            name: 'Composition 1',
            width: settings.width,
            height: settings.height,
            fpsNumerator: settings.fpsNumerator,
            fpsDenominator: settings.fpsDenominator,
            durationFrames: settings.durationFrames,
            backgroundR: settings.backgroundR,
            backgroundG: settings.backgroundG,
            backgroundB: settings.backgroundB,
            backgroundA: settings.backgroundA,
          ),
        ],
      ),
    );
  }

  @override
  Future<EngineProjectSnapshot> getProjectSnapshot() async {
    snapshotQueries += 1;
    final snapshot = state.projectSnapshot;
    if (snapshot == null) {
      throw StateError('No project snapshot.');
    }
    return snapshot;
  }

  @override
  Future<void> renameComposition({
    required int compositionId,
    required String name,
  }) async {
    renamedCompositions.add(
      _RenameCompositionCall(compositionId: compositionId, name: name),
    );
    final snapshot = state.projectSnapshot;
    if (snapshot == null) {
      return;
    }
    state = state.copyWith(
      projectSnapshot: () => EngineProjectSnapshot(
        defaultCompositionId: snapshot.defaultCompositionId,
        activeCompositionId: snapshot.activeCompositionId,
        compositions: [
          for (final composition in snapshot.compositions)
            if (composition.id == compositionId)
              EngineCompositionSnapshot(
                id: composition.id,
                name: name,
                width: composition.width,
                height: composition.height,
                fpsNumerator: composition.fpsNumerator,
                fpsDenominator: composition.fpsDenominator,
                durationFrames: composition.durationFrames,
                backgroundR: composition.backgroundR,
                backgroundG: composition.backgroundG,
                backgroundB: composition.backgroundB,
                backgroundA: composition.backgroundA,
              )
            else
              composition,
        ],
      ),
    );
  }

  @override
  Future<int> createComposition(EngineCompositionSettings settings) async {
    createdCompositions.add(settings);
    final snapshot = state.projectSnapshot;
    if (snapshot == null) {
      throw StateError('No active project.');
    }
    final compositionId =
        snapshot.compositions
            .map((composition) => composition.id)
            .reduce((left, right) => left > right ? left : right) +
        1;
    state = state.copyWith(
      projectSnapshot: () => EngineProjectSnapshot(
        defaultCompositionId: snapshot.defaultCompositionId,
        activeCompositionId: snapshot.activeCompositionId,
        compositions: [
          ...snapshot.compositions,
          EngineCompositionSnapshot(
            id: compositionId,
            name: 'Composition $compositionId',
            width: settings.width,
            height: settings.height,
            fpsNumerator: settings.fpsNumerator,
            fpsDenominator: settings.fpsDenominator,
            durationFrames: settings.durationFrames,
            backgroundR: settings.backgroundR,
            backgroundG: settings.backgroundG,
            backgroundB: settings.backgroundB,
            backgroundA: settings.backgroundA,
          ),
        ],
      ),
    );
    return compositionId;
  }

  @override
  Future<void> updateCompositionSettings({
    required int compositionId,
    required EngineCompositionSettings settings,
  }) async {
    final failure = updateFailure;
    if (failure != null) {
      throw failure;
    }
    updatedCompositionSettings.add((compositionId, settings));
    final snapshot = state.projectSnapshot;
    if (snapshot == null) {
      return;
    }
    state = state.copyWith(
      projectSnapshot: () => EngineProjectSnapshot(
        defaultCompositionId: snapshot.defaultCompositionId,
        activeCompositionId: snapshot.activeCompositionId,
        compositions: [
          for (final composition in snapshot.compositions)
            if (composition.id == compositionId)
              EngineCompositionSnapshot(
                id: composition.id,
                name: composition.name,
                width: settings.width,
                height: settings.height,
                fpsNumerator: settings.fpsNumerator,
                fpsDenominator: settings.fpsDenominator,
                durationFrames: settings.durationFrames,
                backgroundR: settings.backgroundR,
                backgroundG: settings.backgroundG,
                backgroundB: settings.backgroundB,
                backgroundA: settings.backgroundA,
              )
            else
              composition,
        ],
      ),
    );
  }

  @override
  Future<void> setActiveComposition(int compositionId) async {
    activeCompositionIds.add(compositionId);
    final snapshot = state.projectSnapshot;
    if (snapshot == null) {
      return;
    }
    state = state.copyWith(
      projectSnapshot: () => EngineProjectSnapshot(
        defaultCompositionId: snapshot.defaultCompositionId,
        activeCompositionId: compositionId,
        compositions: snapshot.compositions,
      ),
    );
  }

  @override
  Future<void> load(String path) async {
    loadedPaths.add(path);
    final failure = loadFailure;
    if (failure != null) {
      throw failure;
    }
    final settings = loadedSettings;
    state = state.copyWith(
      currentFilePath: () => path,
      projectSnapshot: settings == null
          ? null
          : () => EngineProjectSnapshot(
              defaultCompositionId: 1,
              activeCompositionId: 1,
              compositions: [
                EngineCompositionSnapshot(
                  id: 1,
                  name: 'Composition 1',
                  width: settings.width,
                  height: settings.height,
                  fpsNumerator: settings.fpsNumerator,
                  fpsDenominator: settings.fpsDenominator,
                  durationFrames: settings.durationFrames,
                  backgroundR: settings.backgroundR,
                  backgroundG: settings.backgroundG,
                  backgroundB: settings.backgroundB,
                  backgroundA: settings.backgroundA,
                ),
              ],
            ),
    );
  }

  @override
  Future<EngineCompositionLayerList> getCompositionLayers(
    int compositionId,
  ) async {
    layerQueries.add(compositionId);
    return EngineCompositionLayerList(
      compositionId: compositionId,
      activeLayerId: 0,
      layers: const <EngineLayerSnapshot>[],
    );
  }

  @override
  Future<EngineCompositionTimelineSnapshot> getCompositionTimeline(
    int compositionId,
  ) async {
    final snapshot = state.projectSnapshot;
    final composition = snapshot?.compositions.firstWhere(
      (entry) => entry.id == compositionId,
      orElse: () => snapshot.compositions.first,
    );
    return EngineCompositionTimelineSnapshot(
      compositionId: compositionId,
      activeLayerId: 0,
      activeFrame: 0,
      durationFrames: composition?.durationFrames ?? 600,
      fpsNumerator: composition?.fpsNumerator ?? 60,
      fpsDenominator: composition?.fpsDenominator ?? 1,
      onionSkin: EngineOnionSkinSettingsSnapshot.defaults,
      rasterLayers: const [],
    );
  }
}

class _RenameCompositionCall {
  const _RenameCompositionCall({
    required this.compositionId,
    required this.name,
  });

  final int compositionId;
  final String name;

  @override
  bool operator ==(Object other) {
    return other is _RenameCompositionCall &&
        other.compositionId == compositionId &&
        other.name == name;
  }

  @override
  int get hashCode => Object.hash(compositionId, name);
}

EngineProjectSnapshot _snapshotFromSettings(
  EngineCompositionSettings settings,
) {
  return EngineProjectSnapshot(
    defaultCompositionId: 1,
    activeCompositionId: 1,
    compositions: [
      EngineCompositionSnapshot(
        id: 1,
        name: 'Composition 1',
        width: settings.width,
        height: settings.height,
        fpsNumerator: settings.fpsNumerator,
        fpsDenominator: settings.fpsDenominator,
        durationFrames: settings.durationFrames,
        backgroundR: settings.backgroundR,
        backgroundG: settings.backgroundG,
        backgroundB: settings.backgroundB,
        backgroundA: settings.backgroundA,
      ),
    ],
  );
}
