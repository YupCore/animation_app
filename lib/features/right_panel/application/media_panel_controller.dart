import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/engine/engine_project_settings.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';

part 'media_panel_controller.g.dart';

@Riverpod(keepAlive: true)
MediaPanelController mediaPanelController(Ref ref) => MediaPanelController(ref);

class MediaPanelController {
  const MediaPanelController(this._ref);

  final Ref _ref;

  Future<void> openComposition(int compositionId) async {
    final snapshot = _ref.read(engineServiceProvider).projectSnapshot;
    if (!_canUseComposition(snapshot, compositionId)) {
      return;
    }
    await _ref
        .read(engineServiceProvider.notifier)
        .setActiveComposition(compositionId);
    final nextSnapshot =
        _ref.read(engineServiceProvider).projectSnapshot ??
        await _ref.read(engineServiceProvider.notifier).getProjectSnapshot();
    _ref
        .read(viewportPanelControllerProvider.notifier)
        .applyProjectSnapshot(nextSnapshot);
    await _ref
        .read(timelinePanelControllerProvider.notifier)
        .refreshActiveCompositionLayers();
  }

  Future<int?> createComposition() async {
    final snapshot = _ref.read(engineServiceProvider).projectSnapshot;
    if (snapshot == null || snapshot.compositions.isEmpty) {
      return null;
    }
    final source = _sourceCompositionForNewComposition(snapshot);
    final settings = compositionSettingsFromSnapshot(source);
    final engine = _ref.read(engineServiceProvider.notifier);
    final compositionId = await engine.createComposition(
      width: settings.width,
      height: settings.height,
      durationFrames: settings.durationFrames,
    );
    await engine.updateCompositionSettings(
      compositionId: compositionId,
      settings: settings,
    );
    await engine.getProjectSnapshot();
    return compositionId;
  }

  Future<void> updateCompositionSettings({
    required int compositionId,
    required EngineProjectSettings settings,
  }) async {
    final snapshot = _ref.read(engineServiceProvider).projectSnapshot;
    if (!_canUseComposition(snapshot, compositionId)) {
      return;
    }
    final engine = _ref.read(engineServiceProvider.notifier);
    await engine.updateCompositionSettings(
      compositionId: compositionId,
      settings: settings,
    );
    final nextSnapshot = await engine.getProjectSnapshot();
    if (nextSnapshot.activeCompositionId == compositionId) {
      _ref
          .read(viewportPanelControllerProvider.notifier)
          .applyProjectSnapshot(nextSnapshot);
    }
  }

  Future<void> renameComposition({
    required int compositionId,
    required String name,
  }) async {
    final trimmed = name.trim();
    final snapshot = _ref.read(engineServiceProvider).projectSnapshot;
    if (trimmed.isEmpty || !_canUseComposition(snapshot, compositionId)) {
      return;
    }
    final existing = snapshot!.compositions.firstWhere(
      (composition) => composition.id == compositionId,
    );
    if (existing.name == trimmed) {
      return;
    }

    await _ref
        .read(engineServiceProvider.notifier)
        .renameComposition(compositionId: compositionId, name: trimmed);
    final nextSnapshot =
        _ref.read(engineServiceProvider).projectSnapshot ??
        await _ref.read(engineServiceProvider.notifier).getProjectSnapshot();
    if (nextSnapshot.activeCompositionId == compositionId) {
      _ref
          .read(viewportPanelControllerProvider.notifier)
          .applyProjectSnapshot(nextSnapshot);
    }
  }

  Future<void> setDefaultComposition(int compositionId) async {
    final snapshot = _ref.read(engineServiceProvider).projectSnapshot;
    if (!_canUseComposition(snapshot, compositionId) ||
        snapshot!.defaultCompositionId == compositionId) {
      return;
    }
    await _ref
        .read(engineServiceProvider.notifier)
        .setDefaultComposition(compositionId);
  }
}

EngineCompositionSnapshot _sourceCompositionForNewComposition(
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

bool _canUseComposition(EngineProjectSnapshot? snapshot, int compositionId) {
  return snapshot != null &&
      snapshot.compositions.any(
        (composition) => composition.id == compositionId,
      );
}
