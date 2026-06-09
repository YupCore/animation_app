import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:animation_app/features/timeline/domain/timeline_virtualization.dart';

export 'timeline_virtualization.dart'
    show
        TimelineAnimatedPropertySelection,
        TimelineCelTransform,
        TimelineDerivedPropertyState,
        TimelineGraphSeriesEntry,
        TimelineKeyframeSelection,
        TimelineLayerProperties;

enum PreviewBackPressureReason { idle, renderBusy }

enum TimelineViewMode { dopeSheet, graphEditor }

enum TimelineGraphView { value, speed }

enum TimelineTransformTarget { layer, cel }

enum TimelineGraphInterpolationPreset {
  hold,
  linear,
  autoBezier,
  continuousBezier,
  easeIn,
  easeOut,
  easeInOut,
}

class TimelinePanelState {
  static const double absoluteMinPixelsPerFrame = 0.001;
  static const double minPixelsPerFrame = 4;
  static const double maxPixelsPerFrame = 48;
  static const double defaultPixelsPerFrame = 12;

  final int? activeCompositionId;
  final int activeLayerId;
  final Set<int> selectedLayerIds;
  final Set<int> expandedLayerIds;
  final Set<TimelineCelSelection> selectedCels;
  final List<TimelineCelSelection> celClipboard;
  final int celClipboardAnchorLayerId;
  final TimelineAnimatedPropertySelection? selectedProperty;
  final Set<TimelineAnimatedPropertySelection> selectedGraphProperties;
  final TimelineGraphChannelAddress? selectedGraphChannel;
  final Set<TimelineKeyframeSelection> selectedKeyframes;
  final TimelineKeyframeSelection? keyframeSelectionAnchor;
  final List<TimelineClipboardKeyframe> keyframeClipboard;
  final TimelineTransformTarget transformTarget;
  final int activeCelDrawingId;
  final TimelineCelTransform? activeCelTransform;
  final TimelineViewMode viewMode;
  final TimelineGraphView graphView;
  final bool graphSelectedOnly;
  final bool graphSnapToFrames;
  final Set<TimelineGraphChannelAddress> hiddenGraphChannels;
  final int activeFrame;
  final int durationFrames;
  final int fpsNumerator;
  final int fpsDenominator;
  final EngineOnionSkinSettingsSnapshot onionSkin;
  final bool activeFrameCommitInFlight;
  // True while native playback has started but no presentation event has
  // arrived yet. The viewport input gate ignores it so brush and
  // transform input remain enabled during playback.
  final bool activeFrameCommitInFlightForPlayback;
  final double pixelsPerFrame;
  final List<EngineLayerSnapshot> layers;
  final Map<int, EngineRasterLayerTimelineSnapshot>
  rasterLayerTimelinesByLayerId;
  final Map<int, List<EngineAnimatedPropertyGroupSnapshot>>
  animatedPropertyGroupsByLayerId;
  final int inlineRenameLayerId;
  final int inlineRenameRequestId;
  final bool precomposeDialogOpen;
  final int precomposeDialogRequestId;
  final bool onionSettingsOpen;
  final int onionSettingsRequestId;
  final bool playbackActive;
  final PreviewBackPressureReason previewBackPressureReason;
  final int lastPresentedFrame;
  final int previewRenderTimeUs;
  final int previewReadbackTimeUs;
  final int previewPublishTimeUs;
  final bool loading;
  final String? errorMessage;

  const TimelinePanelState({
    required this.activeCompositionId,
    required this.activeLayerId,
    required this.selectedLayerIds,
    required this.expandedLayerIds,
    required this.selectedCels,
    required this.celClipboard,
    required this.celClipboardAnchorLayerId,
    required this.selectedProperty,
    required this.selectedGraphProperties,
    required this.selectedGraphChannel,
    required this.selectedKeyframes,
    required this.keyframeSelectionAnchor,
    required this.keyframeClipboard,
    required this.transformTarget,
    required this.activeCelDrawingId,
    required this.activeCelTransform,
    required this.viewMode,
    required this.graphView,
    required this.graphSelectedOnly,
    required this.graphSnapToFrames,
    required this.hiddenGraphChannels,
    required this.activeFrame,
    required this.durationFrames,
    required this.fpsNumerator,
    required this.fpsDenominator,
    required this.onionSkin,
    required this.activeFrameCommitInFlight,
    required this.activeFrameCommitInFlightForPlayback,
    required this.pixelsPerFrame,
    required this.layers,
    required this.rasterLayerTimelinesByLayerId,
    required this.animatedPropertyGroupsByLayerId,
    required this.inlineRenameLayerId,
    required this.inlineRenameRequestId,
    required this.precomposeDialogOpen,
    required this.precomposeDialogRequestId,
    required this.onionSettingsOpen,
    required this.onionSettingsRequestId,
    required this.playbackActive,
    required this.previewBackPressureReason,
    required this.lastPresentedFrame,
    required this.previewRenderTimeUs,
    required this.previewReadbackTimeUs,
    required this.previewPublishTimeUs,
    required this.loading,
    required this.errorMessage,
  });

  factory TimelinePanelState.initial() => const TimelinePanelState(
    activeCompositionId: null,
    activeLayerId: 0,
    selectedLayerIds: {},
    expandedLayerIds: {},
    selectedCels: {},
    celClipboard: [],
    celClipboardAnchorLayerId: 0,
    selectedProperty: null,
    selectedGraphProperties: {},
    selectedGraphChannel: null,
    selectedKeyframes: {},
    keyframeSelectionAnchor: null,
    keyframeClipboard: [],
    transformTarget: TimelineTransformTarget.layer,
    activeCelDrawingId: 0,
    activeCelTransform: null,
    viewMode: TimelineViewMode.dopeSheet,
    graphView: TimelineGraphView.value,
    graphSelectedOnly: true,
    graphSnapToFrames: true,
    hiddenGraphChannels: {},
    activeFrame: 0,
    durationFrames: 1,
    fpsNumerator: 1,
    fpsDenominator: 1,
    onionSkin: EngineOnionSkinSettingsSnapshot.neutral,
    activeFrameCommitInFlight: false,
    activeFrameCommitInFlightForPlayback: false,
    pixelsPerFrame: defaultPixelsPerFrame,
    layers: [],
    rasterLayerTimelinesByLayerId: {},
    animatedPropertyGroupsByLayerId: {},
    inlineRenameLayerId: 0,
    inlineRenameRequestId: 0,
    precomposeDialogOpen: false,
    precomposeDialogRequestId: 0,
    onionSettingsOpen: false,
    onionSettingsRequestId: 0,
    playbackActive: false,
    previewBackPressureReason: PreviewBackPressureReason.idle,
    lastPresentedFrame: 0,
    previewRenderTimeUs: 0,
    previewReadbackTimeUs: 0,
    previewPublishTimeUs: 0,
    loading: false,
    errorMessage: null,
  );

  TimelinePanelState copyWith({
    int? Function()? activeCompositionId,
    int? activeLayerId,
    Set<int>? selectedLayerIds,
    Set<int>? expandedLayerIds,
    Set<TimelineCelSelection>? selectedCels,
    List<TimelineCelSelection>? celClipboard,
    int? celClipboardAnchorLayerId,
    TimelineAnimatedPropertySelection? Function()? selectedProperty,
    Set<TimelineAnimatedPropertySelection>? selectedGraphProperties,
    TimelineGraphChannelAddress? Function()? selectedGraphChannel,
    Set<TimelineKeyframeSelection>? selectedKeyframes,
    TimelineKeyframeSelection? Function()? keyframeSelectionAnchor,
    List<TimelineClipboardKeyframe>? keyframeClipboard,
    TimelineTransformTarget? transformTarget,
    int? activeCelDrawingId,
    TimelineCelTransform? Function()? activeCelTransform,
    TimelineViewMode? viewMode,
    TimelineGraphView? graphView,
    bool? graphSelectedOnly,
    bool? graphSnapToFrames,
    Set<TimelineGraphChannelAddress>? hiddenGraphChannels,
    int? activeFrame,
    int? durationFrames,
    int? fpsNumerator,
    int? fpsDenominator,
    EngineOnionSkinSettingsSnapshot? onionSkin,
    bool? activeFrameCommitInFlight,
    bool? activeFrameCommitInFlightForPlayback,
    double? pixelsPerFrame,
    List<EngineLayerSnapshot>? layers,
    Map<int, EngineRasterLayerTimelineSnapshot>? rasterLayerTimelinesByLayerId,
    Map<int, List<EngineAnimatedPropertyGroupSnapshot>>?
    animatedPropertyGroupsByLayerId,
    int? inlineRenameLayerId,
    int? inlineRenameRequestId,
    bool? precomposeDialogOpen,
    int? precomposeDialogRequestId,
    bool? onionSettingsOpen,
    int? onionSettingsRequestId,
    bool? playbackActive,
    PreviewBackPressureReason? previewBackPressureReason,
    int? lastPresentedFrame,
    int? previewRenderTimeUs,
    int? previewReadbackTimeUs,
    int? previewPublishTimeUs,
    bool? loading,
    String? Function()? errorMessage,
  }) {
    return TimelinePanelState(
      activeCompositionId: activeCompositionId != null
          ? activeCompositionId()
          : this.activeCompositionId,
      activeLayerId: activeLayerId ?? this.activeLayerId,
      selectedLayerIds: selectedLayerIds ?? this.selectedLayerIds,
      expandedLayerIds: expandedLayerIds ?? this.expandedLayerIds,
      selectedCels: selectedCels ?? this.selectedCels,
      celClipboard: celClipboard ?? this.celClipboard,
      celClipboardAnchorLayerId:
          celClipboardAnchorLayerId ?? this.celClipboardAnchorLayerId,
      selectedProperty: selectedProperty != null
          ? selectedProperty()
          : this.selectedProperty,
      selectedGraphProperties:
          selectedGraphProperties ?? this.selectedGraphProperties,
      selectedGraphChannel: selectedGraphChannel != null
          ? selectedGraphChannel()
          : this.selectedGraphChannel,
      selectedKeyframes: selectedKeyframes ?? this.selectedKeyframes,
      keyframeSelectionAnchor: keyframeSelectionAnchor != null
          ? keyframeSelectionAnchor()
          : this.keyframeSelectionAnchor,
      keyframeClipboard: keyframeClipboard ?? this.keyframeClipboard,
      transformTarget: transformTarget ?? this.transformTarget,
      activeCelDrawingId: activeCelDrawingId ?? this.activeCelDrawingId,
      activeCelTransform: activeCelTransform != null
          ? activeCelTransform()
          : this.activeCelTransform,
      viewMode: viewMode ?? this.viewMode,
      graphView: graphView ?? this.graphView,
      graphSelectedOnly: graphSelectedOnly ?? this.graphSelectedOnly,
      graphSnapToFrames: graphSnapToFrames ?? this.graphSnapToFrames,
      hiddenGraphChannels: hiddenGraphChannels ?? this.hiddenGraphChannels,
      activeFrame: activeFrame ?? this.activeFrame,
      durationFrames: durationFrames ?? this.durationFrames,
      fpsNumerator: fpsNumerator ?? this.fpsNumerator,
      fpsDenominator: fpsDenominator ?? this.fpsDenominator,
      onionSkin: onionSkin ?? this.onionSkin,
      activeFrameCommitInFlight:
          activeFrameCommitInFlight ?? this.activeFrameCommitInFlight,
      activeFrameCommitInFlightForPlayback:
          activeFrameCommitInFlightForPlayback ??
          this.activeFrameCommitInFlightForPlayback,
      pixelsPerFrame: pixelsPerFrame ?? this.pixelsPerFrame,
      layers: layers ?? this.layers,
      rasterLayerTimelinesByLayerId:
          rasterLayerTimelinesByLayerId ?? this.rasterLayerTimelinesByLayerId,
      animatedPropertyGroupsByLayerId:
          animatedPropertyGroupsByLayerId ??
          this.animatedPropertyGroupsByLayerId,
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
      previewBackPressureReason:
          previewBackPressureReason ?? this.previewBackPressureReason,
      lastPresentedFrame: lastPresentedFrame ?? this.lastPresentedFrame,
      previewRenderTimeUs: previewRenderTimeUs ?? this.previewRenderTimeUs,
      previewReadbackTimeUs:
          previewReadbackTimeUs ?? this.previewReadbackTimeUs,
      previewPublishTimeUs: previewPublishTimeUs ?? this.previewPublishTimeUs,
      loading: loading ?? this.loading,
      errorMessage: errorMessage != null ? errorMessage() : this.errorMessage,
    );
  }
}

class TimelineClipboardKeyframe {
  const TimelineClipboardKeyframe({
    required this.layerId,
    required this.propertyId,
    required this.componentIndex,
    required this.keyframe,
  });

  final int layerId;
  final TimelineAnimatedPropertyId propertyId;
  final int componentIndex;
  final EngineAnimationKeyframeSnapshot keyframe;

  @override
  bool operator ==(Object other) {
    return other is TimelineClipboardKeyframe &&
        other.layerId == layerId &&
        other.propertyId == propertyId &&
        other.componentIndex == componentIndex &&
        other.keyframe == keyframe;
  }

  @override
  int get hashCode =>
      Object.hash(layerId, propertyId, componentIndex, keyframe);
}

class TimelineCelSelection {
  const TimelineCelSelection({
    required this.compositionId,
    required this.layerId,
    required this.start,
    required this.length,
    required this.payloadId,
    required this.isBlank,
  });

  final int compositionId;
  final int layerId;
  final int start;
  final int length;
  final int payloadId;
  final bool isBlank;

  int get endExclusive => start + length;

  factory TimelineCelSelection.fromExposure(
    EngineExposureSpanSnapshot exposure,
  ) {
    return TimelineCelSelection(
      compositionId: exposure.compositionId,
      layerId: exposure.layerId,
      start: exposure.start,
      length: exposure.length,
      payloadId: exposure.drawingId,
      isBlank: exposure.isBlank,
    );
  }

  bool matchesExposure(EngineExposureSpanSnapshot exposure) {
    return compositionId == exposure.compositionId &&
        layerId == exposure.layerId &&
        start == exposure.start &&
        length == exposure.length &&
        payloadId == exposure.drawingId &&
        isBlank == exposure.isBlank;
  }

  @override
  bool operator ==(Object other) {
    return other is TimelineCelSelection &&
        other.compositionId == compositionId &&
        other.layerId == layerId &&
        other.start == start &&
        other.length == length &&
        other.payloadId == payloadId &&
        other.isBlank == isBlank;
  }

  @override
  int get hashCode =>
      Object.hash(compositionId, layerId, start, length, payloadId, isBlank);
}
