import 'package:animation_app/features/editor_shell/domain/editor_dock_models.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';

part 'editor_dock_controller.g.dart';

@Riverpod(keepAlive: true)
class EditorDockController extends _$EditorDockController {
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
      case EditorDockPanelId.media:
        state = state.copyWith(mediaVisible: visible);
      case EditorDockPanelId.effects:
        state = state.copyWith(effectsVisible: visible);
      case EditorDockPanelId.layerProperties:
        state = state.copyWith(layerPropertiesVisible: visible);
    }
  }

  void resetLayout() {
    state = EditorDockState(
      toolsVisible: true,
      viewportVisible: true,
      timelineVisible: true,
      propertiesVisible: true,
      mediaVisible: true,
      effectsVisible: true,
      layerPropertiesVisible: true,
      layoutRevision: state.layoutRevision + 1,
    );
  }
}
