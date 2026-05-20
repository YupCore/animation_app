import 'package:animation_app/features/editor_shell/application/editor_project_session_controller.dart';
import 'package:animation_app/features/editor_shell/application/project_startup_controller.dart';
import 'package:animation_app/shared/engine/engine_composition_settings.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';

part 'media_panel_controller.g.dart';

@Riverpod(keepAlive: true)
MediaPanelController mediaPanelController(Ref ref) => MediaPanelController(ref);

class MediaPanelController {
  const MediaPanelController(this._ref);

  final Ref _ref;

  Future<void> openComposition(int compositionId) async {
    await _ref
        .read(editorProjectSessionControllerProvider)
        .openComposition(compositionId);
  }

  void createComposition() {
    _ref
        .read(projectStartupControllerProvider.notifier)
        .openCreateCompositionWindow();
  }

  Future<void> updateCompositionSettings({
    required int compositionId,
    required EngineCompositionSettings settings,
  }) async {
    await _ref
        .read(editorProjectSessionControllerProvider)
        .updateCompositionSettings(
          compositionId: compositionId,
          settings: settings,
        );
  }

  Future<void> renameComposition({
    required int compositionId,
    required String name,
  }) async {
    await _ref
        .read(editorProjectSessionControllerProvider)
        .renameComposition(compositionId: compositionId, name: name);
  }

  Future<void> setDefaultComposition(int compositionId) async {
    await _ref
        .read(editorProjectSessionControllerProvider)
        .setDefaultComposition(compositionId);
  }

  Future<void> deleteComposition(int compositionId) async {
    await _ref
        .read(editorProjectSessionControllerProvider)
        .deleteComposition(compositionId);
  }
}
