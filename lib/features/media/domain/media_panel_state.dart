enum MediaPanelTab { media, effects }

class MediaPanelState {
  final MediaPanelTab activeTab;

  const MediaPanelState({required this.activeTab});

  factory MediaPanelState.initial() =>
      const MediaPanelState(activeTab: MediaPanelTab.media);

  MediaPanelState copyWith({MediaPanelTab? activeTab}) {
    return MediaPanelState(activeTab: activeTab ?? this.activeTab);
  }
}

