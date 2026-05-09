enum RightPanelTab { properties, media, effects }

class MediaPanelState {
  final RightPanelTab activeTab;

  const MediaPanelState({required this.activeTab});

  factory MediaPanelState.initial() =>
      const MediaPanelState(activeTab: RightPanelTab.properties);

  MediaPanelState copyWith({RightPanelTab? activeTab}) {
    return MediaPanelState(activeTab: activeTab ?? this.activeTab);
  }
}
