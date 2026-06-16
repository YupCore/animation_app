enum EditorDockPanelId { tools, viewport, timeline, properties, media }

class EditorDockState {
  const EditorDockState({
    required this.toolsVisible,
    required this.viewportVisible,
    required this.timelineVisible,
    required this.propertiesVisible,
    required this.mediaVisible,
    this.layoutRevision = 0,
  });

  const EditorDockState.initial()
    : toolsVisible = true,
      viewportVisible = true,
      timelineVisible = true,
      propertiesVisible = true,
      mediaVisible = true,
      layoutRevision = 0;

  final bool toolsVisible;
  final bool viewportVisible;
  final bool timelineVisible;
  final bool propertiesVisible;
  final bool mediaVisible;
  final int layoutRevision;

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
      case EditorDockPanelId.media:
        return mediaVisible;
    }
  }

  EditorDockState copyWith({
    bool? toolsVisible,
    bool? viewportVisible,
    bool? timelineVisible,
    bool? propertiesVisible,
    bool? mediaVisible,
    int? layoutRevision,
  }) {
    return EditorDockState(
      toolsVisible: toolsVisible ?? this.toolsVisible,
      viewportVisible: viewportVisible ?? this.viewportVisible,
      timelineVisible: timelineVisible ?? this.timelineVisible,
      propertiesVisible: propertiesVisible ?? this.propertiesVisible,
      mediaVisible: mediaVisible ?? this.mediaVisible,
      layoutRevision: layoutRevision ?? this.layoutRevision,
    );
  }
}
