class CompositionExportState {
  const CompositionExportState({
    this.open = false,
    this.compositionId = 0,
    this.requestId = 0,
  });

  final bool open;
  final int compositionId;
  final int requestId;

  CompositionExportState copyWith({
    bool? open,
    int? compositionId,
    int? requestId,
  }) {
    return CompositionExportState(
      open: open ?? this.open,
      compositionId: compositionId ?? this.compositionId,
      requestId: requestId ?? this.requestId,
    );
  }
}
