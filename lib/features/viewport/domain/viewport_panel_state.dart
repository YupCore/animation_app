import 'package:animation_app/shared/engine/engine_viewport_sampling_mode.dart';
import 'package:animation_app/features/viewport/domain/viewport_transform_tool.dart';

class ViewportPanelState {
  final int activeCompositionId;
  final String activeCompositionTitle;
  final int compositionWidth;
  final int compositionHeight;
  final EngineViewportSamplingMode samplingMode;
  final ViewportTransformToolState transformTool;

  const ViewportPanelState({
    required this.activeCompositionId,
    required this.activeCompositionTitle,
    required this.compositionWidth,
    required this.compositionHeight,
    required this.samplingMode,
    required this.transformTool,
  });

  factory ViewportPanelState.initial() => const ViewportPanelState(
    activeCompositionId: 0,
    activeCompositionTitle: '',
    compositionWidth: 0,
    compositionHeight: 0,
    samplingMode: EngineViewportSamplingMode.pixelated,
    transformTool: ViewportTransformToolState.defaults,
  );

  ViewportPanelState copyWith({
    int? activeCompositionId,
    String? activeCompositionTitle,
    int? compositionWidth,
    int? compositionHeight,
    EngineViewportSamplingMode? samplingMode,
    ViewportTransformToolState? transformTool,
  }) {
    return ViewportPanelState(
      activeCompositionId: activeCompositionId ?? this.activeCompositionId,
      activeCompositionTitle:
          activeCompositionTitle ?? this.activeCompositionTitle,
      compositionWidth: compositionWidth ?? this.compositionWidth,
      compositionHeight: compositionHeight ?? this.compositionHeight,
      samplingMode: samplingMode ?? this.samplingMode,
      transformTool: transformTool ?? this.transformTool,
    );
  }
}
