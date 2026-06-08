import 'package:animation_app/shared/engine/engine_viewport_sampling_mode.dart';
import 'package:animation_app/features/viewport/domain/viewport_transform_tool.dart';

class ViewportCursorTransformPreview {
  const ViewportCursorTransformPreview({
    required this.layerId,
    required this.target,
  });

  final int layerId;
  final ViewportTransformTarget target;

  @override
  bool operator ==(Object other) {
    return other is ViewportCursorTransformPreview &&
        other.layerId == layerId &&
        other.target == target;
  }

  @override
  int get hashCode => Object.hash(layerId, target);
}

class ViewportPanelState {
  final int activeCompositionId;
  final String activeCompositionTitle;
  final int compositionWidth;
  final int compositionHeight;
  final EngineViewportSamplingMode samplingMode;
  final ViewportTransformToolState transformTool;
  final bool cursorTransformActive;
  final ViewportCursorTransformPreview? cursorHoverPreview;

  const ViewportPanelState({
    required this.activeCompositionId,
    required this.activeCompositionTitle,
    required this.compositionWidth,
    required this.compositionHeight,
    required this.samplingMode,
    required this.transformTool,
    required this.cursorTransformActive,
    required this.cursorHoverPreview,
  });

  factory ViewportPanelState.initial() => const ViewportPanelState(
    activeCompositionId: 0,
    activeCompositionTitle: '',
    compositionWidth: 0,
    compositionHeight: 0,
    samplingMode: EngineViewportSamplingMode.pixelated,
    transformTool: ViewportTransformToolState.defaults,
    cursorTransformActive: false,
    cursorHoverPreview: null,
  );

  ViewportPanelState copyWith({
    int? activeCompositionId,
    String? activeCompositionTitle,
    int? compositionWidth,
    int? compositionHeight,
    EngineViewportSamplingMode? samplingMode,
    ViewportTransformToolState? transformTool,
    bool? cursorTransformActive,
    ViewportCursorTransformPreview? cursorHoverPreview,
    bool clearCursorHoverPreview = false,
  }) {
    return ViewportPanelState(
      activeCompositionId: activeCompositionId ?? this.activeCompositionId,
      activeCompositionTitle:
          activeCompositionTitle ?? this.activeCompositionTitle,
      compositionWidth: compositionWidth ?? this.compositionWidth,
      compositionHeight: compositionHeight ?? this.compositionHeight,
      samplingMode: samplingMode ?? this.samplingMode,
      transformTool: transformTool ?? this.transformTool,
      cursorTransformActive:
          cursorTransformActive ?? this.cursorTransformActive,
      cursorHoverPreview: clearCursorHoverPreview
          ? null
          : (cursorHoverPreview ?? this.cursorHoverPreview),
    );
  }
}
