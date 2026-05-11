import 'package:file_picker/file_picker.dart';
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
        await _loadWithDialog();
      case TopMenuActionId.saveProject:
        await _saveWithDialog();
      case TopMenuActionId.saveProjectAs:
        await _saveAsWithDialog();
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

  Future<void> _saveWithDialog() async {
    final engineState = _ref.read(engineServiceProvider);
    if (!engineState.initialized) {
      return;
    }
    final existing = engineState.currentFilePath;
    if (existing != null) {
      await _ref.read(engineServiceProvider.notifier).save(existing);
      return;
    }
    await _saveAsWithDialog();
  }

  Future<void> _saveAsWithDialog() async {
    if (!_ref.read(engineServiceProvider).initialized) {
      return;
    }
    final path = await FilePicker.platform.saveFile(
      dialogTitle: 'Save Project',
      fileName: 'untitled.animproj',
      type: FileType.custom,
      allowedExtensions: ['animproj'],
    );
    if (path == null) {
      return;
    }
    await _ref.read(engineServiceProvider.notifier).save(path);
  }

  Future<void> _loadWithDialog() async {
    if (!_ref.read(engineServiceProvider).initialized) {
      return;
    }
    final result = await FilePicker.platform.pickFiles(
      dialogTitle: 'Open Project',
      type: FileType.custom,
      allowedExtensions: ['animproj'],
      allowMultiple: false,
    );
    final path = result?.files.singleOrNull?.path;
    if (path == null) {
      return;
    }
    await _ref.read(engineServiceProvider.notifier).load(path);
  }
}
