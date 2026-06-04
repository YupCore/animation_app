import 'package:animation_app/features/editor_shell/application/editor_dock_controller.dart';
import 'package:animation_app/features/editor_shell/application/editor_history_controller.dart';
import 'package:animation_app/features/editor_shell/application/project_file_dialog_client.dart';
import 'package:animation_app/features/editor_shell/application/project_startup_controller.dart';
import 'package:animation_app/features/editor_shell/application/top_menu_controller.dart';
import 'package:animation_app/features/editor_shell/domain/editor_dock_models.dart';
import 'package:animation_app/features/editor_shell/domain/editor_history_models.dart';
import 'package:animation_app/features/editor_shell/domain/project_startup_state.dart';
import 'package:animation_app/features/editor_shell/domain/top_menu_models.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/engine/engine_composition_settings.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  TestWidgetsFlutterBinding.ensureInitialized();

  test('top menu panel toggle actions mutate dock visibility', () async {
    final container = ProviderContainer();
    addTearDown(container.dispose);

    final controller = container.read(topMenuControllerProvider);

    await controller.run(TopMenuActionId.toggleToolsPanel);
    await controller.run(TopMenuActionId.toggleMediaPanel);
    await controller.run(TopMenuActionId.toggleEffectsPanel);
    await controller.run(TopMenuActionId.toggleLayerPropertiesPanel);

    final state = container.read(editorDockControllerProvider);
    expect(state.toolsVisible, isFalse);
    expect(state.mediaVisible, isFalse);
    expect(state.effectsVisible, isFalse);
    expect(state.layerPropertiesVisible, isFalse);
  });

  test('edit menu undo redo actions reflect history availability', () async {
    final calls = <String>[];
    final container = ProviderContainer();
    addTearDown(container.dispose);
    final history = container.read(editorHistoryControllerProvider.notifier);

    var editItems = container
        .read(topMenuGroupsProvider)
        .firstWhere((group) => group.label == 'Edit')
        .items;
    expect(editItems[0].action, TopMenuActionId.undo);
    expect(editItems[0].enabled, isFalse);
    expect(editItems[1].action, TopMenuActionId.redo);
    expect(editItems[1].enabled, isFalse);

    history.recordApplied(
      CallbackHistoryCommand(
        label: 'Menu Edit',
        undo: (_) => calls.add('undo'),
        redo: (_) => calls.add('redo'),
      ),
    );
    editItems = container
        .read(topMenuGroupsProvider)
        .firstWhere((group) => group.label == 'Edit')
        .items;
    expect(editItems[0].enabled, isTrue);

    await container.read(topMenuControllerProvider).run(TopMenuActionId.undo);
    await container.read(topMenuControllerProvider).run(TopMenuActionId.redo);

    expect(calls, <String>['undo', 'redo']);
  });

  test('top menu reset layout action bumps layout revision', () async {
    final container = ProviderContainer();
    addTearDown(container.dispose);

    final dock = container.read(editorDockControllerProvider.notifier);
    dock.setPanelVisible(EditorDockPanelId.tools, false);
    final before = container.read(editorDockControllerProvider).layoutRevision;

    await container
        .read(topMenuControllerProvider)
        .run(TopMenuActionId.resetLayout);

    final after = container.read(editorDockControllerProvider);
    expect(after.layoutRevision, before + 1);
    expect(after.toolsVisible, isTrue);
    expect(after.viewportVisible, isTrue);
    expect(after.timelineVisible, isTrue);
    expect(after.propertiesVisible, isTrue);
    expect(after.mediaVisible, isTrue);
    expect(after.effectsVisible, isTrue);
    expect(after.layerPropertiesVisible, isTrue);
  });

  test('save uses existing project path without save-as dialog', () async {
    final engine = _FakeEngineService(
      initialized: true,
      projectReady: true,
      currentFilePath: 'D:/projects/existing.animproj',
    );
    final dialogs = _FakeProjectFileDialogClient();
    final container = ProviderContainer(
      overrides: [
        engineServiceProvider.overrideWith(() => engine),
        projectFileDialogClientProvider.overrideWithValue(dialogs),
      ],
    );
    addTearDown(container.dispose);

    await container
        .read(topMenuControllerProvider)
        .run(TopMenuActionId.saveProject);

    expect(engine.savedPaths, <String>['D:/projects/existing.animproj']);
    expect(dialogs.savePickCalls, 0);
  });

  test('save-as uses picked path and calls engine save', () async {
    final engine = _FakeEngineService(initialized: true, projectReady: true);
    final dialogs = _FakeProjectFileDialogClient(
      savePath: 'D:/projects/new.animproj',
    );
    final container = ProviderContainer(
      overrides: [
        engineServiceProvider.overrideWith(() => engine),
        projectFileDialogClientProvider.overrideWithValue(dialogs),
      ],
    );
    addTearDown(container.dispose);

    await container
        .read(topMenuControllerProvider)
        .run(TopMenuActionId.saveProjectAs);

    expect(dialogs.savePickCalls, 1);
    expect(engine.savedPaths, <String>['D:/projects/new.animproj']);
  });

  test('open uses picked path and calls engine load', () async {
    final engine = _FakeEngineService(initialized: true);
    final dialogs = _FakeProjectFileDialogClient(
      openPath: 'D:/projects/open.animproj',
    );
    final container = ProviderContainer(
      overrides: [
        engineServiceProvider.overrideWith(() => engine),
        projectFileDialogClientProvider.overrideWithValue(dialogs),
      ],
    );
    addTearDown(container.dispose);

    await container
        .read(topMenuControllerProvider)
        .run(TopMenuActionId.openProject);

    expect(dialogs.openPickCalls, 1);
    expect(engine.loadedPaths, <String>['D:/projects/open.animproj']);
  });

  test('new project action opens create project window', () async {
    final engine = _FakeEngineService(initialized: true, projectReady: true);
    final container = ProviderContainer(
      overrides: [engineServiceProvider.overrideWith(() => engine)],
    );
    addTearDown(container.dispose);

    await container
        .read(topMenuControllerProvider)
        .run(TopMenuActionId.newProject);

    expect(
      container.read(projectStartupControllerProvider).activeWindow,
      ProjectWindowKind.create,
    );
  });

  test('Composition Settings action opens settings project window', () async {
    final engine = _FakeEngineService(initialized: true, projectReady: true);
    final container = ProviderContainer(
      overrides: [engineServiceProvider.overrideWith(() => engine)],
    );
    addTearDown(container.dispose);

    await container
        .read(topMenuControllerProvider)
        .run(TopMenuActionId.compositionSettings);

    expect(
      container.read(projectStartupControllerProvider).activeWindow,
      ProjectWindowKind.compositionSettings,
    );
  });

  test('new layer action creates raster layer in active composition', () async {
    final engine = _FakeEngineService(initialized: true, projectReady: true);
    final container = ProviderContainer(
      overrides: [engineServiceProvider.overrideWith(() => engine)],
    );
    addTearDown(container.dispose);

    await container
        .read(topMenuControllerProvider)
        .run(TopMenuActionId.newLayer);

    expect(engine.createdRasterLayerCompositionIds, <int>[1]);
    expect(engine.activeLayerCalls, <(int, int)>[(1, 200)]);
    expect(engine.layerQueryCompositionIds, <int>[1]);
  });

  test('new composition action opens create composition window', () async {
    final engine = _FakeEngineService(initialized: true, projectReady: true);
    final container = ProviderContainer(
      overrides: [engineServiceProvider.overrideWith(() => engine)],
    );
    addTearDown(container.dispose);

    await container
        .read(topMenuControllerProvider)
        .run(TopMenuActionId.newComposition);

    expect(
      container.read(projectStartupControllerProvider).activeWindow,
      ProjectWindowKind.createComposition,
    );
    expect(engine.createdCompositionSettings, isEmpty);
    expect(engine.updatedCompositionIds, isEmpty);
    expect(engine.activeCompositionIds, isEmpty);
    expect(engine.defaultCompositionIds, isEmpty);
    expect(engine.snapshotQueryCalls, 0);
  });

  test('cancelled pickers do not call engine', () async {
    final engine = _FakeEngineService(initialized: true, projectReady: true);
    final dialogs = _FakeProjectFileDialogClient(
      savePath: null,
      openPath: null,
    );
    final container = ProviderContainer(
      overrides: [
        engineServiceProvider.overrideWith(() => engine),
        projectFileDialogClientProvider.overrideWithValue(dialogs),
      ],
    );
    addTearDown(container.dispose);

    final controller = container.read(topMenuControllerProvider);
    await controller.run(TopMenuActionId.saveProjectAs);
    await controller.run(TopMenuActionId.openProject);

    expect(engine.savedPaths, isEmpty);
    expect(engine.loadedPaths, isEmpty);
  });

  test(
    'uninitialized engine disables file actions and skips dialogs',
    () async {
      final engine = _FakeEngineService(initialized: false);
      final dialogs = _FakeProjectFileDialogClient(
        savePath: 'D:/projects/should_not_be_used.animproj',
        openPath: 'D:/projects/should_not_be_used.animproj',
      );
      final container = ProviderContainer(
        overrides: [
          engineServiceProvider.overrideWith(() => engine),
          projectFileDialogClientProvider.overrideWithValue(dialogs),
        ],
      );
      addTearDown(container.dispose);

      final controller = container.read(topMenuControllerProvider);
      expect(controller.isActionEnabled(TopMenuActionId.openProject), isFalse);
      expect(controller.isActionEnabled(TopMenuActionId.newProject), isFalse);
      expect(controller.isActionEnabled(TopMenuActionId.saveProject), isFalse);
      expect(
        controller.isActionEnabled(TopMenuActionId.saveProjectAs),
        isFalse,
      );
      expect(
        controller.isActionEnabled(TopMenuActionId.compositionSettings),
        isFalse,
      );
      expect(
        controller.isActionEnabled(TopMenuActionId.newComposition),
        isFalse,
      );

      await controller.run(TopMenuActionId.openProject);
      await controller.run(TopMenuActionId.newProject);
      await controller.run(TopMenuActionId.saveProject);
      await controller.run(TopMenuActionId.saveProjectAs);
      await controller.run(TopMenuActionId.compositionSettings);
      await controller.run(TopMenuActionId.newComposition);

      expect(dialogs.openPickCalls, 0);
      expect(dialogs.savePickCalls, 0);
      expect(engine.savedPaths, isEmpty);
      expect(engine.loadedPaths, isEmpty);
    },
  );

  test('top menu model enabled flags match controller policy', () {
    for (final initialized in <bool>[false, true]) {
      for (final projectReady in <bool>[false, true]) {
        final engine = _FakeEngineService(
          initialized: initialized,
          projectReady: projectReady,
        );
        final container = ProviderContainer(
          overrides: [engineServiceProvider.overrideWith(() => engine)],
        );
        addTearDown(container.dispose);

        final controller = container.read(topMenuControllerProvider);
        final groups = container.read(topMenuGroupsProvider);
        for (final group in groups) {
          for (final item in group.items) {
            if (item.divider || item.action == null) {
              continue;
            }
            expect(
              item.enabled,
              controller.isActionEnabled(item.action!),
              reason:
                  'Action ${item.action} mismatch for initialized=$initialized projectReady=$projectReady',
            );
          }
        }
      }
    }
  });
}

class _FakeProjectFileDialogClient implements ProjectFileDialogClient {
  _FakeProjectFileDialogClient({this.savePath, this.openPath});

  final String? savePath;
  final String? openPath;
  int savePickCalls = 0;
  int openPickCalls = 0;

  @override
  Future<String?> pickOpenProjectPath() async {
    openPickCalls++;
    return openPath;
  }

  @override
  Future<String?> pickSaveProjectPath() async {
    savePickCalls++;
    return savePath;
  }
}

class _FakeEngineService extends EngineService {
  _FakeEngineService({
    required this.initialized,
    this.projectReady = false,
    this.currentFilePath,
  });

  final bool initialized;
  final bool projectReady;
  final String? currentFilePath;
  final List<String> savedPaths = <String>[];
  final List<String> loadedPaths = <String>[];
  final List<int> createdRasterLayerCompositionIds = <int>[];
  final List<(int compositionId, int layerId)> activeLayerCalls =
      <(int, int)>[];
  final List<int> layerQueryCompositionIds = <int>[];
  final List<EngineCompositionSettings> createdCompositionSettings =
      <EngineCompositionSettings>[];
  final List<int> updatedCompositionIds = <int>[];
  final List<int> activeCompositionIds = <int>[];
  final List<int> defaultCompositionIds = <int>[];
  int _nextLayerId = 200;
  int _nextCompositionId = 2;
  int snapshotQueryCalls = 0;
  List<EngineLayerSnapshot> _layers = <EngineLayerSnapshot>[];
  EngineProjectSnapshot? _snapshot;

  @override
  EngineState build() => EngineState(
    initialized: initialized,
    textureId: initialized ? 1 : -1,
    currentFilePath: currentFilePath,
    projectSnapshot: projectReady ? (_snapshot ??= _projectSnapshot()) : null,
  );

  @override
  Future<void> load(String path) async {
    loadedPaths.add(path);
    state = state.copyWith(
      currentFilePath: () => path,
      projectSnapshot: () => _projectSnapshot(),
    );
  }

  @override
  Future<void> save(String path) async {
    savedPaths.add(path);
    state = state.copyWith(currentFilePath: () => path);
  }

  @override
  Future<int> createComposition(EngineCompositionSettings settings) async {
    createdCompositionSettings.add(settings);
    final compositionId = _nextCompositionId++;
    final snapshot = state.projectSnapshot ?? _projectSnapshot();
    _snapshot = EngineProjectSnapshot(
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
    );
    state = state.copyWith(projectSnapshot: () => _snapshot);
    return compositionId;
  }

  @override
  Future<void> updateCompositionSettings({
    required int compositionId,
    required EngineCompositionSettings settings,
  }) async {
    updatedCompositionIds.add(compositionId);
  }

  @override
  Future<EngineProjectSnapshot> getProjectSnapshot() async {
    snapshotQueryCalls++;
    return state.projectSnapshot ?? _projectSnapshot();
  }

  @override
  Future<void> setActiveComposition(int compositionId) async {
    activeCompositionIds.add(compositionId);
  }

  @override
  Future<void> setDefaultComposition(int compositionId) async {
    defaultCompositionIds.add(compositionId);
  }

  @override
  Future<int> createRasterLayer({
    required int compositionId,
    EngineExposureCreationMode creationMode =
        EngineExposureCreationMode.holdUntilNext,
    int labelSlot = 0,
  }) async {
    createdRasterLayerCompositionIds.add(compositionId);
    final layerId = _nextLayerId++;
    _layers = [
      ..._layers,
      EngineLayerSnapshot(
        compositionId: compositionId,
        id: layerId,
        order: _layers.length,
        kind: EngineLayerKind.raster,
        name: 'Layer $layerId',
        visible: true,
        locked: false,
        fxCount: 0,
        sourceCompositionId: 0,
        labelSlot: labelSlot,
      ),
    ];
    return layerId;
  }

  @override
  Future<void> setActiveLayer({
    required int compositionId,
    required int layerId,
  }) async {
    activeLayerCalls.add((compositionId, layerId));
  }

  @override
  Future<EngineCompositionLayerList> getCompositionLayers(
    int compositionId,
  ) async {
    layerQueryCompositionIds.add(compositionId);
    final layers = [
      for (var index = 0; index < _layers.length; index += 1)
        EngineLayerSnapshot(
          compositionId: compositionId,
          id: _layers[index].id,
          order: index,
          kind: _layers[index].kind,
          name: _layers[index].name,
          visible: _layers[index].visible,
          locked: _layers[index].locked,
          fxCount: _layers[index].fxCount,
          sourceCompositionId: _layers[index].sourceCompositionId,
          labelSlot: _layers[index].labelSlot,
        ),
    ];
    final activeLayerId = layers.isEmpty ? 0 : layers.last.id;
    return EngineCompositionLayerList(
      compositionId: compositionId,
      activeLayerId: activeLayerId,
      layers: layers,
    );
  }
}

EngineProjectSnapshot _projectSnapshot() {
  return const EngineProjectSnapshot(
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
  );
}
