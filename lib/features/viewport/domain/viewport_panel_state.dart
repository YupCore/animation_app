enum ViewportTabId { composition1 }

class ViewportPanelState {
  final ViewportTabId activeTab;

  const ViewportPanelState({required this.activeTab});

  factory ViewportPanelState.initial() =>
      const ViewportPanelState(activeTab: ViewportTabId.composition1);

  ViewportPanelState copyWith({ViewportTabId? activeTab}) {
    return ViewportPanelState(activeTab: activeTab ?? this.activeTab);
  }
}

