import 'package:animation_app/shared/engine/engine_viewport_sampling_mode.dart';

class ViewportPanelState {
  final int activeCompositionId;
  final String activeCompositionTitle;
  final int compositionWidth;
  final int compositionHeight;
  final EngineViewportSamplingMode samplingMode;

  const ViewportPanelState({
    required this.activeCompositionId,
    required this.activeCompositionTitle,
    required this.compositionWidth,
    required this.compositionHeight,
    required this.samplingMode,
  });

  factory ViewportPanelState.initial() => const ViewportPanelState(
    activeCompositionId: 0,
    activeCompositionTitle: '',
    compositionWidth: 0,
    compositionHeight: 0,
    samplingMode: EngineViewportSamplingMode.pixelated,
  );

  ViewportPanelState copyWith({
    int? activeCompositionId,
    String? activeCompositionTitle,
    int? compositionWidth,
    int? compositionHeight,
    EngineViewportSamplingMode? samplingMode,
  }) {
    return ViewportPanelState(
      activeCompositionId: activeCompositionId ?? this.activeCompositionId,
      activeCompositionTitle:
          activeCompositionTitle ?? this.activeCompositionTitle,
      compositionWidth: compositionWidth ?? this.compositionWidth,
      compositionHeight: compositionHeight ?? this.compositionHeight,
      samplingMode: samplingMode ?? this.samplingMode,
    );
  }
}
