enum EditorDockPanelId { tools, viewport, timeline, properties }

class EditorDockState {
  const EditorDockState({
    required this.toolsVisible,
    required this.viewportVisible,
    required this.timelineVisible,
    required this.propertiesVisible,
  });

  const EditorDockState.initial()
    : toolsVisible = true,
      viewportVisible = true,
      timelineVisible = true,
      propertiesVisible = true;

  final bool toolsVisible;
  final bool viewportVisible;
  final bool timelineVisible;
  final bool propertiesVisible;

  bool visible(EditorDockPanelId panelId) {
    switch (panelId) {
      case EditorDockPanelId.tools:
        return toolsVisible;
      case EditorDockPanelId.viewport:
        return viewportVisible;
      case EditorDockPanelId.timeline:
        return timelineVisible;
      case EditorDockPanelId.properties:
        return propertiesVisible;
    }
  }

  EditorDockState copyWith({
    bool? toolsVisible,
    bool? viewportVisible,
    bool? timelineVisible,
    bool? propertiesVisible,
  }) {
    return EditorDockState(
      toolsVisible: toolsVisible ?? this.toolsVisible,
      viewportVisible: viewportVisible ?? this.viewportVisible,
      timelineVisible: timelineVisible ?? this.timelineVisible,
      propertiesVisible: propertiesVisible ?? this.propertiesVisible,
    );
  }
}
