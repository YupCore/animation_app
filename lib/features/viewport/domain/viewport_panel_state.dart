class ViewportPanelState {
  final int activeCompositionId;
  final String activeCompositionTitle;
  final int compositionWidth;
  final int compositionHeight;

  const ViewportPanelState({
    required this.activeCompositionId,
    required this.activeCompositionTitle,
    required this.compositionWidth,
    required this.compositionHeight,
  });

  factory ViewportPanelState.initial() => const ViewportPanelState(
    activeCompositionId: 0,
    activeCompositionTitle: '',
    compositionWidth: 0,
    compositionHeight: 0,
  );

  ViewportPanelState copyWith({
    int? activeCompositionId,
    String? activeCompositionTitle,
    int? compositionWidth,
    int? compositionHeight,
  }) {
    return ViewportPanelState(
      activeCompositionId: activeCompositionId ?? this.activeCompositionId,
      activeCompositionTitle:
          activeCompositionTitle ?? this.activeCompositionTitle,
      compositionWidth: compositionWidth ?? this.compositionWidth,
      compositionHeight: compositionHeight ?? this.compositionHeight,
    );
  }
}
