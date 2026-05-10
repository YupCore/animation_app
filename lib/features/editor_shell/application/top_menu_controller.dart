import 'package:animation_app/features/editor_shell/application/editor_dock_controller.dart';
import 'package:animation_app/features/editor_shell/domain/editor_dock_models.dart';
import 'package:animation_app/features/editor_shell/domain/top_menu_models.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';

part 'top_menu_controller.g.dart';

@Riverpod(keepAlive: true)
TopMenuController topMenuController(Ref ref) => TopMenuController(ref);

class TopMenuController {
  TopMenuController(this._ref);

  final Ref _ref;

  Future<void> run(TopMenuActionId action) async {
    switch (action) {
      case TopMenuActionId.openProject:
        await _ref.read(engineServiceProvider.notifier).loadWithDialog();
      case TopMenuActionId.saveProject:
        await _ref.read(engineServiceProvider.notifier).saveWithDialog();
      case TopMenuActionId.saveProjectAs:
        await _ref.read(engineServiceProvider.notifier).saveAsWithDialog();
      case TopMenuActionId.toggleToolsPanel:
        _ref
            .read(editorDockControllerProvider.notifier)
            .togglePanel(EditorDockPanelId.tools);
      case TopMenuActionId.toggleViewportPanel:
        _ref
            .read(editorDockControllerProvider.notifier)
            .togglePanel(EditorDockPanelId.viewport);
      case TopMenuActionId.toggleTimelinePanel:
        _ref
            .read(editorDockControllerProvider.notifier)
            .togglePanel(EditorDockPanelId.timeline);
      case TopMenuActionId.togglePropertiesPanel:
        _ref
            .read(editorDockControllerProvider.notifier)
            .togglePanel(EditorDockPanelId.properties);
      case TopMenuActionId.toggleMediaPanel:
        _ref
            .read(editorDockControllerProvider.notifier)
            .togglePanel(EditorDockPanelId.media);
      case TopMenuActionId.toggleEffectsPanel:
        _ref
            .read(editorDockControllerProvider.notifier)
            .togglePanel(EditorDockPanelId.effects);
      case TopMenuActionId.resetLayout:
        _ref.read(editorDockControllerProvider.notifier).resetLayout();
      default:
        break;
    }
  }
}
