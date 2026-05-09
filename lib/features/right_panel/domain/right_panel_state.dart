enum RightPanelTab { properties, media, effects }

class RightPanelState {
  final RightPanelTab activeTab;

  const RightPanelState({required this.activeTab});

  factory RightPanelState.initial() =>
      const RightPanelState(activeTab: RightPanelTab.properties);

  RightPanelState copyWith({RightPanelTab? activeTab}) {
    return RightPanelState(activeTab: activeTab ?? this.activeTab);
  }
}
