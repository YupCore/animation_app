import 'dart:async';
import 'dart:typed_data';

import 'package:animation_app/features/editor_shell/application/editor_history_controller.dart';
import 'package:animation_app/features/editor_shell/application/native_undo_token_history.dart';
import 'package:animation_app/features/editor_shell/domain/editor_history_models.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/shared/engine/engine_defaults.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/engine/engine_composition_settings.dart';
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
    EngineCompositionSettings settings, {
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
    _ref.read(editorHistoryControllerProvider.notifier).clear();
  }

  Future<void> loadProject(String path) async {
    await _engine.load(path);
    final snapshot = await _currentSnapshot('load');
    await applyProjectSnapshot(snapshot);
    _ref.read(editorHistoryControllerProvider.notifier).clear();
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
    final defaults = _ref.read(engineServiceProvider).engineDefaults;
    return createComposition(
      transparentCompositionSettingsFrom(source, defaults: defaults),
    );
  }

  Future<int?> createComposition(
    EngineCompositionSettings settings, {
    String compositionName = '',
  }) async {
    final snapshot = _ref.read(engineServiceProvider).projectSnapshot;
    if (snapshot == null || snapshot.compositions.isEmpty) {
      return null;
    }
    var compositionId = await _engine.createComposition(settings);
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
    Uint8List? redoSnapshot;
    _ref
        .read(editorHistoryControllerProvider.notifier)
        .recordApplied(
          CallbackHistoryCommand(
            label: 'Create Composition',
            undo: (ref) async {
              releaseNativeUndoTokenBestEffort(
                ref.read(engineServiceProvider.notifier),
                redoSnapshot,
              );
              redoSnapshot = await ref
                  .read(engineServiceProvider.notifier)
                  .deleteCompositionForUndo(compositionId);
              final snapshot = await ref
                  .read(engineServiceProvider.notifier)
                  .getProjectSnapshot();
              await ref
                  .read(editorProjectSessionControllerProvider)
                  .applyProjectSnapshot(snapshot);
            },
            redo: (ref) async {
              final snapshot = redoSnapshot;
              if (snapshot == null) {
                throw StateError(
                  'Create composition redo snapshot is missing.',
                );
              }
              await ref
                  .read(engineServiceProvider.notifier)
                  .restoreCompositionFromUndoSnapshot(snapshot);
              final nextSnapshot = await ref
                  .read(engineServiceProvider.notifier)
                  .getProjectSnapshot();
              await ref
                  .read(editorProjectSessionControllerProvider)
                  .applyProjectSnapshot(nextSnapshot);
            },
            dispose: (ref) => releaseNativeUndoTokenBestEffort(
              ref.read(engineServiceProvider.notifier),
              redoSnapshot,
            ),
          ),
        );
    return compositionId;
  }

  Future<void> updateCompositionSettings({
    required int compositionId,
    required EngineCompositionSettings settings,
  }) async {
    final snapshot = _ref.read(engineServiceProvider).projectSnapshot;
    if (!_hasComposition(snapshot, compositionId)) {
      return;
    }
    final existing = snapshot!.compositions.firstWhere(
      (composition) => composition.id == compositionId,
    );
    final before = compositionSettingsFromSnapshot(existing);
    final after = settings;
    await _ref
        .read(editorHistoryControllerProvider.notifier)
        .perform(
          ValueChangeHistoryCommand<EngineCompositionSettings>(
            label: 'Composition Settings',
            before: before,
            after: after,
            apply: (ref, value) => ref
                .read(editorProjectSessionControllerProvider)
                .applyCompositionSettings(
                  compositionId: compositionId,
                  settings: value,
                ),
          ),
        );
  }

  Future<void> applyCompositionSettings({
    required int compositionId,
    required EngineCompositionSettings settings,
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

  Future<void> updateDefaultCompositionSettings(
    EngineCompositionSettings settings,
  ) async {
    final snapshot = _ref.read(engineServiceProvider).projectSnapshot;
    if (snapshot == null || snapshot.compositions.isEmpty) {
      return;
    }
    await updateCompositionSettings(
      compositionId: snapshot.defaultCompositionId,
      settings: settings,
    );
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
    await _ref
        .read(editorHistoryControllerProvider.notifier)
        .perform(
          ValueChangeHistoryCommand<String>(
            label: 'Rename Composition',
            before: existing.name,
            after: trimmed,
            apply: (ref, value) => ref
                .read(editorProjectSessionControllerProvider)
                .applyCompositionName(
                  compositionId: compositionId,
                  name: value,
                ),
          ),
        );
  }

  Future<void> applyCompositionName({
    required int compositionId,
    required String name,
  }) async {
    final trimmed = name.trim();
    final snapshot = _ref.read(engineServiceProvider).projectSnapshot;
    if (trimmed.isEmpty || !_hasComposition(snapshot, compositionId)) {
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
    await _ref
        .read(editorHistoryControllerProvider.notifier)
        .perform(
          ValueChangeHistoryCommand<int>(
            label: 'Set Default Composition',
            before: snapshot.defaultCompositionId,
            after: compositionId,
            apply: (ref, value) => ref
                .read(editorProjectSessionControllerProvider)
                .applyDefaultComposition(value),
          ),
        );
  }

  Future<void> applyDefaultComposition(int compositionId) async {
    final snapshot = _ref.read(engineServiceProvider).projectSnapshot;
    if (!_hasComposition(snapshot, compositionId)) {
      return;
    }
    await _engine.setDefaultComposition(compositionId);
    await applyProjectSnapshot(
      await _currentSnapshot('setDefaultComposition'),
      refreshLayers: false,
    );
  }

  Future<void> deleteComposition(int compositionId) async {
    final snapshot = _ref.read(engineServiceProvider).projectSnapshot;
    if (!_hasComposition(snapshot, compositionId) ||
        snapshot!.defaultCompositionId == compositionId) {
      return;
    }
    Uint8List undoSnapshot = await _engine.deleteCompositionForUndo(
      compositionId,
    );
    await applyProjectSnapshot(await _currentSnapshot('deleteComposition'));
    _ref
        .read(editorHistoryControllerProvider.notifier)
        .recordApplied(
          CallbackHistoryCommand(
            label: 'Delete Composition',
            undo: (ref) async {
              await ref
                  .read(engineServiceProvider.notifier)
                  .restoreCompositionFromUndoSnapshot(undoSnapshot);
              final nextSnapshot = await ref
                  .read(engineServiceProvider.notifier)
                  .getProjectSnapshot();
              await ref
                  .read(editorProjectSessionControllerProvider)
                  .applyProjectSnapshot(nextSnapshot);
            },
            redo: (ref) async {
              releaseNativeUndoTokenBestEffort(
                ref.read(engineServiceProvider.notifier),
                undoSnapshot,
              );
              undoSnapshot = await ref
                  .read(engineServiceProvider.notifier)
                  .deleteCompositionForUndo(compositionId);
              final nextSnapshot = await ref
                  .read(engineServiceProvider.notifier)
                  .getProjectSnapshot();
              await ref
                  .read(editorProjectSessionControllerProvider)
                  .applyProjectSnapshot(nextSnapshot);
            },
            dispose: (ref) => releaseNativeUndoTokenBestEffort(
              ref.read(engineServiceProvider.notifier),
              undoSnapshot,
            ),
          ),
        );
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

EngineCompositionSettings compositionSettingsFromSnapshot(
  EngineCompositionSnapshot composition,
) {
  return EngineCompositionSettings(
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

EngineCompositionSettings transparentCompositionSettingsFrom(
  EngineCompositionSnapshot composition, {
  EngineDefaults? defaults,
}) {
  final background = defaults?.newCompositionBackgroundRgba;
  return EngineCompositionSettings(
    width: composition.width,
    height: composition.height,
    fpsNumerator: composition.fpsNumerator,
    fpsDenominator: composition.fpsDenominator,
    durationFrames: composition.durationFrames,
    backgroundR: background?[0] ?? 0,
    backgroundG: background?[1] ?? 0,
    backgroundB: background?[2] ?? 0,
    backgroundA: background?[3] ?? 0,
  );
}

bool _hasComposition(EngineProjectSnapshot? snapshot, int compositionId) {
  return snapshot != null &&
      snapshot.compositions.any(
        (composition) => composition.id == compositionId,
      );
}
