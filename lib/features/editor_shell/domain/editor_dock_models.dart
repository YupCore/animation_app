enum EditorDockPanelId {
  tools,
  viewport,
  timeline,
  properties,
  media,
  effects,
  layerProperties,
}

class EditorDockState {
  const EditorDockState({
    required this.toolsVisible,
    required this.viewportVisible,
    required this.timelineVisible,
    required this.propertiesVisible,
    required this.mediaVisible,
    required this.effectsVisible,
    required this.layerPropertiesVisible,
    this.layoutRevision = 0,
  });

  const EditorDockState.initial()
    : toolsVisible = true,
      viewportVisible = true,
      timelineVisible = true,
      propertiesVisible = true,
      mediaVisible = true,
      effectsVisible = true,
      layerPropertiesVisible = true,
      layoutRevision = 0;

  final bool toolsVisible;
  final bool viewportVisible;
  final bool timelineVisible;
  final bool propertiesVisible;
  final bool mediaVisible;
  final bool effectsVisible;
  final bool layerPropertiesVisible;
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
      case EditorDockPanelId.effects:
        return effectsVisible;
      case EditorDockPanelId.layerProperties:
        return layerPropertiesVisible;
    }
  }

  EditorDockState copyWith({
    bool? toolsVisible,
    bool? viewportVisible,
    bool? timelineVisible,
    bool? propertiesVisible,
    bool? mediaVisible,
    bool? effectsVisible,
    bool? layerPropertiesVisible,
    int? layoutRevision,
  }) {
    return EditorDockState(
      toolsVisible: toolsVisible ?? this.toolsVisible,
      viewportVisible: viewportVisible ?? this.viewportVisible,
      timelineVisible: timelineVisible ?? this.timelineVisible,
      propertiesVisible: propertiesVisible ?? this.propertiesVisible,
      mediaVisible: mediaVisible ?? this.mediaVisible,
      effectsVisible: effectsVisible ?? this.effectsVisible,
      layerPropertiesVisible:
          layerPropertiesVisible ?? this.layerPropertiesVisible,
      layoutRevision: layoutRevision ?? this.layoutRevision,
    );
  }
}
