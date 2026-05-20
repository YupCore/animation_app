import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/engine/engine_project_settings.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

final editorProjectSessionControllerProvider =
    Provider<EditorProjectSessionController>(
      EditorProjectSessionController.new,
    );

class EditorProjectSessionController {
  const EditorProjectSessionController(this._ref);

  final Ref _ref;

  EngineService get _engine => _ref.read(engineServiceProvider.notifier);

  Future<void> createProject(
    EngineProjectSettings settings, {
    String projectName = '',
  }) async {
    await _engine.createProject(settings);
    var snapshot = await _currentSnapshot('createProject');
    final trimmedName = projectName.trim();
    if (trimmedName.isNotEmpty) {
      await _engine.renameComposition(
        compositionId: snapshot.defaultCompositionId,
        name: trimmedName,
      );
      snapshot = await _currentSnapshot('renameComposition');
    }
    await applyProjectSnapshot(snapshot);
  }

  Future<void> loadProject(String path) async {
    await _engine.load(path);
    final snapshot = await _currentSnapshot('load');
    await applyProjectSnapshot(snapshot);
  }

  Future<void> openComposition(int compositionId) async {
    final snapshot = _ref.read(engineServiceProvider).projectSnapshot;
    if (!_hasComposition(snapshot, compositionId)) {
      return;
    }
    await _engine.setActiveComposition(compositionId);
    await applyProjectSnapshot(await _currentSnapshot('setActiveComposition'));
  }

  Future<int?> createCompositionFromActive() async {
    final snapshot = _ref.read(engineServiceProvider).projectSnapshot;
    if (snapshot == null || snapshot.compositions.isEmpty) {
      return null;
    }
    final source = sourceCompositionForNewComposition(snapshot);
    return createComposition(transparentCompositionSettingsFrom(source));
  }

  Future<int?> createComposition(
    EngineProjectSettings settings, {
    String compositionName = '',
  }) async {
    final snapshot = _ref.read(engineServiceProvider).projectSnapshot;
    if (snapshot == null || snapshot.compositions.isEmpty) {
      return null;
    }
    var compositionId = await _engine.createComposition(
      width: settings.width,
      height: settings.height,
      durationFrames: settings.durationFrames,
    );
    await _engine.updateCompositionSettings(
      compositionId: compositionId,
      settings: settings,
    );
    final trimmedName = compositionName.trim();
    if (trimmedName.isNotEmpty) {
      await _engine.renameComposition(
        compositionId: compositionId,
        name: trimmedName,
      );
    }
    await _engine.setActiveComposition(compositionId);
    final nextSnapshot = await _currentSnapshot('createComposition');
    if (!_hasComposition(nextSnapshot, compositionId)) {
      compositionId = nextSnapshot.activeCompositionId;
    }
    await applyProjectSnapshot(nextSnapshot);
    return compositionId;
  }

  Future<void> updateCompositionSettings({
    required int compositionId,
    required EngineProjectSettings settings,
  }) async {
    final snapshot = _ref.read(engineServiceProvider).projectSnapshot;
    if (!_hasComposition(snapshot, compositionId)) {
      return;
    }
    await _engine.updateCompositionSettings(
      compositionId: compositionId,
      settings: settings,
    );
    final nextSnapshot = await _engine.getProjectSnapshot();
    if (nextSnapshot.activeCompositionId == compositionId) {
      await applyProjectSnapshot(nextSnapshot);
    }
  }

  Future<void> updateProjectSettings(EngineProjectSettings settings) async {
    await _engine.updateProjectSettings(settings);
    final snapshot = await _engine.getProjectSnapshot();
    await applyProjectSnapshot(snapshot);
  }

  Future<void> renameComposition({
    required int compositionId,
    required String name,
  }) async {
    final trimmed = name.trim();
    final snapshot = _ref.read(engineServiceProvider).projectSnapshot;
    if (trimmed.isEmpty || !_hasComposition(snapshot, compositionId)) {
      return;
    }
    final existing = snapshot!.compositions.firstWhere(
      (composition) => composition.id == compositionId,
    );
    if (existing.name == trimmed) {
      return;
    }

    await _engine.renameComposition(
      compositionId: compositionId,
      name: trimmed,
    );
    final nextSnapshot = await _currentSnapshot('renameComposition');
    if (nextSnapshot.activeCompositionId == compositionId) {
      await applyProjectSnapshot(nextSnapshot, refreshLayers: false);
    }
  }

  Future<void> setDefaultComposition(int compositionId) async {
    final snapshot = _ref.read(engineServiceProvider).projectSnapshot;
    if (!_hasComposition(snapshot, compositionId) ||
        snapshot!.defaultCompositionId == compositionId) {
      return;
    }
    await _engine.setDefaultComposition(compositionId);
  }

  Future<void> deleteComposition(int compositionId) async {
    final snapshot = _ref.read(engineServiceProvider).projectSnapshot;
    if (!_hasComposition(snapshot, compositionId) ||
        snapshot!.defaultCompositionId == compositionId) {
      return;
    }
    await _engine.deleteComposition(compositionId);
    await applyProjectSnapshot(await _currentSnapshot('deleteComposition'));
  }

  Future<void> applyProjectSnapshot(
    EngineProjectSnapshot snapshot, {
    bool refreshLayers = true,
  }) async {
    _ref
        .read(viewportPanelControllerProvider.notifier)
        .applyProjectSnapshot(snapshot);
    if (refreshLayers) {
      await _ref
          .read(timelinePanelControllerProvider.notifier)
          .refreshActiveCompositionLayers();
    }
  }

  Future<EngineProjectSnapshot> _currentSnapshot(String operation) async {
    final snapshot =
        _ref.read(engineServiceProvider).projectSnapshot ??
        await _engine.getProjectSnapshot();
    if (snapshot.compositions.isEmpty) {
      throw StateError('Engine $operation returned an empty project snapshot.');
    }
    return snapshot;
  }
}

EngineCompositionSnapshot sourceCompositionForNewComposition(
  EngineProjectSnapshot snapshot,
) {
  for (final composition in snapshot.compositions) {
    if (composition.id == snapshot.activeCompositionId) {
      return composition;
    }
  }
  for (final composition in snapshot.compositions) {
    if (composition.id == snapshot.defaultCompositionId) {
      return composition;
    }
  }
  return snapshot.compositions.first;
}

EngineProjectSettings compositionSettingsFromSnapshot(
  EngineCompositionSnapshot composition,
) {
  return EngineProjectSettings(
    width: composition.width,
    height: composition.height,
    fpsNumerator: composition.fpsNumerator,
    fpsDenominator: composition.fpsDenominator,
    durationFrames: composition.durationFrames,
    backgroundR: composition.backgroundR,
    backgroundG: composition.backgroundG,
    backgroundB: composition.backgroundB,
    backgroundA: composition.backgroundA,
  );
}

EngineProjectSettings transparentCompositionSettingsFrom(
  EngineCompositionSnapshot composition,
) {
  return EngineProjectSettings(
    width: composition.width,
    height: composition.height,
    fpsNumerator: composition.fpsNumerator,
    fpsDenominator: composition.fpsDenominator,
    durationFrames: composition.durationFrames,
    backgroundR: 0,
    backgroundG: 0,
    backgroundB: 0,
    backgroundA: 0,
  );
}

bool _hasComposition(EngineProjectSnapshot? snapshot, int compositionId) {
  return snapshot != null &&
      snapshot.compositions.any(
        (composition) => composition.id == compositionId,
      );
}
