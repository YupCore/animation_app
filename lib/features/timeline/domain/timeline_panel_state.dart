import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_layer_effect_snapshot.dart';
import 'package:animation_app/shared/engine/engine_effect_package.dart';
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

enum TimelineTransformTarget { layer, cel }

class TimelineLayerLockKey {
  const TimelineLayerLockKey({
    required this.compositionId,
    required this.layerId,
  });

  final int compositionId;
  final int layerId;

  @override
  bool operator ==(Object other) {
    return other is TimelineLayerLockKey &&
        other.compositionId == compositionId &&
        other.layerId == layerId;
  }

  @override
  int get hashCode => Object.hash(compositionId, layerId);
}

TimelineLayerLockKey timelineLayerLockKeyForLayer(EngineLayerSnapshot layer) {
  return TimelineLayerLockKey(
    compositionId: layer.compositionId,
    layerId: layer.id,
  );
}

class TimelinePanelState {
  static const double absoluteMinPixelsPerFrame = 0.001;
  static const double minPixelsPerFrame = 4;
  static const double maxPixelsPerFrame = 48;
  static const double defaultPixelsPerFrame = 12;

  final int? activeCompositionId;
  final int activeLayerId;
  final Set<int> selectedLayerIds;
  final Set<TimelineLayerLockKey> softLockedLayerIds;
  final Set<int> expandedLayerIds;
  final Set<int> expandedTransformLayerIds;
  final Set<int> expandedEffectLayerIds;
  final Set<String> expandedEffectInstanceKeys;
  final Set<int> expandedMaskLayerIds;
  final Set<String> collapsedMaskSlotKeys;
  final Set<TimelineCelSelection> selectedCels;
  final List<TimelineCelSelection> celClipboard;
  final int celClipboardAnchorLayerId;
  final TimelineTransformTarget transformTarget;
  final int activeCelDrawingId;
  final TimelineCelTransform? activeCelTransform;
  final TimelineViewMode viewMode;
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
  final Map<int, EngineLayerMaskStackSnapshot> maskStacksByTargetLayerId;
  final Map<int, EngineLayerEffectStackSnapshot> effectStacksByLayerId;
  final Map<String, EngineEffectPackageInfo> effectPackagesById;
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
  // Solid Layer settings dialog state. When open, the floating editor
  // window in the timeline panel surfaces a name field + color picker
  // for the layer at `solidLayerSettingsLayerId`.
  final bool solidLayerSettingsOpen;
  final int solidLayerSettingsRequestId;
  final int solidLayerSettingsLayerId;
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
    required this.softLockedLayerIds,
    required this.expandedLayerIds,
    required this.expandedTransformLayerIds,
    required this.expandedEffectLayerIds,
    required this.expandedEffectInstanceKeys,
    required this.expandedMaskLayerIds,
    required this.collapsedMaskSlotKeys,
    required this.selectedCels,
    required this.celClipboard,
    required this.celClipboardAnchorLayerId,
    required this.transformTarget,
    required this.activeCelDrawingId,
    required this.activeCelTransform,
    required this.viewMode,
    required this.activeFrame,
    required this.durationFrames,
    required this.fpsNumerator,
    required this.fpsDenominator,
    required this.onionSkin,
    required this.activeFrameCommitInFlight,
    required this.activeFrameCommitInFlightForPlayback,
    required this.pixelsPerFrame,
    required this.layers,
    required this.maskStacksByTargetLayerId,
    required this.effectStacksByLayerId,
    required this.effectPackagesById,
    required this.rasterLayerTimelinesByLayerId,
    required this.animatedPropertyGroupsByLayerId,
    required this.inlineRenameLayerId,
    required this.inlineRenameRequestId,
    required this.precomposeDialogOpen,
    required this.precomposeDialogRequestId,
    required this.onionSettingsOpen,
    required this.onionSettingsRequestId,
    required this.solidLayerSettingsOpen,
    required this.solidLayerSettingsRequestId,
    required this.solidLayerSettingsLayerId,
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
    softLockedLayerIds: <TimelineLayerLockKey>{},
    expandedLayerIds: {},
    expandedTransformLayerIds: {},
    expandedEffectLayerIds: {},
    expandedEffectInstanceKeys: {},
    expandedMaskLayerIds: {},
    collapsedMaskSlotKeys: {},
    selectedCels: {},
    celClipboard: [],
    celClipboardAnchorLayerId: 0,
    transformTarget: TimelineTransformTarget.layer,
    activeCelDrawingId: 0,
    activeCelTransform: null,
    viewMode: TimelineViewMode.dopeSheet,
    activeFrame: 0,
    durationFrames: 1,
    fpsNumerator: 1,
    fpsDenominator: 1,
    onionSkin: EngineOnionSkinSettingsSnapshot.neutral,
    activeFrameCommitInFlight: false,
    activeFrameCommitInFlightForPlayback: false,
    pixelsPerFrame: defaultPixelsPerFrame,
    layers: [],
    maskStacksByTargetLayerId: {},
    effectStacksByLayerId: {},
    effectPackagesById: {},
    rasterLayerTimelinesByLayerId: {},
    animatedPropertyGroupsByLayerId: {},
    inlineRenameLayerId: 0,
    inlineRenameRequestId: 0,
    precomposeDialogOpen: false,
    precomposeDialogRequestId: 0,
    onionSettingsOpen: false,
    onionSettingsRequestId: 0,
    solidLayerSettingsOpen: false,
    solidLayerSettingsRequestId: 0,
    solidLayerSettingsLayerId: 0,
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
    Set<TimelineLayerLockKey>? softLockedLayerIds,
    Set<int>? expandedLayerIds,
    Set<int>? expandedTransformLayerIds,
    Set<int>? expandedEffectLayerIds,
    Set<String>? expandedEffectInstanceKeys,
    Set<int>? expandedMaskLayerIds,
    Set<String>? collapsedMaskSlotKeys,
    Set<TimelineCelSelection>? selectedCels,
    List<TimelineCelSelection>? celClipboard,
    int? celClipboardAnchorLayerId,
    TimelineTransformTarget? transformTarget,
    int? activeCelDrawingId,
    TimelineCelTransform? Function()? activeCelTransform,
    TimelineViewMode? viewMode,
    int? activeFrame,
    int? durationFrames,
    int? fpsNumerator,
    int? fpsDenominator,
    EngineOnionSkinSettingsSnapshot? onionSkin,
    bool? activeFrameCommitInFlight,
    bool? activeFrameCommitInFlightForPlayback,
    double? pixelsPerFrame,
    List<EngineLayerSnapshot>? layers,
    Map<int, EngineLayerMaskStackSnapshot>? maskStacksByTargetLayerId,
    Map<int, EngineLayerEffectStackSnapshot>? effectStacksByLayerId,
    Map<String, EngineEffectPackageInfo>? effectPackagesById,
    Map<int, EngineRasterLayerTimelineSnapshot>? rasterLayerTimelinesByLayerId,
    Map<int, List<EngineAnimatedPropertyGroupSnapshot>>?
    animatedPropertyGroupsByLayerId,
    int? inlineRenameLayerId,
    int? inlineRenameRequestId,
    bool? precomposeDialogOpen,
    int? precomposeDialogRequestId,
    bool? onionSettingsOpen,
    int? onionSettingsRequestId,
    bool? solidLayerSettingsOpen,
    int? solidLayerSettingsRequestId,
    int? solidLayerSettingsLayerId,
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
      softLockedLayerIds: softLockedLayerIds ?? this.softLockedLayerIds,
      expandedLayerIds: expandedLayerIds ?? this.expandedLayerIds,
      expandedTransformLayerIds:
          expandedTransformLayerIds ?? this.expandedTransformLayerIds,
      expandedEffectLayerIds:
          expandedEffectLayerIds ?? this.expandedEffectLayerIds,
      expandedEffectInstanceKeys:
          expandedEffectInstanceKeys ?? this.expandedEffectInstanceKeys,
      expandedMaskLayerIds: expandedMaskLayerIds ?? this.expandedMaskLayerIds,
      collapsedMaskSlotKeys:
          collapsedMaskSlotKeys ?? this.collapsedMaskSlotKeys,
      selectedCels: selectedCels ?? this.selectedCels,
      celClipboard: celClipboard ?? this.celClipboard,
      celClipboardAnchorLayerId:
          celClipboardAnchorLayerId ?? this.celClipboardAnchorLayerId,
      transformTarget: transformTarget ?? this.transformTarget,
      activeCelDrawingId: activeCelDrawingId ?? this.activeCelDrawingId,
      activeCelTransform: activeCelTransform != null
          ? activeCelTransform()
          : this.activeCelTransform,
      viewMode: viewMode ?? this.viewMode,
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
      maskStacksByTargetLayerId:
          maskStacksByTargetLayerId ?? this.maskStacksByTargetLayerId,
      effectStacksByLayerId:
          effectStacksByLayerId ?? this.effectStacksByLayerId,
      effectPackagesById: effectPackagesById ?? this.effectPackagesById,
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
      solidLayerSettingsOpen:
          solidLayerSettingsOpen ?? this.solidLayerSettingsOpen,
      solidLayerSettingsRequestId:
          solidLayerSettingsRequestId ?? this.solidLayerSettingsRequestId,
      solidLayerSettingsLayerId:
          solidLayerSettingsLayerId ?? this.solidLayerSettingsLayerId,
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

bool timelineLayerIsEditLocked(
  TimelinePanelState state,
  EngineLayerSnapshot layer,
) {
  return state.softLockedLayerIds.contains(timelineLayerLockKeyForLayer(layer));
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
    return timelineExposureEquals(
      EngineExposureSpanSnapshot(
        compositionId: compositionId,
        layerId: layerId,
        start: start,
        length: length,
        drawingId: payloadId,
        isBlank: isBlank,
      ),
      exposure,
    );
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

/// Returns true when [left] and [right] identify the same exposure span
/// (same composition, layer, start, length, drawingId, and blank flag).
/// Centralized so the cel editing, range editing, and cel selection
/// equality checks all agree.
bool timelineExposureEquals(
  EngineExposureSpanSnapshot left,
  EngineExposureSpanSnapshot right,
) {
  return left.compositionId == right.compositionId &&
      left.layerId == right.layerId &&
      left.start == right.start &&
      left.length == right.length &&
      left.drawingId == right.drawingId &&
      left.isBlank == right.isBlank;
}
