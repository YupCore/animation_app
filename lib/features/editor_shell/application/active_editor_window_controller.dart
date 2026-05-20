import 'package:animation_app/features/editor_shell/domain/editor_dock_models.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

final activeEditorWindowControllerProvider =
    NotifierProvider<ActiveEditorWindowController, EditorDockPanelId?>(
      ActiveEditorWindowController.new,
    );

class ActiveEditorWindowController extends Notifier<EditorDockPanelId?> {
  @override
  EditorDockPanelId? build() => EditorDockPanelId.viewport;

  void activate(EditorDockPanelId panelId) {
    if (state == panelId) {
      return;
    }
    state = panelId;
  }
}
