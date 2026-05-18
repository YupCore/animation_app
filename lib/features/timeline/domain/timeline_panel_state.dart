import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';

class TimelinePanelState {
  final int? activeCompositionId;
  final int activeLayerId;
  final int activeFrame;
  final List<EngineLayerSnapshot> layers;
  final int inlineRenameLayerId;
  final int inlineRenameRequestId;
  final bool loading;
  final String? errorMessage;

  const TimelinePanelState({
    required this.activeCompositionId,
    required this.activeLayerId,
    required this.activeFrame,
    required this.layers,
    required this.inlineRenameLayerId,
    required this.inlineRenameRequestId,
    required this.loading,
    required this.errorMessage,
  });

  factory TimelinePanelState.initial() => const TimelinePanelState(
    activeCompositionId: null,
    activeLayerId: 0,
    activeFrame: 0,
    layers: [],
    inlineRenameLayerId: 0,
    inlineRenameRequestId: 0,
    loading: false,
    errorMessage: null,
  );

  TimelinePanelState copyWith({
    int? Function()? activeCompositionId,
    int? activeLayerId,
    int? activeFrame,
    List<EngineLayerSnapshot>? layers,
    int? inlineRenameLayerId,
    int? inlineRenameRequestId,
    bool? loading,
    String? Function()? errorMessage,
  }) {
    return TimelinePanelState(
      activeCompositionId: activeCompositionId != null
          ? activeCompositionId()
          : this.activeCompositionId,
      activeLayerId: activeLayerId ?? this.activeLayerId,
      activeFrame: activeFrame ?? this.activeFrame,
      layers: layers ?? this.layers,
      inlineRenameLayerId: inlineRenameLayerId ?? this.inlineRenameLayerId,
      inlineRenameRequestId:
          inlineRenameRequestId ?? this.inlineRenameRequestId,
      loading: loading ?? this.loading,
      errorMessage: errorMessage != null ? errorMessage() : this.errorMessage,
    );
  }
}
