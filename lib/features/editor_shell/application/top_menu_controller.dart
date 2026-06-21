import 'package:animation_app/features/editor_shell/application/editor_dock_controller.dart';
import 'package:animation_app/features/editor_shell/application/editor_history_controller.dart';
import 'package:animation_app/features/editor_shell/application/editor_preferences_controller.dart';
import 'package:animation_app/features/editor_shell/application/hardware_capability_controller.dart';
import 'package:animation_app/features/editor_shell/application/project_file_dialog_client.dart';
import 'package:animation_app/features/editor_shell/application/project_startup_controller.dart';
import 'package:animation_app/features/editor_shell/domain/editor_dock_models.dart';
import 'package:animation_app/features/editor_shell/domain/top_menu_models.dart';
import 'package:animation_app/features/right_panel/application/media_panel_controller.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';

part 'top_menu_controller.g.dart';

final topMenuGroupsProvider = Provider<List<TopMenuGroup>>((ref) {
  final engineInitialized = ref.watch(
    engineServiceProvider.select((state) => state.initialized),
  );
  final projectReady = ref.watch(
    engineServiceProvider.select((state) => state.projectReady),
  );
  final hasActiveComposition = ref.watch(
    engineServiceProvider.select(
      (state) => (state.projectSnapshot?.activeCompositionId ?? 0) > 0,
    ),
  );
  final history = ref.watch(editorHistoryControllerProvider);
  final hardwareProbeBusy = ref.watch(
    hardwareCapabilityControllerProvider.select((state) => state.busy),
  );
  return buildTopMenuGroups(
    engineInitialized: engineInitialized,
    projectReady: projectReady,
    hasActiveComposition: hasActiveComposition,
    canUndo: history.canUndo,
    canRedo: history.canRedo,
    hardwareProbeBusy: hardwareProbeBusy,
  );
});

@Riverpod(keepAlive: true)
TopMenuController topMenuController(Ref ref) => TopMenuController(ref);

class TopMenuController {
  TopMenuController(this._ref);

  final Ref _ref;

  bool isActionEnabled(TopMenuActionId action) {
    final engineState = _ref.read(engineServiceProvider);
    final hardwareProbeBusy = _ref
        .read(hardwareCapabilityControllerProvider)
        .busy;
    return isTopMenuActionEnabled(
      action,
      engineInitialized: engineState.initialized,
      projectReady: engineState.projectReady,
      hasActiveComposition:
          (engineState.projectSnapshot?.activeCompositionId ?? 0) > 0,
      canUndo: _ref.read(editorHistoryControllerProvider).canUndo,
      canRedo: _ref.read(editorHistoryControllerProvider).canRedo,
      hardwareProbeBusy: hardwareProbeBusy,
    );
  }

  Future<void> run(
    TopMenuActionId action, {
    Future<MediaImportPlacement?> Function(EngineMediaImportProbe probe)?
    chooseMediaImportPlacement,
  }) async {
    if (!isActionEnabled(action)) {
      return;
    }

    switch (action) {
      case TopMenuActionId.undo:
        await _ref.read(editorHistoryControllerProvider.notifier).undo();
      case TopMenuActionId.redo:
        await _ref.read(editorHistoryControllerProvider.notifier).redo();
      case TopMenuActionId.recheckHardwareCapabilities:
        await _ref
            .read(hardwareCapabilityControllerProvider.notifier)
            .recheckHardwareCapabilities();
      case TopMenuActionId.newProject:
        _ref.read(projectStartupControllerProvider.notifier).openCreateWindow();
      case TopMenuActionId.openProject:
        await _loadWithDialog();
      case TopMenuActionId.saveProject:
        await _saveWithDialog();
      case TopMenuActionId.saveProjectAs:
        await _saveAsWithDialog();
      case TopMenuActionId.importMediaFile:
        await _ref
            .read(mediaImportControllerProvider.notifier)
            .importMediaFileWithProbe(
              choosePlacement:
                  chooseMediaImportPlacement ?? _defaultMediaImportPlacement,
            );
      case TopMenuActionId.importMediaFolder:
        await _ref
            .read(mediaImportControllerProvider.notifier)
            .importMediaFolderWithProbe(
              choosePlacement:
                  chooseMediaImportPlacement ?? _defaultMediaImportPlacement,
            );
      case TopMenuActionId.importMediaSequence:
        await _ref
            .read(mediaImportControllerProvider.notifier)
            .importMediaSequenceFiles();
      case TopMenuActionId.preferences:
        _ref
            .read(editorPreferencesControllerProvider.notifier)
            .openPreferencesWindow();
      case TopMenuActionId.compositionSettings:
        _ref
            .read(projectStartupControllerProvider.notifier)
            .openSettingsWindow();
      case TopMenuActionId.newComposition:
        _ref
            .read(projectStartupControllerProvider.notifier)
            .openCreateCompositionWindow();
      case TopMenuActionId.newLayer:
        await _ref
            .read(timelinePanelControllerProvider.notifier)
            .createRasterLayerAndEditName();
      case TopMenuActionId.newAdjustmentLayer:
        await _ref
            .read(timelinePanelControllerProvider.notifier)
            .createAdjustmentLayerAndEditName();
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
    }
  }

  Future<MediaImportPlacement> _defaultMediaImportPlacement(
    EngineMediaImportProbe probe,
  ) async {
    return MediaImportPlacement.mediaLayer;
  }

  Future<void> _saveWithDialog() async {
    final engineState = _ref.read(engineServiceProvider);
    if (!engineState.initialized) {
      return;
    }
    final existing = engineState.currentFilePath;
    if (existing != null) {
      await _ref.read(engineServiceProvider.notifier).save(existing);
      await _ref
          .read(projectStartupControllerProvider.notifier)
          .recordProjectPath(existing);
      return;
    }
    await _saveAsWithDialog();
  }

  Future<void> _saveAsWithDialog() async {
    final path = await _ref
        .read(projectFileDialogClientProvider)
        .pickSaveProjectPath();
    if (path == null) {
      return;
    }
    await _ref.read(engineServiceProvider.notifier).save(path);
    await _ref
        .read(projectStartupControllerProvider.notifier)
        .recordProjectPath(path);
  }

  Future<void> _loadWithDialog() async {
    await _ref
        .read(projectStartupControllerProvider.notifier)
        .openProjectWithDialog();
  }
}
