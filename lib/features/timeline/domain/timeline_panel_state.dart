import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';

class TimelinePanelState {
  static const double absoluteMinPixelsPerFrame = 0.001;
  static const double minPixelsPerFrame = 4;
  static const double maxPixelsPerFrame = 48;
  static const double defaultPixelsPerFrame = 12;

  final int? activeCompositionId;
  final int activeLayerId;
  final Set<int> selectedLayerIds;
  final int activeFrame;
  final int durationFrames;
  final int fpsNumerator;
  final int fpsDenominator;
  final EngineOnionSkinSettingsSnapshot onionSkin;
  final bool activeFrameCommitInFlight;
  final double pixelsPerFrame;
  final List<EngineLayerSnapshot> layers;
  final Map<int, EngineRasterLayerTimelineSnapshot>
  rasterLayerTimelinesByLayerId;
  final int inlineRenameLayerId;
  final int inlineRenameRequestId;
  final bool precomposeDialogOpen;
  final int precomposeDialogRequestId;
  final bool onionSettingsOpen;
  final int onionSettingsRequestId;
  final bool playbackActive;
  final bool loading;
  final String? errorMessage;

  const TimelinePanelState({
    required this.activeCompositionId,
    required this.activeLayerId,
    required this.selectedLayerIds,
    required this.activeFrame,
    required this.durationFrames,
    required this.fpsNumerator,
    required this.fpsDenominator,
    required this.onionSkin,
    required this.activeFrameCommitInFlight,
    required this.pixelsPerFrame,
    required this.layers,
    required this.rasterLayerTimelinesByLayerId,
    required this.inlineRenameLayerId,
    required this.inlineRenameRequestId,
    required this.precomposeDialogOpen,
    required this.precomposeDialogRequestId,
    required this.onionSettingsOpen,
    required this.onionSettingsRequestId,
    required this.playbackActive,
    required this.loading,
    required this.errorMessage,
  });

  factory TimelinePanelState.initial() => const TimelinePanelState(
    activeCompositionId: null,
    activeLayerId: 0,
    selectedLayerIds: {},
    activeFrame: 0,
    durationFrames: 600,
    fpsNumerator: 60,
    fpsDenominator: 1,
    onionSkin: EngineOnionSkinSettingsSnapshot.defaults,
    activeFrameCommitInFlight: false,
    pixelsPerFrame: defaultPixelsPerFrame,
    layers: [],
    rasterLayerTimelinesByLayerId: {},
    inlineRenameLayerId: 0,
    inlineRenameRequestId: 0,
    precomposeDialogOpen: false,
    precomposeDialogRequestId: 0,
    onionSettingsOpen: false,
    onionSettingsRequestId: 0,
    playbackActive: false,
    loading: false,
    errorMessage: null,
  );

  TimelinePanelState copyWith({
    int? Function()? activeCompositionId,
    int? activeLayerId,
    Set<int>? selectedLayerIds,
    int? activeFrame,
    int? durationFrames,
    int? fpsNumerator,
    int? fpsDenominator,
    EngineOnionSkinSettingsSnapshot? onionSkin,
    bool? activeFrameCommitInFlight,
    double? pixelsPerFrame,
    List<EngineLayerSnapshot>? layers,
    Map<int, EngineRasterLayerTimelineSnapshot>? rasterLayerTimelinesByLayerId,
    int? inlineRenameLayerId,
    int? inlineRenameRequestId,
    bool? precomposeDialogOpen,
    int? precomposeDialogRequestId,
    bool? onionSettingsOpen,
    int? onionSettingsRequestId,
    bool? playbackActive,
    bool? loading,
    String? Function()? errorMessage,
  }) {
    return TimelinePanelState(
      activeCompositionId: activeCompositionId != null
          ? activeCompositionId()
          : this.activeCompositionId,
      activeLayerId: activeLayerId ?? this.activeLayerId,
      selectedLayerIds: selectedLayerIds ?? this.selectedLayerIds,
      activeFrame: activeFrame ?? this.activeFrame,
      durationFrames: durationFrames ?? this.durationFrames,
      fpsNumerator: fpsNumerator ?? this.fpsNumerator,
      fpsDenominator: fpsDenominator ?? this.fpsDenominator,
      onionSkin: onionSkin ?? this.onionSkin,
      activeFrameCommitInFlight:
          activeFrameCommitInFlight ?? this.activeFrameCommitInFlight,
      pixelsPerFrame: pixelsPerFrame ?? this.pixelsPerFrame,
      layers: layers ?? this.layers,
      rasterLayerTimelinesByLayerId:
          rasterLayerTimelinesByLayerId ?? this.rasterLayerTimelinesByLayerId,
      inlineRenameLayerId: inlineRenameLayerId ?? this.inlineRenameLayerId,
      inlineRenameRequestId:
          inlineRenameRequestId ?? this.inlineRenameRequestId,
      precomposeDialogOpen: precomposeDialogOpen ?? this.precomposeDialogOpen,
      precomposeDialogRequestId:
          precomposeDialogRequestId ?? this.precomposeDialogRequestId,
      onionSettingsOpen: onionSettingsOpen ?? this.onionSettingsOpen,
      onionSettingsRequestId:
          onionSettingsRequestId ?? this.onionSettingsRequestId,
      playbackActive: playbackActive ?? this.playbackActive,
      loading: loading ?? this.loading,
      errorMessage: errorMessage != null ? errorMessage() : this.errorMessage,
    );
  }
}
