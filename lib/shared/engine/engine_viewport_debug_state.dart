class EngineViewportDebugState {
  const EngineViewportDebugState({
    required this.enabled,
    required this.detachedActive,
    required this.focused,
    required this.width,
    required this.height,
    required this.devicePixelRatio,
  });

  const EngineViewportDebugState.disabled()
    : enabled = false,
      detachedActive = false,
      focused = false,
      width = 0,
      height = 0,
      devicePixelRatio = 1.0;

  final bool enabled;
  final bool detachedActive;
  final bool focused;
  final int width;
  final int height;
  final double devicePixelRatio;

  bool get hasSize => width > 0 && height > 0;

  static EngineViewportDebugState fromMethodChannelResult(Object? result) {
    if (result is! Map) {
      return const EngineViewportDebugState.disabled();
    }
    return EngineViewportDebugState(
      enabled: result['enabled'] == true,
      detachedActive: result['detachedActive'] == true,
      focused: result['focused'] == true,
      width: result['width'] is int ? result['width'] as int : 0,
      height: result['height'] is int ? result['height'] as int : 0,
      devicePixelRatio: switch (result['devicePixelRatio']) {
        final double value => value,
        final int value => value.toDouble(),
        _ => 1.0,
      },
    );
  }
}

class EngineViewportInteractionState {
  const EngineViewportInteractionState({
    required this.selectedTool,
    required this.activeCompositionId,
    required this.activeLayerId,
    required this.activeLayerAcceptsInput,
    required this.brushToolActive,
    required this.transformToolActive,
  });

  final String selectedTool;
  final int activeCompositionId;
  final int activeLayerId;
  final bool activeLayerAcceptsInput;
  final bool brushToolActive;
  final bool transformToolActive;

  Map<String, Object?> toMethodChannelPayload() => <String, Object?>{
    'selectedTool': selectedTool,
    'activeCompositionId': activeCompositionId,
    'activeLayerId': activeLayerId,
    'activeLayerAcceptsInput': activeLayerAcceptsInput,
    'brushToolActive': brushToolActive,
    'transformToolActive': transformToolActive,
  };
}
