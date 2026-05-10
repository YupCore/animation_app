import 'package:animation_app/features/editor_shell/domain/editor_dock_models.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

class EditorDockController extends Notifier<EditorDockState> {
  @override
  EditorDockState build() => const EditorDockState.initial();

  void togglePanel(EditorDockPanelId panelId) {
    setPanelVisible(panelId, !state.visible(panelId));
  }

  void setPanelVisible(EditorDockPanelId panelId, bool visible) {
    switch (panelId) {
      case EditorDockPanelId.tools:
        state = state.copyWith(toolsVisible: visible);
      case EditorDockPanelId.viewport:
        state = state.copyWith(viewportVisible: visible);
      case EditorDockPanelId.timeline:
        state = state.copyWith(timelineVisible: visible);
      case EditorDockPanelId.properties:
        state = state.copyWith(propertiesVisible: visible);
    }
  }

  void resetLayout() {
    state = const EditorDockState.initial();
  }
}

final editorDockControllerProvider =
    NotifierProvider<EditorDockController, EditorDockState>(
      EditorDockController.new,
    );
