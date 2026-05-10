class ViewportComposition {
  const ViewportComposition({required this.id, required this.title});

  final String id;
  final String title;
}

class ViewportPanelState {
  final List<ViewportComposition> compositions;
  final String activeCompositionId;

  const ViewportPanelState({
    required this.compositions,
    required this.activeCompositionId,
  });

  factory ViewportPanelState.initial() => const ViewportPanelState(
    compositions: [ViewportComposition(id: 'comp-1', title: 'Composition 1')],
    activeCompositionId: 'comp-1',
  );

  ViewportComposition get activeComposition => compositions.firstWhere(
    (composition) => composition.id == activeCompositionId,
  );

  ViewportPanelState copyWith({
    List<ViewportComposition>? compositions,
    String? activeCompositionId,
  }) {
    return ViewportPanelState(
      compositions: compositions ?? this.compositions,
      activeCompositionId: activeCompositionId ?? this.activeCompositionId,
    );
  }
}
