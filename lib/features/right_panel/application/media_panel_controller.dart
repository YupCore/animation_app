import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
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
    final nextSnapshot = await _ref
        .read(engineServiceProvider.notifier)
        .getProjectSnapshot();
    _ref
        .read(viewportPanelControllerProvider.notifier)
        .applyProjectSnapshot(nextSnapshot);
    await _ref
        .read(timelinePanelControllerProvider.notifier)
        .refreshActiveCompositionLayers();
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

bool _canUseComposition(EngineProjectSnapshot? snapshot, int compositionId) {
  return snapshot != null &&
      snapshot.compositions.any(
        (composition) => composition.id == compositionId,
      );
}
