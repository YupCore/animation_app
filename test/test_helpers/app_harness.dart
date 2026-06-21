import 'dart:async';
import 'dart:typed_data';

import 'package:animation_app/app.dart';
import 'package:animation_app/shared/engine/engine_defaults.dart';
import 'package:animation_app/shared/engine/engine_frame_library.dart';
import 'package:animation_app/shared/engine/engine_input.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_presentation_status.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/engine/engine_composition_settings.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:animation_app/shared/engine/engine_viewport_debug_state.dart';
import 'package:animation_app/shared/engine/engine_viewport_sampling_mode.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart' show Override;

import 'engine_defaults_fixture.dart';

Override readyEngineServiceOverride({
  bool projectReady = true,
  bool initialized = false,
  List<EngineResizeCall>? resizeCalls,
  List<EngineViewportCameraContextCall>? viewportCameraContextCalls,
  List<EngineViewportPanCall>? viewportPanCalls,
  List<EngineViewportZoomCall>? viewportZoomCalls,
  List<EngineViewportCommandCall>? viewportCommandCalls,
  List<EngineViewportInteractionStateCall>? viewportInteractionStateCalls,
  List<EngineTransformOverlaySettingsCall>? transformOverlaySettingsCalls,
  List<EngineViewportTransformPickCall>? viewportTransformPickCalls,
  EngineViewportDebugState viewportDebugState =
      const EngineViewportDebugState.disabled(),
  List<EngineLayerSnapshot> timelineLayers = const [],
  Map<int, EngineRasterLayerTimelineSnapshot> rasterTimelines = const {},
  Map<int, List<EngineAnimatedPropertyGroupSnapshot>> animatedPropertyGroups =
      const {},
  List<EngineSetActiveLayerCall>? activeLayerCalls,
  List<EngineSetLayerVisibleCall>? visibilityCalls,
  List<EngineSetLayerLabelSlotCall>? labelCalls,
  Map<int, EngineLayerMaskStackSnapshot> maskStacksByTargetLayerId = const {},
  Map<int, EngineLayerEffectStackSnapshot> effectStacksByLayerId = const {},
  Map<String, EngineEffectPackageInfo> effectPackagesById = const {},
  List<EngineAssignLayerMaskCall>? assignLayerMaskCalls,
  List<EngineRemoveLayerMaskCall>? removeLayerMaskCalls,
  List<EngineSetLayerMaskEnabledCall>? setLayerMaskEnabledCalls,
  List<EngineSetLayerMaskInvertedCall>? setLayerMaskInvertedCalls,
  List<EngineSetLayerMaskModeCall>? setLayerMaskModeCalls,
  List<EngineSetLayerMaskOpacityCall>? setLayerMaskOpacityCalls,
  List<EngineSetLayerMaskFeatherCall>? setLayerMaskFeatherCalls,
  List<EngineTogglePropertyAnimationCall>? togglePropertyAnimationCalls,
  List<EngineSetPropertyKeyframeCall>? setPropertyKeyframeCalls,
  List<EngineCreateRasterLayerCall>? createRasterLayerCalls,
  List<EngineCreateCompositionLayerCall>? createCompositionLayerCalls,
  List<EnginePrecomposeLayersCall>? precomposeLayerCalls,
  List<EngineRenameLayerCall>? renameLayerCalls,
  List<EngineDeleteLayerCall>? deleteLayerCalls,
  List<EngineMoveLayerCall>? moveLayerCalls,
  List<EngineSetLayerFrameRangeCall>? layerFrameRangeCalls,
  List<EngineSetExposureFrameRangeCall>? exposureFrameRangeCalls,
  List<EngineSetActiveFrameCall>? activeFrameCalls,
  List<EnginePreviewFrameCall>? previewFrameCalls,
  List<bool>? frameDropPolicyCalls,
  List<EngineFrameCommandCall>? frameCommandCalls,
  List<EngineExposureOptionsCall>? exposureOptionsCalls,
  List<EngineOnionSkinSettingsCall>? onionSkinSettingsCalls,
  List<EnginePointerEvent>? pointerEvents,
  Object? layerQueryError,
  EngineProjectSnapshot? projectSnapshot,
  List<EngineSetActiveCompositionCall>? activeCompositionCalls,
  List<EngineRenameCompositionCall>? renameCompositionCalls,
  List<EngineSetDefaultCompositionCall>? defaultCompositionCalls,
  List<EngineDeleteCompositionCall>? deleteCompositionCalls,
  List<EngineCreateCompositionCall>? createCompositionCalls,
  List<EngineUpdateCompositionSettingsCall>? updateCompositionSettingsCalls,
  List<EngineDeleteRasterPayloadReferencesCall>? deleteRasterPayloadCalls,
  List<EngineRasterPayloadThumbnailRequest>? rasterThumbnailRequests,
  List<EngineImportMediaFileCall>? importMediaFileCalls,
  List<EngineImportMediaFolderCall>? importMediaFolderCalls,
  List<EngineCreateMediaLayerCall>? createMediaLayerCalls,
  List<EngineCreateAudioLayerCall>? createAudioLayerCalls,
  List<EngineSetAudioLayerPropertiesCall>? setAudioLayerPropertiesCalls,
  FutureOr<EngineViewportTransformPickResult?> Function(
    EngineViewportTransformPickCall call,
  )?
  onViewportTransformPick,
  Future<void> Function()? onResizeOutput,
  EngineMediaExportCapabilities? mediaExportCapabilities,
}) {
  return engineServiceProvider.overrideWith(
    () => _HarnessEngineService(
      projectReady: projectReady,
      initialized: initialized,
      resizeCalls: resizeCalls,
      viewportCameraContextCalls: viewportCameraContextCalls,
      viewportPanCalls: viewportPanCalls,
      viewportZoomCalls: viewportZoomCalls,
      viewportCommandCalls: viewportCommandCalls,
      viewportInteractionStateCalls: viewportInteractionStateCalls,
      transformOverlaySettingsCalls: transformOverlaySettingsCalls,
      viewportTransformPickCalls: viewportTransformPickCalls,
      viewportDebugStateOverride: viewportDebugState,
      timelineLayers: timelineLayers,
      rasterTimelines: rasterTimelines,
      animatedPropertyGroups: animatedPropertyGroups,
      activeLayerCalls: activeLayerCalls,
      visibilityCalls: visibilityCalls,
      labelCalls: labelCalls,
      maskStacksByTargetLayerId: maskStacksByTargetLayerId,
      effectStacksByLayerId: effectStacksByLayerId,
      effectPackagesById: effectPackagesById,
      assignLayerMaskCalls: assignLayerMaskCalls,
      removeLayerMaskCalls: removeLayerMaskCalls,
      setLayerMaskEnabledCalls: setLayerMaskEnabledCalls,
      setLayerMaskInvertedCalls: setLayerMaskInvertedCalls,
      setLayerMaskModeCalls: setLayerMaskModeCalls,
      setLayerMaskOpacityCalls: setLayerMaskOpacityCalls,
      setLayerMaskFeatherCalls: setLayerMaskFeatherCalls,
      togglePropertyAnimationCalls: togglePropertyAnimationCalls,
      setPropertyKeyframeCalls: setPropertyKeyframeCalls,
      createRasterLayerCalls: createRasterLayerCalls,
      createCompositionLayerCalls: createCompositionLayerCalls,
      precomposeLayerCalls: precomposeLayerCalls,
      renameLayerCalls: renameLayerCalls,
      deleteLayerCalls: deleteLayerCalls,
      moveLayerCalls: moveLayerCalls,
      layerFrameRangeCalls: layerFrameRangeCalls,
      exposureFrameRangeCalls: exposureFrameRangeCalls,
      activeFrameCalls: activeFrameCalls,
      previewFrameCalls: previewFrameCalls,
      frameDropPolicyCalls: frameDropPolicyCalls,
      frameCommandCalls: frameCommandCalls,
      exposureOptionsCalls: exposureOptionsCalls,
      onionSkinSettingsCalls: onionSkinSettingsCalls,
      pointerEvents: pointerEvents,
      layerQueryError: layerQueryError,
      projectSnapshot: projectSnapshot,
      activeCompositionCalls: activeCompositionCalls,
      renameCompositionCalls: renameCompositionCalls,
      defaultCompositionCalls: defaultCompositionCalls,
      deleteCompositionCalls: deleteCompositionCalls,
      createCompositionCalls: createCompositionCalls,
      updateCompositionSettingsCalls: updateCompositionSettingsCalls,
      deleteRasterPayloadCalls: deleteRasterPayloadCalls,
      rasterThumbnailRequests: rasterThumbnailRequests,
      importMediaFileCalls: importMediaFileCalls,
      importMediaFolderCalls: importMediaFolderCalls,
      createMediaLayerCalls: createMediaLayerCalls,
      createAudioLayerCalls: createAudioLayerCalls,
      setAudioLayerPropertiesCalls: setAudioLayerPropertiesCalls,
      onViewportTransformPick: onViewportTransformPick,
      onResizeOutput: onResizeOutput,
      mediaExportCapabilities:
          mediaExportCapabilities ?? defaultHarnessMediaExportCapabilities(),
    ),
  );
}

class EngineResizeCall {
  const EngineResizeCall({
    required this.width,
    required this.height,
    required this.init,
  });

  final int width;
  final int height;
  final bool init;
}

class EngineViewportCameraContextCall {
  const EngineViewportCameraContextCall({required this.context});

  final EngineViewportCameraContext context;
}

class EngineViewportPanCall {
  const EngineViewportPanCall({required this.outputDx, required this.outputDy});

  final double outputDx;
  final double outputDy;
}

class EngineViewportZoomCall {
  const EngineViewportZoomCall({
    required this.anchorOutputX,
    required this.anchorOutputY,
    required this.zoomFactor,
  });

  final double anchorOutputX;
  final double anchorOutputY;
  final double zoomFactor;
}

class EngineViewportCommandCall {
  const EngineViewportCommandCall({required this.command});

  final String command;
}

class EngineViewportInteractionStateCall {
  const EngineViewportInteractionStateCall({required this.state});

  final EngineViewportInteractionState state;
}

class EngineTransformOverlaySettingsCall {
  const EngineTransformOverlaySettingsCall({required this.settings});

  final EngineTransformOverlaySettings settings;
}

class EngineViewportTransformPickCall {
  const EngineViewportTransformPickCall({
    required this.coordinateSpace,
    required this.x,
    required this.y,
  });

  final EnginePointerCoordinateSpace coordinateSpace;
  final double x;
  final double y;
}

class EngineSetActiveLayerCall {
  const EngineSetActiveLayerCall({
    required this.compositionId,
    required this.layerId,
  });

  final int compositionId;
  final int layerId;
}

class EngineSetLayerVisibleCall {
  const EngineSetLayerVisibleCall({
    required this.compositionId,
    required this.layerId,
    required this.visible,
  });

  final int compositionId;
  final int layerId;
  final bool visible;
}

class EngineSetLayerLabelSlotCall {
  const EngineSetLayerLabelSlotCall({
    required this.compositionId,
    required this.layerId,
    required this.labelSlot,
  });

  final int compositionId;
  final int layerId;
  final int labelSlot;
}

class EngineAssignLayerMaskCall {
  const EngineAssignLayerMaskCall({
    required this.compositionId,
    required this.targetLayerId,
    required this.sourceLayerId,
    this.slotId,
  });

  final int compositionId;
  final int targetLayerId;
  final int sourceLayerId;
  final int? slotId;

  @override
  bool operator ==(Object other) {
    return other is EngineAssignLayerMaskCall &&
        other.compositionId == compositionId &&
        other.targetLayerId == targetLayerId &&
        other.sourceLayerId == sourceLayerId &&
        other.slotId == slotId;
  }

  @override
  int get hashCode =>
      Object.hash(compositionId, targetLayerId, sourceLayerId, slotId);
}

class EngineRemoveLayerMaskCall {
  const EngineRemoveLayerMaskCall({
    required this.compositionId,
    required this.targetLayerId,
    required this.slotId,
  });

  final int compositionId;
  final int targetLayerId;
  final int slotId;

  @override
  bool operator ==(Object other) {
    return other is EngineRemoveLayerMaskCall &&
        other.compositionId == compositionId &&
        other.targetLayerId == targetLayerId &&
        other.slotId == slotId;
  }

  @override
  int get hashCode => Object.hash(compositionId, targetLayerId, slotId);
}

class EngineSetLayerMaskEnabledCall {
  const EngineSetLayerMaskEnabledCall({
    required this.compositionId,
    required this.targetLayerId,
    required this.slotId,
    required this.enabled,
  });

  final int compositionId;
  final int targetLayerId;
  final int slotId;
  final bool enabled;

  @override
  bool operator ==(Object other) {
    return other is EngineSetLayerMaskEnabledCall &&
        other.compositionId == compositionId &&
        other.targetLayerId == targetLayerId &&
        other.slotId == slotId &&
        other.enabled == enabled;
  }

  @override
  int get hashCode =>
      Object.hash(compositionId, targetLayerId, slotId, enabled);
}

class EngineSetLayerMaskInvertedCall {
  const EngineSetLayerMaskInvertedCall({
    required this.compositionId,
    required this.targetLayerId,
    required this.slotId,
    required this.inverted,
  });

  final int compositionId;
  final int targetLayerId;
  final int slotId;
  final bool inverted;

  @override
  bool operator ==(Object other) {
    return other is EngineSetLayerMaskInvertedCall &&
        other.compositionId == compositionId &&
        other.targetLayerId == targetLayerId &&
        other.slotId == slotId &&
        other.inverted == inverted;
  }

  @override
  int get hashCode =>
      Object.hash(compositionId, targetLayerId, slotId, inverted);
}

class EngineSetLayerMaskModeCall {
  const EngineSetLayerMaskModeCall({
    required this.compositionId,
    required this.targetLayerId,
    required this.slotId,
    required this.mode,
  });

  final int compositionId;
  final int targetLayerId;
  final int slotId;
  final EngineLayerMaskMode mode;

  @override
  bool operator ==(Object other) {
    return other is EngineSetLayerMaskModeCall &&
        other.compositionId == compositionId &&
        other.targetLayerId == targetLayerId &&
        other.slotId == slotId &&
        other.mode == mode;
  }

  @override
  int get hashCode => Object.hash(compositionId, targetLayerId, slotId, mode);
}

class EngineSetLayerMaskOpacityCall {
  const EngineSetLayerMaskOpacityCall({
    required this.compositionId,
    required this.targetLayerId,
    required this.slotId,
    required this.opacity,
  });

  final int compositionId;
  final int targetLayerId;
  final int slotId;
  final double opacity;

  @override
  bool operator ==(Object other) {
    return other is EngineSetLayerMaskOpacityCall &&
        other.compositionId == compositionId &&
        other.targetLayerId == targetLayerId &&
        other.slotId == slotId &&
        other.opacity == opacity;
  }

  @override
  int get hashCode =>
      Object.hash(compositionId, targetLayerId, slotId, opacity);
}

class EngineSetLayerMaskFeatherCall {
  const EngineSetLayerMaskFeatherCall({
    required this.compositionId,
    required this.targetLayerId,
    required this.slotId,
    required this.featherRadius,
  });

  final int compositionId;
  final int targetLayerId;
  final int slotId;
  final double featherRadius;

  @override
  bool operator ==(Object other) {
    return other is EngineSetLayerMaskFeatherCall &&
        other.compositionId == compositionId &&
        other.targetLayerId == targetLayerId &&
        other.slotId == slotId &&
        other.featherRadius == featherRadius;
  }

  @override
  int get hashCode =>
      Object.hash(compositionId, targetLayerId, slotId, featherRadius);
}

class EngineReorderLayerMaskCall {
  const EngineReorderLayerMaskCall({
    required this.compositionId,
    required this.targetLayerId,
    required this.slotId,
    required this.beforeSlotId,
  });

  final int compositionId;
  final int targetLayerId;
  final int slotId;
  final int beforeSlotId;
}

class EngineTogglePropertyAnimationCall {
  const EngineTogglePropertyAnimationCall({
    required this.compositionId,
    required this.layerId,
    required this.domain,
    required this.slotIndex,
    required this.componentIndex,
  });

  final int compositionId;
  final int layerId;
  final EngineAnimatedPropertyDomain domain;
  final int slotIndex;
  final int componentIndex;

  @override
  bool operator ==(Object other) {
    return other is EngineTogglePropertyAnimationCall &&
        other.compositionId == compositionId &&
        other.layerId == layerId &&
        other.domain == domain &&
        other.slotIndex == slotIndex &&
        other.componentIndex == componentIndex;
  }

  @override
  int get hashCode =>
      Object.hash(compositionId, layerId, domain, slotIndex, componentIndex);
}

class EngineSetPropertyKeyframeCall {
  const EngineSetPropertyKeyframeCall({
    required this.compositionId,
    required this.layerId,
    required this.domain,
    required this.slotIndex,
    required this.componentIndex,
    this.frameIndex,
    this.timeUnits,
    required this.value,
  });

  final int compositionId;
  final int layerId;
  final EngineAnimatedPropertyDomain domain;
  final int slotIndex;
  final int componentIndex;
  final int? frameIndex;
  final int? timeUnits;
  final double value;

  @override
  bool operator ==(Object other) {
    return other is EngineSetPropertyKeyframeCall &&
        other.compositionId == compositionId &&
        other.layerId == layerId &&
        other.domain == domain &&
        other.slotIndex == slotIndex &&
        other.componentIndex == componentIndex &&
        other.frameIndex == frameIndex &&
        other.timeUnits == timeUnits &&
        other.value == value;
  }

  @override
  int get hashCode => Object.hash(
    compositionId,
    layerId,
    domain,
    slotIndex,
    componentIndex,
    frameIndex,
    timeUnits,
    value,
  );
}

class EngineCreateRasterLayerCall {
  const EngineCreateRasterLayerCall({required this.compositionId});

  final int compositionId;
}

class EngineCreateCompositionLayerCall {
  const EngineCreateCompositionLayerCall({
    required this.compositionId,
    required this.sourceCompositionId,
  });

  final int compositionId;
  final int sourceCompositionId;
}

class EnginePrecomposeLayersCall {
  const EnginePrecomposeLayersCall({
    required this.compositionId,
    required this.layerIds,
    required this.name,
  });

  final int compositionId;
  final List<int> layerIds;
  final String name;
}

class EngineRenameLayerCall {
  const EngineRenameLayerCall({
    required this.compositionId,
    required this.layerId,
    required this.name,
  });

  final int compositionId;
  final int layerId;
  final String name;
}

class EngineDeleteLayerCall {
  const EngineDeleteLayerCall({
    required this.compositionId,
    required this.layerId,
  });

  final int compositionId;
  final int layerId;
}

class EngineMoveLayerCall {
  const EngineMoveLayerCall({
    required this.compositionId,
    required this.layerId,
    required this.beforeLayerId,
  });

  final int compositionId;
  final int layerId;
  final int beforeLayerId;
}

class EngineSetLayerFrameRangeCall {
  const EngineSetLayerFrameRangeCall({
    required this.compositionId,
    required this.layerId,
    required this.startFrame,
    required this.endFrameExclusive,
  });

  final int compositionId;
  final int layerId;
  final int startFrame;
  final int endFrameExclusive;
}

class EngineSetExposureFrameRangeCall {
  const EngineSetExposureFrameRangeCall({
    required this.compositionId,
    required this.layerId,
    required this.originalStartFrame,
    required this.startFrame,
    required this.endFrameExclusive,
  });

  final int compositionId;
  final int layerId;
  final int originalStartFrame;
  final int startFrame;
  final int endFrameExclusive;
}

class EngineSetActiveFrameCall {
  const EngineSetActiveFrameCall({
    required this.compositionId,
    required this.frameIndex,
  });

  final int compositionId;
  final int frameIndex;
}

class EnginePreviewFrameCall {
  const EnginePreviewFrameCall({
    required this.compositionId,
    required this.frameIndex,
    required this.generation,
  });

  final int compositionId;
  final int frameIndex;
  final int generation;
}

class EngineFrameCommandCall {
  const EngineFrameCommandCall({
    required this.command,
    required this.compositionId,
    required this.layerId,
    required this.frameIndex,
  });

  final String command;
  final int compositionId;
  final int layerId;
  final int frameIndex;
}

class EngineDeleteRasterPayloadReferencesCall {
  const EngineDeleteRasterPayloadReferencesCall({required this.payloadId});

  final int payloadId;
}

class EngineExposureOptionsCall {
  const EngineExposureOptionsCall({
    required this.compositionId,
    required this.layerId,
    required this.creationMode,
    required this.fixedExposureLength,
    required this.preBehavior,
    required this.postBehavior,
  });

  final int compositionId;
  final int layerId;
  final EngineExposureCreationMode creationMode;
  final int fixedExposureLength;
  final EnginePrePostBehavior preBehavior;
  final EnginePrePostBehavior postBehavior;
}

class EngineOnionSkinSettingsCall {
  const EngineOnionSkinSettingsCall({
    required this.compositionId,
    required this.enabled,
    required this.previousCount,
    required this.nextCount,
    required this.colorMode,
    required this.opacityLevelsEnabled,
    required this.opacityStart,
    required this.opacityStep,
    required this.previousTintRgba,
    required this.nextTintRgba,
    required this.sampling,
  });

  final int compositionId;
  final bool enabled;
  final int previousCount;
  final int nextCount;
  final EngineOnionSkinColorMode colorMode;
  final bool opacityLevelsEnabled;
  final double opacityStart;
  final double opacityStep;
  final List<double> previousTintRgba;
  final List<double> nextTintRgba;
  final EngineOnionSkinSampling sampling;
}

class EngineSetActiveCompositionCall {
  const EngineSetActiveCompositionCall({required this.compositionId});

  final int compositionId;
}

class EngineRenameCompositionCall {
  const EngineRenameCompositionCall({
    required this.compositionId,
    required this.name,
  });

  final int compositionId;
  final String name;
}

class EngineSetDefaultCompositionCall {
  const EngineSetDefaultCompositionCall({required this.compositionId});

  final int compositionId;
}

class EngineDeleteCompositionCall {
  const EngineDeleteCompositionCall({required this.compositionId});

  final int compositionId;
}

class EngineCreateCompositionCall {
  const EngineCreateCompositionCall({
    required this.width,
    required this.height,
    required this.durationFrames,
  });

  final int width;
  final int height;
  final int durationFrames;
}

class EngineUpdateCompositionSettingsCall {
  const EngineUpdateCompositionSettingsCall({
    required this.compositionId,
    required this.settings,
  });

  final int compositionId;
  final EngineCompositionSettings settings;
}

class EngineImportMediaFileCall {
  const EngineImportMediaFileCall({
    required this.path,
    required this.compositionId,
  });

  final String path;
  final int compositionId;
}

class EngineImportMediaFolderCall {
  const EngineImportMediaFolderCall({
    required this.folderPath,
    required this.compositionId,
  });

  final String folderPath;
  final int compositionId;
}

class EngineCreateMediaLayerCall {
  const EngineCreateMediaLayerCall({
    required this.compositionId,
    required this.startFrame,
    required this.layerDurationFrames,
    required this.labelSlot,
    required this.name,
    required this.sourceType,
    required this.primaryUri,
    required this.displayName,
  });

  final int compositionId;
  final int startFrame;
  final int layerDurationFrames;
  final int labelSlot;
  final String? name;
  final EngineMediaSourceType sourceType;
  final String primaryUri;
  final String displayName;
}

class EngineCreateAudioLayerCall {
  const EngineCreateAudioLayerCall({
    required this.compositionId,
    required this.startFrame,
    required this.layerDurationFrames,
    required this.labelSlot,
    required this.name,
    required this.sourceId,
    required this.streamIndex,
    required this.sourceStartSample,
    required this.sourceLengthSamples,
    required this.gain,
    required this.pan,
    required this.muted,
    required this.solo,
    required this.displayName,
  });

  final int compositionId;
  final int startFrame;
  final int layerDurationFrames;
  final int labelSlot;
  final String? name;
  final int sourceId;
  final int streamIndex;
  final int sourceStartSample;
  final int sourceLengthSamples;
  final double gain;
  final double pan;
  final bool muted;
  final bool solo;
  final String displayName;
}

class EngineSetAudioLayerPropertiesCall {
  const EngineSetAudioLayerPropertiesCall({
    required this.compositionId,
    required this.layerId,
    required this.gain,
    required this.pan,
    required this.muted,
    required this.solo,
  });

  final int compositionId;
  final int layerId;
  final double gain;
  final double pan;
  final bool muted;
  final bool solo;
}

Future<void> pumpAnimationApp(
  WidgetTester tester, {
  ProviderContainer? container,
  bool projectReady = true,
  bool initialized = false,
  List<EngineResizeCall>? resizeCalls,
  List<EngineViewportCameraContextCall>? viewportCameraContextCalls,
  List<EngineViewportPanCall>? viewportPanCalls,
  List<EngineViewportZoomCall>? viewportZoomCalls,
  List<EngineViewportCommandCall>? viewportCommandCalls,
  List<EngineLayerSnapshot> timelineLayers = const [],
  Map<int, EngineRasterLayerTimelineSnapshot> rasterTimelines = const {},
  Map<int, List<EngineAnimatedPropertyGroupSnapshot>> animatedPropertyGroups =
      const {},
  List<EngineSetActiveLayerCall>? activeLayerCalls,
  List<EngineSetLayerVisibleCall>? visibilityCalls,
  List<EngineSetLayerLabelSlotCall>? labelCalls,
  Map<int, EngineLayerMaskStackSnapshot> maskStacksByTargetLayerId = const {},
  Map<int, EngineLayerEffectStackSnapshot> effectStacksByLayerId = const {},
  Map<String, EngineEffectPackageInfo> effectPackagesById = const {},
  List<EngineAssignLayerMaskCall>? assignLayerMaskCalls,
  List<EngineRemoveLayerMaskCall>? removeLayerMaskCalls,
  List<EngineSetLayerMaskEnabledCall>? setLayerMaskEnabledCalls,
  List<EngineSetLayerMaskInvertedCall>? setLayerMaskInvertedCalls,
  List<EngineSetLayerMaskModeCall>? setLayerMaskModeCalls,
  List<EngineSetLayerMaskOpacityCall>? setLayerMaskOpacityCalls,
  List<EngineSetLayerMaskFeatherCall>? setLayerMaskFeatherCalls,
  List<EngineTogglePropertyAnimationCall>? togglePropertyAnimationCalls,
  List<EngineSetPropertyKeyframeCall>? setPropertyKeyframeCalls,
  List<EngineCreateRasterLayerCall>? createRasterLayerCalls,
  List<EngineCreateCompositionLayerCall>? createCompositionLayerCalls,
  List<EnginePrecomposeLayersCall>? precomposeLayerCalls,
  List<EngineRenameLayerCall>? renameLayerCalls,
  List<EngineDeleteLayerCall>? deleteLayerCalls,
  List<EngineMoveLayerCall>? moveLayerCalls,
  List<EngineSetLayerFrameRangeCall>? layerFrameRangeCalls,
  List<EngineSetExposureFrameRangeCall>? exposureFrameRangeCalls,
  List<EngineSetActiveFrameCall>? activeFrameCalls,
  List<EnginePreviewFrameCall>? previewFrameCalls,
  List<bool>? frameDropPolicyCalls,
  List<EngineFrameCommandCall>? frameCommandCalls,
  List<EngineExposureOptionsCall>? exposureOptionsCalls,
  List<EngineOnionSkinSettingsCall>? onionSkinSettingsCalls,
  List<EnginePointerEvent>? pointerEvents,
  Object? layerQueryError,
  EngineProjectSnapshot? projectSnapshot,
  List<EngineSetActiveCompositionCall>? activeCompositionCalls,
  List<EngineRenameCompositionCall>? renameCompositionCalls,
  List<EngineSetDefaultCompositionCall>? defaultCompositionCalls,
  List<EngineDeleteCompositionCall>? deleteCompositionCalls,
  List<EngineCreateCompositionCall>? createCompositionCalls,
  List<EngineUpdateCompositionSettingsCall>? updateCompositionSettingsCalls,
  Future<void> Function()? onResizeOutput,
}) async {
  final Widget root = container == null
      ? ProviderScope(
          overrides: [
            readyEngineServiceOverride(
              projectReady: projectReady,
              initialized: initialized,
              resizeCalls: resizeCalls,
              viewportCameraContextCalls: viewportCameraContextCalls,
              viewportPanCalls: viewportPanCalls,
              viewportZoomCalls: viewportZoomCalls,
              viewportCommandCalls: viewportCommandCalls,
              timelineLayers: timelineLayers,
              rasterTimelines: rasterTimelines,
              animatedPropertyGroups: animatedPropertyGroups,
              activeLayerCalls: activeLayerCalls,
              visibilityCalls: visibilityCalls,
              labelCalls: labelCalls,
              maskStacksByTargetLayerId: maskStacksByTargetLayerId,
              effectStacksByLayerId: effectStacksByLayerId,
              effectPackagesById: effectPackagesById,
              assignLayerMaskCalls: assignLayerMaskCalls,
              removeLayerMaskCalls: removeLayerMaskCalls,
              setLayerMaskEnabledCalls: setLayerMaskEnabledCalls,
              setLayerMaskInvertedCalls: setLayerMaskInvertedCalls,
              setLayerMaskModeCalls: setLayerMaskModeCalls,
              setLayerMaskOpacityCalls: setLayerMaskOpacityCalls,
              setLayerMaskFeatherCalls: setLayerMaskFeatherCalls,
              togglePropertyAnimationCalls: togglePropertyAnimationCalls,
              setPropertyKeyframeCalls: setPropertyKeyframeCalls,
              createRasterLayerCalls: createRasterLayerCalls,
              createCompositionLayerCalls: createCompositionLayerCalls,
              precomposeLayerCalls: precomposeLayerCalls,
              renameLayerCalls: renameLayerCalls,
              deleteLayerCalls: deleteLayerCalls,
              moveLayerCalls: moveLayerCalls,
              layerFrameRangeCalls: layerFrameRangeCalls,
              exposureFrameRangeCalls: exposureFrameRangeCalls,
              activeFrameCalls: activeFrameCalls,
              previewFrameCalls: previewFrameCalls,
              frameDropPolicyCalls: frameDropPolicyCalls,
              frameCommandCalls: frameCommandCalls,
              exposureOptionsCalls: exposureOptionsCalls,
              onionSkinSettingsCalls: onionSkinSettingsCalls,
              pointerEvents: pointerEvents,
              layerQueryError: layerQueryError,
              projectSnapshot: projectSnapshot,
              activeCompositionCalls: activeCompositionCalls,
              renameCompositionCalls: renameCompositionCalls,
              defaultCompositionCalls: defaultCompositionCalls,
              deleteCompositionCalls: deleteCompositionCalls,
              createCompositionCalls: createCompositionCalls,
              updateCompositionSettingsCalls: updateCompositionSettingsCalls,
              onResizeOutput: onResizeOutput,
            ),
          ],
          child: const AnimationApp(),
        )
      : UncontrolledProviderScope(
          container: container,
          child: const AnimationApp(),
        );

  await tester.pumpWidget(root);
  await tester.pumpAndSettle();
}

class _HarnessEngineService extends EngineService {
  _HarnessEngineService({
    required this.projectReady,
    required this.initialized,
    required this.resizeCalls,
    required this.viewportCameraContextCalls,
    required this.viewportPanCalls,
    required this.viewportZoomCalls,
    required this.viewportCommandCalls,
    required this.viewportInteractionStateCalls,
    required this.transformOverlaySettingsCalls,
    required this.viewportTransformPickCalls,
    required this.viewportDebugStateOverride,
    required List<EngineLayerSnapshot> timelineLayers,
    required Map<int, EngineRasterLayerTimelineSnapshot> rasterTimelines,
    required Map<int, List<EngineAnimatedPropertyGroupSnapshot>>
    animatedPropertyGroups,
    required this.activeLayerCalls,
    required this.visibilityCalls,
    required this.labelCalls,
    required Map<int, EngineLayerMaskStackSnapshot> maskStacksByTargetLayerId,
    required Map<int, EngineLayerEffectStackSnapshot> effectStacksByLayerId,
    required Map<String, EngineEffectPackageInfo> effectPackagesById,
    required this.assignLayerMaskCalls,
    required this.removeLayerMaskCalls,
    required this.setLayerMaskEnabledCalls,
    required this.setLayerMaskInvertedCalls,
    required this.setLayerMaskModeCalls,
    required this.setLayerMaskOpacityCalls,
    required this.setLayerMaskFeatherCalls,
    required this.togglePropertyAnimationCalls,
    required this.setPropertyKeyframeCalls,
    required this.createRasterLayerCalls,
    required this.createCompositionLayerCalls,
    required this.precomposeLayerCalls,
    required this.renameLayerCalls,
    required this.deleteLayerCalls,
    required this.moveLayerCalls,
    required this.layerFrameRangeCalls,
    required this.exposureFrameRangeCalls,
    required this.activeFrameCalls,
    required this.previewFrameCalls,
    required this.frameDropPolicyCalls,
    required this.frameCommandCalls,
    required this.exposureOptionsCalls,
    required this.onionSkinSettingsCalls,
    required this.pointerEvents,
    required this.layerQueryError,
    required EngineProjectSnapshot? projectSnapshot,
    required this.activeCompositionCalls,
    required this.renameCompositionCalls,
    required this.defaultCompositionCalls,
    required this.deleteCompositionCalls,
    required this.createCompositionCalls,
    required this.updateCompositionSettingsCalls,
    required this.deleteRasterPayloadCalls,
    required this.rasterThumbnailRequests,
    required this.importMediaFileCalls,
    required this.importMediaFolderCalls,
    required this.createMediaLayerCalls,
    required this.createAudioLayerCalls,
    required this.setAudioLayerPropertiesCalls,
    required this.onViewportTransformPick,
    required this.onResizeOutput,
    required this.mediaExportCapabilities,
  }) : timelineLayers = List<EngineLayerSnapshot>.from(timelineLayers),
       rasterTimelineOverrides = Map<int, EngineRasterLayerTimelineSnapshot>.of(
         rasterTimelines,
       ),
       animatedPropertyGroupOverrides =
           <int, List<EngineAnimatedPropertyGroupSnapshot>>{
             for (final entry in animatedPropertyGroups.entries)
               entry.key:
                   List<EngineAnimatedPropertyGroupSnapshot>.unmodifiable(
                     entry.value,
                   ),
           },
       projectSnapshotOverride = projectSnapshot,
       activeLayerId = timelineLayers.isEmpty ? 0 : timelineLayers.first.id,
       nextLayerId = timelineLayers.isEmpty
           ? 100
           : timelineLayers
                     .map((layer) => layer.id)
                     .reduce((left, right) => left > right ? left : right) +
                 1,
       maskStacksByTargetLayerId = Map<int, EngineLayerMaskStackSnapshot>.of(
         maskStacksByTargetLayerId,
       ),
       effectStacksByLayerId = Map<int, EngineLayerEffectStackSnapshot>.of(
         effectStacksByLayerId,
       ),
       effectPackagesById = Map<String, EngineEffectPackageInfo>.of(
         effectPackagesById,
       ) {
    _syncMaskSummaryFlags();
    for (final layer in this.timelineLayers) {
      final key = _TransformOverrideKey(
        compositionId: layer.compositionId,
        layerId: layer.id,
        targetKind: EngineTransformTargetKind.layer,
        sourceInstanceId: 0,
      );
      transformOverrides[key] = _layerTransformOverrideFromLayer(layer);
    }
  }

  final bool projectReady;
  final bool initialized;
  final List<EngineResizeCall>? resizeCalls;
  final List<EngineViewportCameraContextCall>? viewportCameraContextCalls;
  final List<EngineViewportPanCall>? viewportPanCalls;
  final List<EngineViewportZoomCall>? viewportZoomCalls;
  final List<EngineViewportCommandCall>? viewportCommandCalls;
  final List<EngineViewportInteractionStateCall>? viewportInteractionStateCalls;
  final List<EngineTransformOverlaySettingsCall>? transformOverlaySettingsCalls;
  final List<EngineViewportTransformPickCall>? viewportTransformPickCalls;
  final EngineViewportDebugState viewportDebugStateOverride;
  final List<EngineSetActiveLayerCall>? activeLayerCalls;
  final List<EngineSetLayerVisibleCall>? visibilityCalls;
  final List<EngineSetLayerLabelSlotCall>? labelCalls;
  final List<EngineAssignLayerMaskCall>? assignLayerMaskCalls;
  final List<EngineRemoveLayerMaskCall>? removeLayerMaskCalls;
  final List<EngineSetLayerMaskEnabledCall>? setLayerMaskEnabledCalls;
  final List<EngineSetLayerMaskInvertedCall>? setLayerMaskInvertedCalls;
  final List<EngineSetLayerMaskModeCall>? setLayerMaskModeCalls;
  final List<EngineSetLayerMaskOpacityCall>? setLayerMaskOpacityCalls;
  final List<EngineSetLayerMaskFeatherCall>? setLayerMaskFeatherCalls;
  final List<EngineTogglePropertyAnimationCall>? togglePropertyAnimationCalls;
  final List<EngineSetPropertyKeyframeCall>? setPropertyKeyframeCalls;
  final List<EngineCreateRasterLayerCall>? createRasterLayerCalls;
  final List<EngineCreateCompositionLayerCall>? createCompositionLayerCalls;
  final List<EnginePrecomposeLayersCall>? precomposeLayerCalls;
  final List<EngineRenameLayerCall>? renameLayerCalls;
  final List<EngineDeleteLayerCall>? deleteLayerCalls;
  final List<EngineMoveLayerCall>? moveLayerCalls;
  final List<EngineSetLayerFrameRangeCall>? layerFrameRangeCalls;
  final List<EngineSetExposureFrameRangeCall>? exposureFrameRangeCalls;
  final List<EngineSetActiveFrameCall>? activeFrameCalls;
  final List<EnginePreviewFrameCall>? previewFrameCalls;
  final List<bool>? frameDropPolicyCalls;
  final List<EngineFrameCommandCall>? frameCommandCalls;
  final List<EngineExposureOptionsCall>? exposureOptionsCalls;
  final List<EngineOnionSkinSettingsCall>? onionSkinSettingsCalls;
  final List<EnginePointerEvent>? pointerEvents;
  final Object? layerQueryError;
  final EngineProjectSnapshot? projectSnapshotOverride;
  final List<EngineSetActiveCompositionCall>? activeCompositionCalls;
  final List<EngineRenameCompositionCall>? renameCompositionCalls;
  final List<EngineSetDefaultCompositionCall>? defaultCompositionCalls;
  final List<EngineDeleteCompositionCall>? deleteCompositionCalls;
  final List<EngineCreateCompositionCall>? createCompositionCalls;
  final List<EngineUpdateCompositionSettingsCall>?
  updateCompositionSettingsCalls;
  final List<EngineDeleteRasterPayloadReferencesCall>? deleteRasterPayloadCalls;
  final List<EngineRasterPayloadThumbnailRequest>? rasterThumbnailRequests;
  final List<EngineImportMediaFileCall>? importMediaFileCalls;
  final List<EngineImportMediaFolderCall>? importMediaFolderCalls;
  final List<EngineCreateMediaLayerCall>? createMediaLayerCalls;
  final List<EngineCreateAudioLayerCall>? createAudioLayerCalls;
  final List<EngineSetAudioLayerPropertiesCall>? setAudioLayerPropertiesCalls;
  final FutureOr<EngineViewportTransformPickResult?> Function(
    EngineViewportTransformPickCall call,
  )?
  onViewportTransformPick;
  final Future<void> Function()? onResizeOutput;
  final EngineMediaExportCapabilities mediaExportCapabilities;
  List<EngineLayerSnapshot> timelineLayers;
  final Map<int, EngineLayerMaskStackSnapshot> maskStacksByTargetLayerId;
  final Map<int, EngineLayerEffectStackSnapshot> effectStacksByLayerId;
  final Map<String, EngineEffectPackageInfo> effectPackagesById;
  final Map<int, EngineRasterLayerTimelineSnapshot> rasterTimelineOverrides;
  final Map<int, List<EngineAnimatedPropertyGroupSnapshot>>
  animatedPropertyGroupOverrides;
  EngineOnionSkinSettingsSnapshot onionSkin =
      defaultEngineDefaultsFixture.onionSkin;
  int activeLayerId;
  int activeFrame = 0;
  int nextLayerId;
  final Map<_TransformOverrideKey, EngineTransformOverride> transformOverrides =
      <_TransformOverrideKey, EngineTransformOverride>{};

  @override
  EngineState build() => EngineState(
    initialized: initialized,
    textureId: initialized ? 1 : -1,
    projectSnapshot: projectReady
        ? projectSnapshotOverride ?? defaultHarnessProjectSnapshot()
        : null,
    engineDefaults: initialized ? defaultHarnessEngineDefaults() : null,
    viewportDebugState: viewportDebugStateOverride,
  );

  @override
  Stream<EnginePresentationEvent> get presentationEvents =>
      const Stream<EnginePresentationEvent>.empty();

  @override
  Future<int> init(int width, int height) async {
    resizeCalls?.add(
      EngineResizeCall(width: width, height: height, init: true),
    );
    return -1;
  }

  @override
  Future<void> resizeOutput(int width, int height) async {
    resizeCalls?.add(
      EngineResizeCall(width: width, height: height, init: false),
    );
    await onResizeOutput?.call();
  }

  @override
  Future<EngineMediaExportCapabilities> getMediaExportCapabilities() async {
    return mediaExportCapabilities;
  }

  @override
  Future<void> setViewportCameraContext(
    EngineViewportCameraContext cameraContext,
  ) async {
    viewportCameraContextCalls?.add(
      EngineViewportCameraContextCall(context: cameraContext),
    );
  }

  @override
  Future<void> panViewportBy({
    required double outputDx,
    required double outputDy,
  }) async {
    viewportPanCalls?.add(
      EngineViewportPanCall(outputDx: outputDx, outputDy: outputDy),
    );
  }

  @override
  Future<void> zoomViewportAt({
    required double anchorOutputX,
    required double anchorOutputY,
    required double zoomFactor,
  }) async {
    viewportZoomCalls?.add(
      EngineViewportZoomCall(
        anchorOutputX: anchorOutputX,
        anchorOutputY: anchorOutputY,
        zoomFactor: zoomFactor,
      ),
    );
  }

  @override
  Future<void> resetViewportCamera() async {
    viewportCommandCalls?.add(
      const EngineViewportCommandCall(command: 'reset'),
    );
  }

  @override
  Future<void> setViewportActualSize() async {
    viewportCommandCalls?.add(
      const EngineViewportCommandCall(command: 'actualSize'),
    );
  }

  @override
  Future<void> setViewportSamplingMode(EngineViewportSamplingMode mode) async {
    viewportCommandCalls?.add(
      EngineViewportCommandCall(command: 'sampling:${mode.name}'),
    );
  }

  @override
  Future<EngineViewportDebugState> getViewportDebugState() async {
    return viewportDebugStateOverride;
  }

  @override
  Future<void> refreshViewportDebugState() async {}

  @override
  Future<void> setViewportInteractionState(
    EngineViewportInteractionState interactionState,
  ) async {
    viewportInteractionStateCalls?.add(
      EngineViewportInteractionStateCall(state: interactionState),
    );
  }

  @override
  Future<void> setTransformOverlaySettings(
    EngineTransformOverlaySettings settings,
  ) async {
    transformOverlaySettingsCalls?.add(
      EngineTransformOverlaySettingsCall(settings: settings),
    );
  }

  @override
  Future<EngineViewportTransformPickResult?> pickViewportTransformTarget({
    required double x,
    required double y,
  }) async {
    final call = EngineViewportTransformPickCall(
      coordinateSpace: EnginePointerCoordinateSpace.engineOutputPixels,
      x: x,
      y: y,
    );
    viewportTransformPickCalls?.add(call);
    final callback = onViewportTransformPick;
    if (callback == null) {
      return null;
    }
    return await callback(call);
  }

  @override
  Future<EngineTransformOverride> getTransform({
    required int compositionId,
    required int layerId,
    required EngineTransformTargetKind targetKind,
    required int sourceInstanceId,
  }) async {
    if (targetKind == EngineTransformTargetKind.sourceInstance) {
      final key = _TransformOverrideKey(
        compositionId: compositionId,
        layerId: layerId,
        targetKind: EngineTransformTargetKind.sourceInstance,
        sourceInstanceId: sourceInstanceId,
      );
      final override = transformOverrides[key];
      if (override != null) {
        return override;
      }
      return EngineTransformOverride(
        compositionId: compositionId,
        layerId: layerId,
        targetKind: EngineTransformTargetKind.sourceInstance,
        sourceInstanceId: sourceInstanceId,
        anchorX: 0,
        anchorY: 0,
        positionX: 0,
        positionY: 0,
        scaleX: 1,
        scaleY: 1,
        rotationRadians: 0,
      );
    }
    final layer = timelineLayers.firstWhere((entry) => entry.id == layerId);
    return transformOverrides[_TransformOverrideKey(
          compositionId: compositionId,
          layerId: layerId,
          targetKind: EngineTransformTargetKind.layer,
          sourceInstanceId: 0,
        )] ??
        _layerTransformOverrideFromLayer(layer);
  }

  @override
  Future<void> setTransform(EngineTransformOverride transform) async {
    final key = _TransformOverrideKey(
      compositionId: transform.compositionId,
      layerId: transform.layerId,
      targetKind: transform.targetKind,
      sourceInstanceId: transform.sourceInstanceId,
    );
    transformOverrides[key] = transform;
    if (transform.targetKind != EngineTransformTargetKind.layer) {
      return;
    }
    await setLayerProperties(
      compositionId: transform.compositionId,
      layerId: transform.layerId,
      positionX: transform.positionX,
      positionY: transform.positionY,
      scaleX: transform.scaleX,
      scaleY: transform.scaleY,
      rotationDegrees: transform.rotationRadians * 180 / 3.141592653589793,
      anchorX: transform.anchorX,
      anchorY: transform.anchorY,
      opacity: timelineLayers
          .firstWhere((entry) => entry.id == transform.layerId)
          .opacity,
    );
  }

  @override
  Future<void> resetTransform({
    required int compositionId,
    required int layerId,
    required EngineTransformTargetKind targetKind,
    required int sourceInstanceId,
  }) async {
    final key = _TransformOverrideKey(
      compositionId: compositionId,
      layerId: layerId,
      targetKind: targetKind,
      sourceInstanceId: sourceInstanceId,
    );
    transformOverrides.remove(key);
    if (targetKind != EngineTransformTargetKind.layer) {
      return;
    }
    final layer = timelineLayers.firstWhere((entry) => entry.id == layerId);
    await setLayerProperties(
      compositionId: compositionId,
      layerId: layerId,
      positionX: 0,
      positionY: 0,
      scaleX: 1,
      scaleY: 1,
      rotationDegrees: 0,
      anchorX: layer.anchorX,
      anchorY: layer.anchorY,
      opacity: layer.opacity,
    );
  }

  @override
  Future<void> setActiveComposition(int compositionId) async {
    activeCompositionCalls?.add(
      EngineSetActiveCompositionCall(compositionId: compositionId),
    );
    final snapshot = state.projectSnapshot;
    if (snapshot == null) {
      return;
    }
    state = state.copyWith(
      projectSnapshot: () =>
          _copyProjectSnapshot(snapshot, activeCompositionId: compositionId),
    );
  }

  @override
  Future<EngineProjectSnapshot> getProjectSnapshot() async {
    final snapshot = state.projectSnapshot;
    if (snapshot == null) {
      throw StateError('No active project.');
    }
    return snapshot;
  }

  @override
  Future<void> renameComposition({
    required int compositionId,
    required String name,
  }) async {
    renameCompositionCalls?.add(
      EngineRenameCompositionCall(compositionId: compositionId, name: name),
    );
    final snapshot = state.projectSnapshot;
    if (snapshot == null) {
      return;
    }
    state = state.copyWith(
      projectSnapshot: () => _copyProjectSnapshot(
        snapshot,
        compositions: [
          for (final composition in snapshot.compositions)
            if (composition.id == compositionId)
              _copyComposition(composition, name: name)
            else
              composition,
        ],
      ),
    );
  }

  @override
  Future<void> setDefaultComposition(int compositionId) async {
    defaultCompositionCalls?.add(
      EngineSetDefaultCompositionCall(compositionId: compositionId),
    );
    final snapshot = state.projectSnapshot;
    if (snapshot == null) {
      return;
    }
    state = state.copyWith(
      projectSnapshot: () =>
          _copyProjectSnapshot(snapshot, defaultCompositionId: compositionId),
    );
  }

  @override
  Future<void> deleteComposition(int compositionId) async {
    deleteCompositionCalls?.add(
      EngineDeleteCompositionCall(compositionId: compositionId),
    );
    final snapshot = state.projectSnapshot;
    if (snapshot == null ||
        snapshot.defaultCompositionId == compositionId ||
        !snapshot.compositions.any(
          (composition) => composition.id == compositionId,
        )) {
      return;
    }
    final nextActiveCompositionId =
        snapshot.activeCompositionId == compositionId
        ? snapshot.defaultCompositionId
        : snapshot.activeCompositionId;
    state = state.copyWith(
      projectSnapshot: () => _copyProjectSnapshot(
        snapshot,
        activeCompositionId: nextActiveCompositionId,
        compositions: [
          for (final composition in snapshot.compositions)
            if (composition.id != compositionId) composition,
        ],
      ),
    );
  }

  @override
  Future<Uint8List> deleteCompositionForUndo(int compositionId) async {
    deleteCompositionCalls?.add(
      EngineDeleteCompositionCall(compositionId: compositionId),
    );
    final snapshot = state.projectSnapshot;
    if (snapshot == null ||
        snapshot.defaultCompositionId == compositionId ||
        !snapshot.compositions.any(
          (composition) => composition.id == compositionId,
        )) {
      return Uint8List(0);
    }
    final nextActiveCompositionId =
        snapshot.activeCompositionId == compositionId
        ? snapshot.defaultCompositionId
        : snapshot.activeCompositionId;
    state = state.copyWith(
      projectSnapshot: () => _copyProjectSnapshot(
        snapshot,
        activeCompositionId: nextActiveCompositionId,
        compositions: [
          for (final composition in snapshot.compositions)
            if (composition.id != compositionId) composition,
        ],
      ),
    );
    return Uint8List.fromList([compositionId & 0xff]);
  }

  @override
  Future<int> createComposition(EngineCompositionSettings settings) async {
    createCompositionCalls?.add(
      EngineCreateCompositionCall(
        width: settings.width,
        height: settings.height,
        durationFrames: settings.durationFrames,
      ),
    );
    final snapshot = state.projectSnapshot;
    if (snapshot == null) {
      throw StateError('No active project.');
    }
    final nextId =
        snapshot.compositions
            .map((composition) => composition.id)
            .reduce((left, right) => left > right ? left : right) +
        1;
    state = state.copyWith(
      projectSnapshot: () => _copyProjectSnapshot(
        snapshot,
        compositions: [
          ...snapshot.compositions,
          EngineCompositionSnapshot(
            id: nextId,
            name: 'Composition $nextId',
            width: settings.width,
            height: settings.height,
            fpsNumerator: settings.fpsNumerator,
            fpsDenominator: settings.fpsDenominator,
            durationFrames: settings.durationFrames,
            backgroundR: settings.backgroundR,
            backgroundG: settings.backgroundG,
            backgroundB: settings.backgroundB,
            backgroundA: settings.backgroundA,
          ),
        ],
      ),
    );
    return nextId;
  }

  @override
  Future<void> updateCompositionSettings({
    required int compositionId,
    required EngineCompositionSettings settings,
  }) async {
    updateCompositionSettingsCalls?.add(
      EngineUpdateCompositionSettingsCall(
        compositionId: compositionId,
        settings: settings,
      ),
    );
    final snapshot = state.projectSnapshot;
    if (snapshot == null) {
      return;
    }
    state = state.copyWith(
      projectSnapshot: () => _copyProjectSnapshot(
        snapshot,
        compositions: [
          for (final composition in snapshot.compositions)
            if (composition.id == compositionId)
              _copyComposition(composition, settings: settings)
            else
              composition,
        ],
      ),
    );
  }

  @override
  Future<List<EngineImportedMediaSource>> importMediaFile({
    required String path,
    int compositionId = 0,
  }) async {
    importMediaFileCalls?.add(
      EngineImportMediaFileCall(path: path, compositionId: compositionId),
    );
    final fileName = path.split(RegExp(r'[\\/]')).last;
    final extension = fileName.contains('.')
        ? fileName.split('.').last.toLowerCase()
        : '';
    final isVideo = const <String>{
      'mp4',
      'mov',
      'mkv',
      'avi',
      'webm',
      'm4v',
    }.contains(extension);
    final isAudio = const <String>{
      'aac',
      'flac',
      'm4a',
      'mp3',
      'ogg',
      'opus',
      'wav',
      'wma',
    }.contains(extension);
    final isSequence = _looksLikeSequencePath(path);
    final imported = <EngineImportedMediaSource>[
      if (isVideo || isSequence || !isAudio)
        EngineImportedMediaSource(
          sourceId: 1,
          sourceType: isVideo
              ? EngineMediaSourceType.video
              : isSequence
              ? EngineMediaSourceType.imageSequence
              : EngineMediaSourceType.staticImage,
          timingMode: isVideo
              ? EngineMediaTimingMode.preserveSourceTiming
              : EngineMediaTimingMode.useCompositionFps,
          alphaMode: EngineMediaAlphaMode.straight,
          hasVideo: isVideo,
          hasAudio: isVideo,
          canCreateMediaLayer: true,
          canCreateAudioLayer: isVideo,
          audioStreamIndex: isVideo ? 1 : 0,
          audioSampleRate: isVideo ? 48000 : 0,
          audioChannelCount: isVideo ? 2 : 0,
          streamIndex: 0,
          width: 1920,
          height: 1080,
          sourceFpsNumerator: isVideo ? 24 : 0,
          sourceFpsDenominator: 1,
          interpretFpsNumerator: isVideo ? 0 : 24,
          interpretFpsDenominator: 1,
          durationFrames: isVideo ? 120 : 1,
          defaultLayerDurationFrames: isVideo ? 120 : 1,
          sourceInFrame: 0,
          sourceOutFrameExclusive: isVideo ? 120 : 1,
          sourceInSeconds: 0,
          sourceOutSeconds: isVideo ? 5 : 0,
          audioDurationSeconds: isVideo ? 5 : 0,
          playbackRate: 1,
          sourceRevision: 1,
          primaryUri: 'file:///$path',
          displayName: fileName,
          sequencePattern: '',
          sequenceEntries: const <String>[],
        ),
      if (isAudio && !isVideo)
        EngineImportedMediaSource(
          sourceId: 1,
          sourceType: EngineMediaSourceType.audio,
          timingMode: EngineMediaTimingMode.preserveSourceTiming,
          alphaMode: EngineMediaAlphaMode.straight,
          hasVideo: false,
          hasAudio: true,
          canCreateMediaLayer: false,
          canCreateAudioLayer: true,
          audioStreamIndex: 1,
          audioSampleRate: 48000,
          audioChannelCount: 2,
          streamIndex: 1,
          width: 0,
          height: 0,
          sourceFpsNumerator: 0,
          sourceFpsDenominator: 1,
          interpretFpsNumerator: 0,
          interpretFpsDenominator: 1,
          durationFrames: 120,
          defaultLayerDurationFrames: 120,
          sourceInFrame: 0,
          sourceOutFrameExclusive: 120,
          sourceInSeconds: 0,
          sourceOutSeconds: 5,
          audioDurationSeconds: 5,
          playbackRate: 1,
          sourceRevision: 1,
          primaryUri: 'file:///$path',
          displayName: fileName,
          sequencePattern: '',
          sequenceEntries: const <String>[],
        ),
    ];
    final snapshot = state.projectSnapshot;
    if (snapshot != null) {
      state = state.copyWith(
        projectSnapshot: () => _copyProjectSnapshot(
          snapshot,
          importedMedia: _appendImportedMedia(snapshot.importedMedia, imported),
        ),
      );
    }
    return imported;
  }

  @override
  Future<EngineMediaImportProbe> probeMediaImportFile({
    required String path,
    int compositionId = 0,
  }) async {
    final fileName = path.split(RegExp(r'[\\/]')).last;
    final extension = fileName.contains('.')
        ? fileName.split('.').last.toLowerCase()
        : '';
    final isVideo = const <String>{
      'mp4',
      'mov',
      'mkv',
      'avi',
      'webm',
      'm4v',
    }.contains(extension);
    final isAudio = const <String>{
      'aac',
      'flac',
      'm4a',
      'mp3',
      'ogg',
      'opus',
      'wav',
      'wma',
    }.contains(extension);
    final isSequence = _looksLikeSequencePath(path);
    return EngineMediaImportProbe(
      kind: isVideo
          ? EngineMediaImportProbeKind.video
          : isAudio
          ? EngineMediaImportProbeKind.audio
          : isSequence
          ? EngineMediaImportProbeKind.imageSequence
          : EngineMediaImportProbeKind.staticImage,
      displayName: fileName,
      sequenceCount: isSequence ? 1 : 0,
      width: isAudio ? 0 : 1920,
      height: isAudio ? 0 : 1080,
    );
  }

  @override
  Future<List<EngineImportedMediaSource>> importMediaFolder({
    required String folderPath,
    int compositionId = 0,
  }) async {
    importMediaFolderCalls?.add(
      EngineImportMediaFolderCall(
        folderPath: folderPath,
        compositionId: compositionId,
      ),
    );
    final folderName = folderPath.split(RegExp(r'[\\/]')).last;
    final imported = <EngineImportedMediaSource>[
      EngineImportedMediaSource(
        sourceId: 1,
        sourceType: EngineMediaSourceType.imageSequence,
        timingMode: EngineMediaTimingMode.useCompositionFps,
        alphaMode: EngineMediaAlphaMode.straight,
        hasVideo: false,
        hasAudio: false,
        canCreateMediaLayer: true,
        canCreateAudioLayer: false,
        audioSampleRate: 0,
        audioChannelCount: 0,
        streamIndex: 0,
        width: 1280,
        height: 720,
        sourceFpsNumerator: 0,
        sourceFpsDenominator: 1,
        interpretFpsNumerator: 24,
        interpretFpsDenominator: 1,
        durationFrames: 24,
        defaultLayerDurationFrames: 24,
        sourceInFrame: 0,
        sourceOutFrameExclusive: 24,
        sourceInSeconds: 0,
        sourceOutSeconds: 1,
        audioDurationSeconds: 0,
        playbackRate: 1,
        sourceRevision: 1,
        primaryUri: 'file:///$folderPath/shot_0001.png',
        displayName: '$folderName/shot_%04d.png',
        sequencePattern: 'shot_%04d.png',
        sequenceEntries: List<String>.unmodifiable(<String>[
          for (var index = 1; index <= 24; index += 1)
            'file:///$folderPath/shot_${index.toString().padLeft(4, '0')}.png',
        ]),
      ),
    ];
    final snapshot = state.projectSnapshot;
    if (snapshot != null) {
      state = state.copyWith(
        projectSnapshot: () => _copyProjectSnapshot(
          snapshot,
          importedMedia: _appendImportedMedia(snapshot.importedMedia, imported),
        ),
      );
    }
    return imported;
  }

  @override
  Future<EngineMediaImportProbe> probeMediaImportFolder({
    required String folderPath,
    int compositionId = 0,
  }) async {
    final folderName = folderPath.split(RegExp(r'[\\/]')).last;
    return EngineMediaImportProbe(
      kind: EngineMediaImportProbeKind.folderSequences,
      displayName: folderName,
      sequenceCount: 1,
      width: 1280,
      height: 720,
    );
  }

  @override
  Future<void> removeImportedMedia({
    required EngineImportedMediaSource importedMedia,
    bool matchSourceType = true,
  }) async {
    _removeImportedMediaWhere(
      (sourceType, primaryUri, sequencePattern) =>
          primaryUri == importedMedia.primaryUri &&
          (!matchSourceType || sourceType == importedMedia.sourceType) &&
          (importedMedia.sequencePattern.isEmpty ||
              sequencePattern == importedMedia.sequencePattern),
    );
  }

  @override
  Future<void> removeImportedMediaByUri({required String primaryUri}) async {
    _removeImportedMediaWhere((_, uri, _) => uri == primaryUri);
  }

  void _removeImportedMediaWhere(
    bool Function(
      EngineMediaSourceType sourceType,
      String primaryUri,
      String sequencePattern,
    )
    matches,
  ) {
    final snapshot = state.projectSnapshot;
    if (snapshot != null) {
      state = state.copyWith(
        projectSnapshot: () => _copyProjectSnapshot(
          snapshot,
          importedMedia: [
            for (final imported in snapshot.importedMedia)
              if (!matches(
                imported.sourceType,
                imported.primaryUri,
                imported.sequencePattern,
              ))
                imported,
          ],
          missingMediaLayers: [
            for (final missing in snapshot.missingMediaLayers)
              if (!matches(
                EngineMediaSourceType.staticImage,
                missing.sourceUri,
                '',
              ))
                missing,
          ],
        ),
      );
    }
    timelineLayers = [
      for (final layer in timelineLayers)
        if (layer.kind != EngineLayerKind.media &&
            layer.kind != EngineLayerKind.audio)
          layer,
    ];
  }

  @override
  Future<int> createMediaLayer({
    required int compositionId,
    required EngineImportedMediaSource importedMedia,
    required int startFrame,
    int? layerDurationFrames,
    int labelSlot = 0,
    String? name,
  }) async {
    createMediaLayerCalls?.add(
      EngineCreateMediaLayerCall(
        compositionId: compositionId,
        startFrame: startFrame,
        layerDurationFrames:
            layerDurationFrames ?? importedMedia.resolvedLayerDurationFrames,
        labelSlot: labelSlot,
        name: name,
        sourceType: importedMedia.sourceType,
        primaryUri: importedMedia.primaryUri,
        displayName: importedMedia.displayName,
      ),
    );
    final layerId = nextLayerId++;
    final snapshot = state.projectSnapshot;
    final composition = snapshot?.compositions.firstWhere(
      (entry) => entry.id == compositionId,
      orElse: () => snapshot.compositions.first,
    );
    final compositionDuration = composition?.durationFrames ?? 1;
    final duration =
        layerDurationFrames ??
        _defaultMediaLayerDurationForComposition(importedMedia, composition);
    final resolvedDuration = duration > compositionDuration
        ? compositionDuration
        : duration;
    final endFrameExclusive = startFrame + resolvedDuration;
    timelineLayers = _normalizeLayerOrders([
      ...timelineLayers,
      EngineLayerSnapshot(
        compositionId: compositionId,
        id: layerId,
        order: timelineLayers.length,
        kind: EngineLayerKind.media,
        name: name?.trim().isNotEmpty == true
            ? name!.trim()
            : importedMedia.displayName,
        labelSlot: labelSlot,
        visible: true,
        fxCount: 0,
        sourceCompositionId: 0,
        startFrame: startFrame,
        endFrameExclusive: endFrameExclusive,
        mediaSourceType: importedMedia.sourceType,
        mediaWidth: importedMedia.width,
        mediaHeight: importedMedia.height,
        mediaDurationFrames: importedMedia.durationFrames,
        mediaFpsNumerator: importedMedia.sourceFpsNumerator,
        mediaFpsDenominator: importedMedia.sourceFpsDenominator,
        mediaResolved: true,
      ),
    ]);
    activeLayerId = layerId;
    return layerId;
  }

  @override
  Future<int> createAudioLayer({
    required int compositionId,
    required EngineImportedMediaSource importedMedia,
    required int startFrame,
    int? layerDurationFrames,
    int labelSlot = 0,
    int sourceStartSample = 0,
    int sourceLengthSamples = 0,
    double gain = 1.0,
    double pan = 0.0,
    bool muted = false,
    bool solo = false,
    String? name,
  }) async {
    createAudioLayerCalls?.add(
      EngineCreateAudioLayerCall(
        compositionId: compositionId,
        startFrame: startFrame,
        layerDurationFrames:
            layerDurationFrames ?? importedMedia.resolvedLayerDurationFrames,
        labelSlot: labelSlot,
        name: name,
        sourceId: importedMedia.sourceId,
        streamIndex: importedMedia.audioStreamIndex,
        sourceStartSample: sourceStartSample,
        sourceLengthSamples: sourceLengthSamples,
        gain: gain,
        pan: pan,
        muted: muted,
        solo: solo,
        displayName: importedMedia.displayName,
      ),
    );
    final layerId = nextLayerId++;
    final snapshot = state.projectSnapshot;
    final composition = snapshot?.compositions.firstWhere(
      (entry) => entry.id == compositionId,
      orElse: () => snapshot.compositions.first,
    );
    final compositionDuration = composition?.durationFrames ?? 1;
    final duration =
        layerDurationFrames ??
        _defaultMediaLayerDurationForComposition(importedMedia, composition);
    final resolvedDuration = duration > compositionDuration
        ? compositionDuration
        : duration;
    final endFrameExclusive = startFrame + resolvedDuration;
    timelineLayers = _normalizeLayerOrders([
      ...timelineLayers,
      EngineLayerSnapshot(
        compositionId: compositionId,
        id: layerId,
        order: timelineLayers.length,
        kind: EngineLayerKind.audio,
        name: name?.trim().isNotEmpty == true
            ? name!.trim()
            : importedMedia.displayName,
        labelSlot: labelSlot,
        visible: true,
        fxCount: 0,
        sourceCompositionId: 0,
        startFrame: startFrame,
        endFrameExclusive: endFrameExclusive,
        audioSourceId: importedMedia.sourceId,
        audioStreamIndex: importedMedia.audioStreamIndex,
        audioSourceStartSample: sourceStartSample,
        audioSourceLengthSamples: sourceLengthSamples,
        audioGain: gain,
        audioPan: pan,
        audioMuted: muted,
        audioSolo: solo,
      ),
    ]);
    activeLayerId = layerId;
    return layerId;
  }

  @override
  Future<EngineCompositionLayerList> getCompositionLayers(
    int compositionId,
  ) async {
    final error = layerQueryError;
    if (error != null) {
      throw error;
    }
    final layers = [
      for (final layer in timelineLayers)
        if (layer.compositionId == compositionId) layer,
    ];
    final localActiveLayerId = layers.any((layer) => layer.id == activeLayerId)
        ? activeLayerId
        : 0;
    return EngineCompositionLayerList(
      compositionId: compositionId,
      activeLayerId: localActiveLayerId,
      layers: layers,
    );
  }

  @override
  Future<EngineLayerMaskStackSnapshot> getLayerMaskStack(
    int compositionId,
    int layerId,
  ) async {
    final error = layerQueryError;
    if (error != null) {
      throw error;
    }
    return maskStacksByTargetLayerId[layerId] ??
        EngineLayerMaskStackSnapshot(
          compositionId: compositionId,
          targetLayerId: layerId,
          slots: const [],
        );
  }

  @override
  Future<EngineLayerEffectStackSnapshot> getLayerEffectStack({
    required int compositionId,
    required int layerId,
  }) async {
    return effectStacksByLayerId[layerId] ??
        EngineLayerEffectStackSnapshot(
          compositionId: compositionId,
          layerId: layerId,
          effects: const [],
        );
  }

  @override
  Future<List<EngineEffectPackageInfo>> getEffectPackageList() async {
    return List.unmodifiable(effectPackagesById.values);
  }

  @override
  Future<EngineCompositionTimelineSnapshot> getCompositionTimeline(
    int compositionId,
  ) async {
    final snapshot = state.projectSnapshot ?? defaultHarnessProjectSnapshot();
    final composition = snapshot.compositions.firstWhere(
      (composition) => composition.id == compositionId,
      orElse: () => snapshot.compositions.first,
    );
    final rasterLayers = [
      for (final layer in timelineLayers)
        if (layer.compositionId == compositionId &&
            layer.kind == EngineLayerKind.raster)
          rasterTimelineOverrides[layer.id] ??
              _defaultRasterTimeline(layer, composition.durationFrames),
    ];
    return EngineCompositionTimelineSnapshot(
      compositionId: compositionId,
      activeLayerId: activeLayerId,
      activeFrame: activeFrame,
      durationFrames: composition.durationFrames,
      fpsNumerator: composition.fpsNumerator,
      fpsDenominator: composition.fpsDenominator,
      onionSkin: onionSkin,
      rasterLayers: rasterLayers,
      animatedPropertyGroups: [
        for (final layer in timelineLayers)
          if (layer.compositionId == compositionId)
            ...?animatedPropertyGroupOverrides[layer.id],
      ],
    );
  }

  @override
  Future<EngineFrameLibrarySnapshot> getProjectFrameLibrary() async {
    final snapshot = state.projectSnapshot ?? defaultHarnessProjectSnapshot();
    final layersByCompositionId = <int, EngineCompositionLayerList>{};
    final timelinesByCompositionId = <int, EngineCompositionTimelineSnapshot>{};
    for (final composition in snapshot.compositions) {
      layersByCompositionId[composition.id] = await getCompositionLayers(
        composition.id,
      );
      timelinesByCompositionId[composition.id] = await getCompositionTimeline(
        composition.id,
      );
    }
    final payloadIds = <int>{};
    for (final timeline in timelinesByCompositionId.values) {
      for (final raster in timeline.rasterLayers) {
        for (final exposure in raster.exposures) {
          if (!exposure.isBlank) {
            payloadIds.add(exposure.drawingId);
          }
        }
      }
    }
    return EngineFrameLibrarySnapshot.build(
      project: snapshot,
      payloads: [
        for (final payloadId in payloadIds)
          EngineFrameLibraryPayload(payloadId: payloadId, width: 1, height: 1),
      ],
      layersByCompositionId: layersByCompositionId,
      timelinesByCompositionId: timelinesByCompositionId,
    );
  }

  @override
  Future<void> setActiveLayer({
    required int compositionId,
    required int layerId,
  }) async {
    activeLayerCalls?.add(
      EngineSetActiveLayerCall(compositionId: compositionId, layerId: layerId),
    );
    activeLayerId = layerId;
  }

  @override
  Future<void> setActiveFrame({
    required int compositionId,
    required int frameIndex,
  }) async {
    activeFrameCalls?.add(
      EngineSetActiveFrameCall(
        compositionId: compositionId,
        frameIndex: frameIndex,
      ),
    );
    activeFrame = frameIndex;
  }

  @override
  Future<void> requestPreviewFrame({
    required int compositionId,
    required int frameIndex,
    required int generation,
  }) async {
    previewFrameCalls?.add(
      EnginePreviewFrameCall(
        compositionId: compositionId,
        frameIndex: frameIndex,
        generation: generation,
      ),
    );
    activeFrame = frameIndex;
  }

  @override
  Future<void> setPreviewFrameDropPolicy({required bool allowFrameDrop}) async {
    frameDropPolicyCalls?.add(allowFrameDrop);
  }

  @override
  Future<Uint8List> createBlankFrameForUndo({
    required int compositionId,
    required int layerId,
    required int frameIndex,
  }) async {
    _recordFrameCommand('createBlankFrame', compositionId, layerId, frameIndex);
    _insertHarnessExposure(
      compositionId: compositionId,
      layerId: layerId,
      frameIndex: frameIndex,
      drawingId: layerId,
    );
    return Uint8List.fromList([1, compositionId, layerId, frameIndex]);
  }

  @override
  Future<Uint8List> duplicateDrawingForUndo({
    required int compositionId,
    required int layerId,
    required int frameIndex,
  }) async {
    _recordFrameCommand('duplicateDrawing', compositionId, layerId, frameIndex);
    return Uint8List.fromList([2, compositionId, layerId, frameIndex]);
  }

  @override
  Future<void> createFrameReference({
    required int compositionId,
    required int layerId,
    required int frameIndex,
    required int payloadId,
  }) async {
    _recordFrameCommand(
      'createFrameReference',
      compositionId,
      layerId,
      frameIndex,
    );
  }

  static bool _looksLikeSequencePath(String path) {
    final fileName = path.split(RegExp(r'[\\/]')).last;
    final baseName = fileName.contains('.')
        ? fileName.substring(0, fileName.lastIndexOf('.'))
        : fileName;
    return RegExp(r'_?\d{2,}$').hasMatch(baseName);
  }

  void _recordFrameCommand(
    String command,
    int compositionId,
    int layerId,
    int frameIndex,
  ) {
    frameCommandCalls?.add(
      EngineFrameCommandCall(
        command: command,
        compositionId: compositionId,
        layerId: layerId,
        frameIndex: frameIndex,
      ),
    );
  }

  void _insertHarnessExposure({
    required int compositionId,
    required int layerId,
    required int frameIndex,
    required int drawingId,
  }) {
    final layer = timelineLayers.where(
      (entry) => entry.compositionId == compositionId && entry.id == layerId,
    );
    if (layer.isEmpty) {
      return;
    }
    final snapshot = state.projectSnapshot ?? defaultHarnessProjectSnapshot();
    final composition = snapshot.compositions.firstWhere(
      (entry) => entry.id == compositionId,
      orElse: () => snapshot.compositions.first,
    );
    final current =
        rasterTimelineOverrides[layerId] ??
        _defaultRasterTimeline(layer.first, composition.durationFrames);
    final remaining = composition.durationFrames - frameIndex;
    if (remaining <= 0) {
      return;
    }
    final length = (switch (current.creationMode) {
      EngineExposureCreationMode.fixedExposure => current.fixedExposureLength,
      EngineExposureCreationMode.holdUntilNext => remaining,
      EngineExposureCreationMode.singleFrame ||
      EngineExposureCreationMode.shiftReplace => 1,
    }).clamp(1, remaining).toInt();
    rasterTimelineOverrides[layerId] = EngineRasterLayerTimelineSnapshot(
      compositionId: compositionId,
      layerId: layerId,
      creationMode: current.creationMode,
      fixedExposureLength: current.fixedExposureLength,
      preBehavior: current.preBehavior,
      postBehavior: current.postBehavior,
      exposures: [
        ...current.exposures.where(
          (entry) =>
              frameIndex < entry.start ||
              frameIndex >= entry.start + entry.length,
        ),
        EngineExposureSpanSnapshot(
          compositionId: compositionId,
          layerId: layerId,
          start: frameIndex,
          length: length,
          drawingId: drawingId,
          isBlank: false,
        ),
      ]..sort((left, right) => left.start.compareTo(right.start)),
    );
  }

  @override
  Future<void> setPaintLayerExposureOptions({
    required int compositionId,
    required int layerId,
    required EngineExposureCreationMode creationMode,
    required int fixedExposureLength,
    required EnginePrePostBehavior preBehavior,
    required EnginePrePostBehavior postBehavior,
  }) async {
    exposureOptionsCalls?.add(
      EngineExposureOptionsCall(
        compositionId: compositionId,
        layerId: layerId,
        creationMode: creationMode,
        fixedExposureLength: fixedExposureLength,
        preBehavior: preBehavior,
        postBehavior: postBehavior,
      ),
    );
    final layer = timelineLayers.where(
      (entry) => entry.compositionId == compositionId && entry.id == layerId,
    );
    if (layer.isEmpty) {
      return;
    }
    final snapshot = state.projectSnapshot ?? defaultHarnessProjectSnapshot();
    final composition = snapshot.compositions.firstWhere(
      (entry) => entry.id == compositionId,
      orElse: () => snapshot.compositions.first,
    );
    final current =
        rasterTimelineOverrides[layerId] ??
        _defaultRasterTimeline(layer.first, composition.durationFrames);
    rasterTimelineOverrides[layerId] = EngineRasterLayerTimelineSnapshot(
      compositionId: compositionId,
      layerId: layerId,
      creationMode: creationMode,
      fixedExposureLength: fixedExposureLength,
      preBehavior: preBehavior,
      postBehavior: postBehavior,
      exposures: current.exposures,
    );
  }

  @override
  Future<void> setOnionSkinSettings({
    required int compositionId,
    required bool enabled,
    required int previousCount,
    required int nextCount,
    required EngineOnionSkinColorMode colorMode,
    required bool opacityLevelsEnabled,
    required double opacityStart,
    required double opacityStep,
    required List<double> previousTintRgba,
    required List<double> nextTintRgba,
    required EngineOnionSkinSampling sampling,
  }) async {
    onionSkinSettingsCalls?.add(
      EngineOnionSkinSettingsCall(
        compositionId: compositionId,
        enabled: enabled,
        previousCount: previousCount,
        nextCount: nextCount,
        colorMode: colorMode,
        opacityLevelsEnabled: opacityLevelsEnabled,
        opacityStart: opacityStart,
        opacityStep: opacityStep,
        previousTintRgba: previousTintRgba,
        nextTintRgba: nextTintRgba,
        sampling: sampling,
      ),
    );
    onionSkin = EngineOnionSkinSettingsSnapshot(
      enabled: enabled,
      previousCount: previousCount,
      nextCount: nextCount,
      colorMode: colorMode,
      opacityLevelsEnabled: opacityLevelsEnabled,
      opacityStart: opacityStart,
      opacityStep: opacityStep,
      previousTintRgba: previousTintRgba,
      nextTintRgba: nextTintRgba,
      sampling: sampling,
    );
  }

  @override
  Future<void> setLayerVisible({
    required int compositionId,
    required int layerId,
    required bool visible,
  }) async {
    visibilityCalls?.add(
      EngineSetLayerVisibleCall(
        compositionId: compositionId,
        layerId: layerId,
        visible: visible,
      ),
    );
    timelineLayers = [
      for (final layer in timelineLayers)
        if (layer.id == layerId) _copyLayer(layer, visible: visible) else layer,
    ];
  }

  @override
  Future<void> setLayerLabelSlot({
    required int compositionId,
    required int layerId,
    required int labelSlot,
  }) async {
    labelCalls?.add(
      EngineSetLayerLabelSlotCall(
        compositionId: compositionId,
        layerId: layerId,
        labelSlot: labelSlot,
      ),
    );
    timelineLayers = [
      for (final layer in timelineLayers)
        if (layer.id == layerId)
          _copyLayer(layer, labelSlot: labelSlot)
        else
          layer,
    ];
  }

  @override
  Future<void> assignLayerMask({
    required int compositionId,
    required int targetLayerId,
    required int sourceLayerId,
    int? slotId,
  }) async {
    assignLayerMaskCalls?.add(
      EngineAssignLayerMaskCall(
        compositionId: compositionId,
        targetLayerId: targetLayerId,
        sourceLayerId: sourceLayerId,
        slotId: slotId,
      ),
    );
    final current =
        maskStacksByTargetLayerId[targetLayerId] ??
        EngineLayerMaskStackSnapshot(
          compositionId: compositionId,
          targetLayerId: targetLayerId,
          slots: const [],
        );
    final nextSlotId = slotId ?? _nextMaskSlotId();
    final nextSlots = [
      ...current.slots,
      EngineLayerMaskSlotSnapshot(
        compositionId: compositionId,
        targetLayerId: targetLayerId,
        slotId: nextSlotId,
        order: current.slots.length,
        sourceLayerId: sourceLayerId,
        enabled: true,
        inverted: false,
        opacity: 1.0,
        featherRadius: 0.0,
      ),
    ];
    maskStacksByTargetLayerId[targetLayerId] = _maskStack(
      compositionId: compositionId,
      targetLayerId: targetLayerId,
      slots: nextSlots,
    );
    _syncMaskSummaryFlags();
  }

  @override
  Future<void> removeLayerMask({
    required int compositionId,
    required int targetLayerId,
    required int slotId,
  }) async {
    removeLayerMaskCalls?.add(
      EngineRemoveLayerMaskCall(
        compositionId: compositionId,
        targetLayerId: targetLayerId,
        slotId: slotId,
      ),
    );
    final current = maskStacksByTargetLayerId[targetLayerId];
    if (current == null) {
      return;
    }
    final nextSlots = [
      for (final slot in current.slots)
        if (slot.slotId != slotId) slot,
    ];
    if (nextSlots.isEmpty) {
      maskStacksByTargetLayerId.remove(targetLayerId);
    } else {
      maskStacksByTargetLayerId[targetLayerId] = _maskStack(
        compositionId: compositionId,
        targetLayerId: targetLayerId,
        slots: nextSlots,
      );
    }
    _syncMaskSummaryFlags();
  }

  @override
  Future<void> setLayerMaskEnabled({
    required int compositionId,
    required int targetLayerId,
    required int slotId,
    required bool enabled,
  }) async {
    setLayerMaskEnabledCalls?.add(
      EngineSetLayerMaskEnabledCall(
        compositionId: compositionId,
        targetLayerId: targetLayerId,
        slotId: slotId,
        enabled: enabled,
      ),
    );
    final current = maskStacksByTargetLayerId[targetLayerId];
    if (current == null) {
      return;
    }
    maskStacksByTargetLayerId[targetLayerId] = _maskStack(
      compositionId: current.compositionId,
      targetLayerId: current.targetLayerId,
      slots: [
        for (final slot in current.slots)
          if (slot.slotId == slotId)
            EngineLayerMaskSlotSnapshot(
              compositionId: slot.compositionId,
              targetLayerId: slot.targetLayerId,
              slotId: slot.slotId,
              order: slot.order,
              sourceLayerId: slot.sourceLayerId,
              enabled: enabled,
              inverted: slot.inverted,
              mode: slot.mode,
              opacity: slot.opacity,
              featherRadius: slot.featherRadius,
            )
          else
            slot,
      ],
    );
  }

  @override
  Future<void> setLayerMaskInverted({
    required int compositionId,
    required int targetLayerId,
    required int slotId,
    required bool inverted,
  }) async {
    setLayerMaskInvertedCalls?.add(
      EngineSetLayerMaskInvertedCall(
        compositionId: compositionId,
        targetLayerId: targetLayerId,
        slotId: slotId,
        inverted: inverted,
      ),
    );
    final current = maskStacksByTargetLayerId[targetLayerId];
    if (current == null) {
      return;
    }
    maskStacksByTargetLayerId[targetLayerId] = _maskStack(
      compositionId: current.compositionId,
      targetLayerId: current.targetLayerId,
      slots: [
        for (final slot in current.slots)
          if (slot.slotId == slotId)
            EngineLayerMaskSlotSnapshot(
              compositionId: slot.compositionId,
              targetLayerId: slot.targetLayerId,
              slotId: slot.slotId,
              order: slot.order,
              sourceLayerId: slot.sourceLayerId,
              enabled: slot.enabled,
              inverted: inverted,
              mode: slot.mode,
              opacity: slot.opacity,
              featherRadius: slot.featherRadius,
            )
          else
            slot,
      ],
    );
  }

  @override
  Future<void> setLayerMaskMode({
    required int compositionId,
    required int targetLayerId,
    required int slotId,
    required EngineLayerMaskMode mode,
  }) async {
    setLayerMaskModeCalls?.add(
      EngineSetLayerMaskModeCall(
        compositionId: compositionId,
        targetLayerId: targetLayerId,
        slotId: slotId,
        mode: mode,
      ),
    );
    final current = maskStacksByTargetLayerId[targetLayerId];
    if (current == null) {
      return;
    }
    maskStacksByTargetLayerId[targetLayerId] = _maskStack(
      compositionId: current.compositionId,
      targetLayerId: current.targetLayerId,
      slots: [
        for (final slot in current.slots)
          if (slot.slotId == slotId)
            EngineLayerMaskSlotSnapshot(
              compositionId: slot.compositionId,
              targetLayerId: slot.targetLayerId,
              slotId: slot.slotId,
              order: slot.order,
              sourceLayerId: slot.sourceLayerId,
              enabled: mode != EngineLayerMaskMode.none,
              inverted: slot.inverted,
              mode: mode,
              opacity: slot.opacity,
              featherRadius: slot.featherRadius,
            )
          else
            slot,
      ],
    );
  }

  @override
  Future<void> setLayerMaskOpacity({
    required int compositionId,
    required int targetLayerId,
    required int slotId,
    required double opacity,
  }) async {
    setLayerMaskOpacityCalls?.add(
      EngineSetLayerMaskOpacityCall(
        compositionId: compositionId,
        targetLayerId: targetLayerId,
        slotId: slotId,
        opacity: opacity,
      ),
    );
    final current = maskStacksByTargetLayerId[targetLayerId];
    if (current == null) {
      return;
    }
    maskStacksByTargetLayerId[targetLayerId] = _maskStack(
      compositionId: current.compositionId,
      targetLayerId: current.targetLayerId,
      slots: [
        for (final slot in current.slots)
          if (slot.slotId == slotId)
            EngineLayerMaskSlotSnapshot(
              compositionId: slot.compositionId,
              targetLayerId: slot.targetLayerId,
              slotId: slot.slotId,
              order: slot.order,
              sourceLayerId: slot.sourceLayerId,
              enabled: slot.enabled,
              inverted: slot.inverted,
              mode: slot.mode,
              opacity: opacity.clamp(0.0, 1.0).toDouble(),
              featherRadius: slot.featherRadius,
            )
          else
            slot,
      ],
    );
  }

  @override
  Future<void> setLayerMaskFeather({
    required int compositionId,
    required int targetLayerId,
    required int slotId,
    required double featherRadius,
  }) async {
    setLayerMaskFeatherCalls?.add(
      EngineSetLayerMaskFeatherCall(
        compositionId: compositionId,
        targetLayerId: targetLayerId,
        slotId: slotId,
        featherRadius: featherRadius,
      ),
    );
    final current = maskStacksByTargetLayerId[targetLayerId];
    if (current == null) {
      return;
    }
    maskStacksByTargetLayerId[targetLayerId] = _maskStack(
      compositionId: current.compositionId,
      targetLayerId: current.targetLayerId,
      slots: [
        for (final slot in current.slots)
          if (slot.slotId == slotId)
            EngineLayerMaskSlotSnapshot(
              compositionId: slot.compositionId,
              targetLayerId: slot.targetLayerId,
              slotId: slot.slotId,
              order: slot.order,
              sourceLayerId: slot.sourceLayerId,
              enabled: slot.enabled,
              inverted: slot.inverted,
              mode: slot.mode,
              opacity: slot.opacity,
              featherRadius: featherRadius < 0 ? 0 : featherRadius,
            )
          else
            slot,
      ],
    );
  }

  @override
  Future<void> reorderLayerMask({
    required int compositionId,
    required int targetLayerId,
    required int slotId,
    required int beforeSlotId,
  }) async {
    final current = maskStacksByTargetLayerId[targetLayerId];
    if (current == null) {
      return;
    }
    final slots = [...current.slots];
    final fromIndex = slots.indexWhere((slot) => slot.slotId == slotId);
    if (fromIndex < 0) {
      return;
    }
    final moved = slots.removeAt(fromIndex);
    final insertIndex = beforeSlotId == 0
        ? slots.length
        : slots.indexWhere((slot) => slot.slotId == beforeSlotId);
    slots.insert(insertIndex < 0 ? slots.length : insertIndex, moved);
    maskStacksByTargetLayerId[targetLayerId] = _maskStack(
      compositionId: compositionId,
      targetLayerId: targetLayerId,
      slots: slots,
    );
    _syncMaskSummaryFlags();
  }

  @override
  Future<int> createRasterLayer({
    required int compositionId,
    EngineExposureCreationMode creationMode =
        EngineExposureCreationMode.holdUntilNext,
    int labelSlot = 0,
  }) async {
    createRasterLayerCalls?.add(
      EngineCreateRasterLayerCall(compositionId: compositionId),
    );
    final layerId = nextLayerId++;
    timelineLayers = [
      ...timelineLayers,
      EngineLayerSnapshot(
        compositionId: compositionId,
        id: layerId,
        order: timelineLayers.length,
        kind: EngineLayerKind.raster,
        name: 'Layer $layerId',
        visible: true,
        fxCount: 0,
        sourceCompositionId: 0,
        startFrame: 0,
        endFrameExclusive: _compositionDurationFrames(compositionId),
        labelSlot: labelSlot,
      ),
    ];
    activeLayerId = layerId;
    return layerId;
  }

  @override
  Future<int> createCompositionLayer({
    required int compositionId,
    required int sourceCompositionId,
    int labelSlot = 0,
  }) async {
    createCompositionLayerCalls?.add(
      EngineCreateCompositionLayerCall(
        compositionId: compositionId,
        sourceCompositionId: sourceCompositionId,
      ),
    );
    final layerId = nextLayerId++;
    timelineLayers = [
      ...timelineLayers,
      EngineLayerSnapshot(
        compositionId: compositionId,
        id: layerId,
        order: timelineLayers.length,
        kind: EngineLayerKind.composition,
        name: 'Composition Layer $layerId',
        visible: true,
        fxCount: 0,
        sourceCompositionId: sourceCompositionId,
        startFrame: 0,
        endFrameExclusive: _compositionDurationFrames(compositionId),
        labelSlot: labelSlot,
      ),
    ];
    activeLayerId = layerId;
    return layerId;
  }

  @override
  Future<(int compositionId, int layerId)> precomposeLayers({
    required int compositionId,
    required List<int> layerIds,
    required String name,
    int labelSlot = 0,
  }) async {
    precomposeLayerCalls?.add(
      EnginePrecomposeLayersCall(
        compositionId: compositionId,
        layerIds: List<int>.of(layerIds),
        name: name,
      ),
    );
    final snapshot = state.projectSnapshot ?? defaultHarnessProjectSnapshot();
    final newCompositionId =
        snapshot.compositions
            .map((composition) => composition.id)
            .reduce((left, right) => left > right ? left : right) +
        1;
    final precompLayerId = nextLayerId++;
    final sourceLayers = [
      for (final layer in timelineLayers)
        if (layerIds.contains(layer.id)) layer,
    ];
    final parentDuration = _compositionDurationFrames(compositionId);
    timelineLayers = _normalizeLayerOrders([
      for (final layer in timelineLayers)
        if (!layerIds.contains(layer.id)) layer,
      EngineLayerSnapshot(
        compositionId: compositionId,
        id: precompLayerId,
        order: timelineLayers.length,
        kind: EngineLayerKind.composition,
        name: name,
        visible: true,
        fxCount: 0,
        sourceCompositionId: newCompositionId,
        startFrame: 0,
        endFrameExclusive: parentDuration,
        labelSlot: labelSlot,
      ),
      for (final layer in sourceLayers)
        _copyLayer(layer, compositionId: newCompositionId),
    ]);
    state = state.copyWith(
      projectSnapshot: () => _copyProjectSnapshot(
        snapshot,
        compositions: [
          ...snapshot.compositions,
          _copyComposition(
            snapshot.compositions.first,
            id: newCompositionId,
            name: name,
          ),
        ],
      ),
    );
    activeLayerId = precompLayerId;
    return (newCompositionId, precompLayerId);
  }

  @override
  Future<void> renameLayer({
    required int compositionId,
    required int layerId,
    required String name,
  }) async {
    renameLayerCalls?.add(
      EngineRenameLayerCall(
        compositionId: compositionId,
        layerId: layerId,
        name: name,
      ),
    );
    timelineLayers = [
      for (final layer in timelineLayers)
        if (layer.id == layerId) _copyLayer(layer, name: name) else layer,
    ];
  }

  @override
  Future<void> deleteLayer({
    required int compositionId,
    required int layerId,
  }) async {
    deleteLayerCalls?.add(
      EngineDeleteLayerCall(compositionId: compositionId, layerId: layerId),
    );
    maskStacksByTargetLayerId.remove(layerId);
    for (final entry in [...maskStacksByTargetLayerId.entries]) {
      final remaining = [
        for (final slot in entry.value.slots)
          if (slot.sourceLayerId != layerId) slot,
      ];
      if (remaining.length == entry.value.slots.length) {
        continue;
      }
      if (remaining.isEmpty) {
        maskStacksByTargetLayerId.remove(entry.key);
      } else {
        maskStacksByTargetLayerId[entry.key] = _maskStack(
          compositionId: entry.value.compositionId,
          targetLayerId: entry.value.targetLayerId,
          slots: remaining,
        );
      }
    }
    timelineLayers = _normalizeLayerOrders([
      for (final layer in timelineLayers)
        if (layer.id != layerId) layer,
    ]);
    _syncMaskSummaryFlags();
    if (activeLayerId == layerId) {
      activeLayerId = timelineLayers.isEmpty ? 0 : timelineLayers.first.id;
    }
  }

  @override
  Future<Uint8List> deleteLayerForUndo({
    required int compositionId,
    required int layerId,
  }) async {
    await deleteLayer(compositionId: compositionId, layerId: layerId);
    return Uint8List.fromList([3, compositionId, layerId]);
  }

  @override
  Future<void> moveLayer({
    required int compositionId,
    required int layerId,
    required int beforeLayerId,
  }) async {
    moveLayerCalls?.add(
      EngineMoveLayerCall(
        compositionId: compositionId,
        layerId: layerId,
        beforeLayerId: beforeLayerId,
      ),
    );
    final movingIndex = timelineLayers.indexWhere(
      (layer) => layer.id == layerId,
    );
    if (movingIndex < 0) {
      return;
    }
    final moving = timelineLayers[movingIndex];
    final reordered = [
      for (final layer in timelineLayers)
        if (layer.id != layerId) layer,
    ];
    final insertionIndex = beforeLayerId == 0
        ? reordered.length
        : reordered.indexWhere((layer) => layer.id == beforeLayerId);
    reordered.insert(
      insertionIndex < 0 ? reordered.length : insertionIndex,
      moving,
    );
    timelineLayers = _normalizeLayerOrders(reordered);
  }

  @override
  Future<void> setLayerFrameRange({
    required int compositionId,
    required int layerId,
    required int startFrame,
    required int endFrameExclusive,
  }) async {
    layerFrameRangeCalls?.add(
      EngineSetLayerFrameRangeCall(
        compositionId: compositionId,
        layerId: layerId,
        startFrame: startFrame,
        endFrameExclusive: endFrameExclusive,
      ),
    );
    timelineLayers = [
      for (final layer in timelineLayers)
        if (layer.id == layerId)
          _copyLayer(
            layer,
            startFrame: startFrame,
            endFrameExclusive: endFrameExclusive,
          )
        else
          layer,
    ];
    if (activeFrame < startFrame || activeFrame >= endFrameExclusive) {
      activeFrame = activeFrame
          .clamp(startFrame, endFrameExclusive - 1)
          .toInt();
    }
  }

  @override
  Future<void> setLayerProperties({
    required int compositionId,
    required int layerId,
    required double positionX,
    required double positionY,
    required double scaleX,
    required double scaleY,
    required double rotationDegrees,
    required double anchorX,
    required double anchorY,
    required double opacity,
  }) async {
    timelineLayers = [
      for (final layer in timelineLayers)
        if (layer.id == layerId)
          _copyLayer(
            layer,
            positionX: positionX,
            positionY: positionY,
            scaleX: scaleX,
            scaleY: scaleY,
            rotationDegrees: rotationDegrees,
            anchorX: anchorX,
            anchorY: anchorY,
            opacity: opacity,
          )
        else
          layer,
    ];
    final updatedLayer = timelineLayers.firstWhere(
      (layer) => layer.id == layerId,
    );
    transformOverrides[_TransformOverrideKey(
      compositionId: compositionId,
      layerId: layerId,
      targetKind: EngineTransformTargetKind.layer,
      sourceInstanceId: 0,
    )] = _layerTransformOverrideFromLayer(
      updatedLayer,
    );
  }

  @override
  Future<void> setLayerBlendMode({
    required int compositionId,
    required int layerId,
    required EngineLayerBlendMode blendMode,
  }) async {
    timelineLayers = [
      for (final layer in timelineLayers)
        if (layer.id == layerId)
          _copyLayer(layer, blendMode: blendMode)
        else
          layer,
    ];
  }

  @override
  Future<void> setAudioLayerProperties({
    required int compositionId,
    required int layerId,
    required double gain,
    required double pan,
    required bool muted,
    required bool solo,
  }) async {
    setAudioLayerPropertiesCalls?.add(
      EngineSetAudioLayerPropertiesCall(
        compositionId: compositionId,
        layerId: layerId,
        gain: gain,
        pan: pan,
        muted: muted,
        solo: solo,
      ),
    );
    timelineLayers = [
      for (final layer in timelineLayers)
        if (layer.id == layerId)
          _copyLayer(
            layer,
            audioGain: gain,
            audioPan: pan,
            audioMuted: muted,
            audioSolo: solo,
          )
        else
          layer,
    ];
    final activeFrameTimeUnits = activeFrame * engineAnimationTimeUnitsPerFrame;
    for (final property in [
      (0, gain),
      (1, pan),
      (2, muted ? 1.0 : 0.0),
      (3, solo ? 1.0 : 0.0),
    ]) {
      final slotIndex = property.$1;
      final value = property.$2;
      final channels = _channelsFor(
        layerId: layerId,
        domain: EngineAnimatedPropertyDomain.layerAudio,
        slotIndex: slotIndex,
      );
      final channelIndex = channels.indexWhere(
        (channel) => channel.componentIndex == 0,
      );
      if (channelIndex < 0) {
        continue;
      }
      final keyframes = List<EngineAnimationKeyframeSnapshot>.from(
        channels[channelIndex].keyframes,
      )..removeWhere((keyframe) => keyframe.timeUnits == activeFrameTimeUnits);
      keyframes.add(
        EngineAnimationKeyframeSnapshot(
          compositionId: compositionId,
          layerId: layerId,
          domain: EngineAnimatedPropertyDomain.layerAudio,
          slotIndex: slotIndex,
          componentIndex: 0,
          timeUnits: activeFrameTimeUnits,
          value: value,
          interpolation: EngineAnimationInterpolationMode.linear,
          inTangentMode: EngineAnimationTangentMode.auto,
          outTangentMode: EngineAnimationTangentMode.auto,
          inTangentSlope: 0,
          outTangentSlope: 0,
        ),
      );
      keyframes.sort(
        (left, right) => left.timeUnits.compareTo(right.timeUnits),
      );
      channels[channelIndex] = EngineAnimatedPropertyChannelSnapshot(
        compositionId: compositionId,
        layerId: layerId,
        domain: EngineAnimatedPropertyDomain.layerAudio,
        slotIndex: slotIndex,
        componentIndex: 0,
        keyframes: keyframes,
      );
      _writeAnimatedChannels(
        layerId: layerId,
        compositionId: compositionId,
        domain: EngineAnimatedPropertyDomain.layerAudio,
        slotIndex: slotIndex,
        channels: channels,
      );
    }
  }

  @override
  Future<void> togglePropertyAnimation({
    required int compositionId,
    required int layerId,
    required EngineAnimatedPropertyDomain domain,
    required int slotIndex,
    required int componentIndex,
    int? effectInstanceId,
    String effectParameterId = '',
  }) async {
    togglePropertyAnimationCalls?.add(
      EngineTogglePropertyAnimationCall(
        compositionId: compositionId,
        layerId: layerId,
        domain: domain,
        slotIndex: slotIndex,
        componentIndex: componentIndex,
      ),
    );
    final groups = List<EngineAnimatedPropertyGroupSnapshot>.from(
      animatedPropertyGroupOverrides[layerId] ?? const [],
    );
    final groupIndex = groups.indexWhere(
      (group) => group.domain == domain && group.slotIndex == slotIndex,
    );
    final channels = groupIndex >= 0
        ? List<EngineAnimatedPropertyChannelSnapshot>.from(
            groups[groupIndex].channels,
          )
        : <EngineAnimatedPropertyChannelSnapshot>[];
    final channelIndex = channels.indexWhere(
      (channel) => channel.componentIndex == componentIndex,
    );
    if (channelIndex >= 0 && channels[channelIndex].keyframes.isNotEmpty) {
      channels.removeAt(channelIndex);
    } else {
      final layer = timelineLayers.firstWhere((entry) => entry.id == layerId);
      channels.removeWhere(
        (channel) => channel.componentIndex == componentIndex,
      );
      channels.add(
        EngineAnimatedPropertyChannelSnapshot(
          compositionId: compositionId,
          layerId: layerId,
          domain: domain,
          slotIndex: slotIndex,
          componentIndex: componentIndex,
          keyframes: [
            EngineAnimationKeyframeSnapshot(
              compositionId: compositionId,
              layerId: layerId,
              domain: domain,
              slotIndex: slotIndex,
              componentIndex: componentIndex,
              frameIndex: activeFrame,
              value: _propertyValueFor(
                layer,
                domain: domain,
                slotIndex: slotIndex,
                componentIndex: componentIndex,
              ),
              interpolation: EngineAnimationInterpolationMode.linear,
              inTangentMode: EngineAnimationTangentMode.auto,
              outTangentMode: EngineAnimationTangentMode.auto,
              inTangentSlope: 0,
              outTangentSlope: 0,
            ),
          ],
        ),
      );
    }
    _writeAnimatedChannels(
      layerId: layerId,
      compositionId: compositionId,
      domain: domain,
      slotIndex: slotIndex,
      channels: channels,
    );
  }

  @override
  Future<void> setPropertyKeyframe({
    required int compositionId,
    required int layerId,
    required EngineAnimatedPropertyDomain domain,
    required int slotIndex,
    required int componentIndex,
    int? effectInstanceId,
    String effectParameterId = '',
    int? frameIndex,
    int? timeUnits,
    required double value,
  }) async {
    setPropertyKeyframeCalls?.add(
      EngineSetPropertyKeyframeCall(
        compositionId: compositionId,
        layerId: layerId,
        domain: domain,
        slotIndex: slotIndex,
        componentIndex: componentIndex,
        frameIndex: frameIndex,
        timeUnits: timeUnits,
        value: value,
      ),
    );
    final resolvedTimeUnits = _resolveTimeUnits(
      frames: frameIndex == null ? null : [frameIndex],
      timeUnits: timeUnits == null ? null : [timeUnits],
    ).single;
    final channels = _channelsFor(
      layerId: layerId,
      domain: domain,
      slotIndex: slotIndex,
    );
    final channelIndex = channels.indexWhere(
      (channel) => channel.componentIndex == componentIndex,
    );
    final keyframes = channelIndex >= 0
        ? List<EngineAnimationKeyframeSnapshot>.from(
            channels[channelIndex].keyframes,
          )
        : <EngineAnimationKeyframeSnapshot>[];
    keyframes.removeWhere(
      (keyframe) => keyframe.timeUnits == resolvedTimeUnits,
    );
    keyframes.add(
      EngineAnimationKeyframeSnapshot(
        compositionId: compositionId,
        layerId: layerId,
        domain: domain,
        slotIndex: slotIndex,
        componentIndex: componentIndex,
        timeUnits: resolvedTimeUnits,
        value: value,
        interpolation: EngineAnimationInterpolationMode.linear,
        inTangentMode: EngineAnimationTangentMode.auto,
        outTangentMode: EngineAnimationTangentMode.auto,
        inTangentSlope: 0,
        outTangentSlope: 0,
      ),
    );
    keyframes.sort((left, right) => left.timeUnits.compareTo(right.timeUnits));
    if (channelIndex >= 0) {
      channels[channelIndex] = EngineAnimatedPropertyChannelSnapshot(
        compositionId: compositionId,
        layerId: layerId,
        domain: domain,
        slotIndex: slotIndex,
        componentIndex: componentIndex,
        keyframes: keyframes,
      );
    } else {
      channels.add(
        EngineAnimatedPropertyChannelSnapshot(
          compositionId: compositionId,
          layerId: layerId,
          domain: domain,
          slotIndex: slotIndex,
          componentIndex: componentIndex,
          keyframes: keyframes,
        ),
      );
    }
    _writeAnimatedChannels(
      layerId: layerId,
      compositionId: compositionId,
      domain: domain,
      slotIndex: slotIndex,
      channels: channels,
    );
  }

  @override
  Future<void> deletePropertyKeyframes({
    required int compositionId,
    required int layerId,
    required EngineAnimatedPropertyDomain domain,
    required int slotIndex,
    required int componentIndex,
    int? effectInstanceId,
    String effectParameterId = '',
    List<int>? frames,
    List<int>? timeUnits,
  }) async {
    final resolvedTimeUnits = _resolveTimeUnits(
      frames: frames,
      timeUnits: timeUnits,
    );
    final channels = _channelsFor(
      layerId: layerId,
      domain: domain,
      slotIndex: slotIndex,
    );
    final channelIndex = channels.indexWhere(
      (channel) => channel.componentIndex == componentIndex,
    );
    if (channelIndex < 0) {
      return;
    }
    final keyframes = channels[channelIndex].keyframes
        .where((keyframe) => !resolvedTimeUnits.contains(keyframe.timeUnits))
        .toList(growable: false);
    if (keyframes.isEmpty) {
      channels.removeAt(channelIndex);
    } else {
      channels[channelIndex] = EngineAnimatedPropertyChannelSnapshot(
        compositionId: compositionId,
        layerId: layerId,
        domain: domain,
        slotIndex: slotIndex,
        componentIndex: componentIndex,
        keyframes: keyframes,
      );
    }
    _writeAnimatedChannels(
      layerId: layerId,
      compositionId: compositionId,
      domain: domain,
      slotIndex: slotIndex,
      channels: channels,
    );
  }

  @override
  Future<void> movePropertyKeyframes({
    required int compositionId,
    required int layerId,
    required EngineAnimatedPropertyDomain domain,
    required int slotIndex,
    required int componentIndex,
    int? effectInstanceId,
    String effectParameterId = '',
    List<int>? frames,
    List<int>? timeUnits,
    int? frameDelta,
    int? timeDeltaUnits,
  }) async {
    final resolvedTimeUnits = _resolveTimeUnits(
      frames: frames,
      timeUnits: timeUnits,
    );
    final resolvedTimeDeltaUnits =
        timeDeltaUnits ??
        ((frameDelta ?? 0) * engineAnimationTimeUnitsPerFrame);
    final channels = _channelsFor(
      layerId: layerId,
      domain: domain,
      slotIndex: slotIndex,
    );
    final channelIndex = channels.indexWhere(
      (channel) => channel.componentIndex == componentIndex,
    );
    if (channelIndex < 0) {
      return;
    }
    final keyframes = [
      for (final keyframe in channels[channelIndex].keyframes)
        if (resolvedTimeUnits.contains(keyframe.timeUnits))
          EngineAnimationKeyframeSnapshot(
            compositionId: keyframe.compositionId,
            layerId: keyframe.layerId,
            domain: keyframe.domain,
            slotIndex: keyframe.slotIndex,
            componentIndex: keyframe.componentIndex,
            timeUnits: keyframe.timeUnits + resolvedTimeDeltaUnits,
            value: keyframe.value,
            interpolation: keyframe.interpolation,
            inTangentMode: keyframe.inTangentMode,
            outTangentMode: keyframe.outTangentMode,
            inTangentSlope: keyframe.inTangentSlope,
            outTangentSlope: keyframe.outTangentSlope,
          )
        else
          keyframe,
    ]..sort((left, right) => left.timeUnits.compareTo(right.timeUnits));
    channels[channelIndex] = EngineAnimatedPropertyChannelSnapshot(
      compositionId: compositionId,
      layerId: layerId,
      domain: domain,
      slotIndex: slotIndex,
      componentIndex: componentIndex,
      keyframes: keyframes,
    );
    _writeAnimatedChannels(
      layerId: layerId,
      compositionId: compositionId,
      domain: domain,
      slotIndex: slotIndex,
      channels: channels,
    );
  }

  @override
  Future<void> setKeyframeInterpolation({
    required int compositionId,
    required int layerId,
    required EngineAnimatedPropertyDomain domain,
    required int slotIndex,
    required int componentIndex,
    int? effectInstanceId,
    String effectParameterId = '',
    List<int>? frames,
    List<int>? timeUnits,
    required EngineAnimationInterpolationMode interpolation,
  }) async {
    final resolvedTimeUnits = _resolveTimeUnits(
      frames: frames,
      timeUnits: timeUnits,
    );
    final channels = _channelsFor(
      layerId: layerId,
      domain: domain,
      slotIndex: slotIndex,
    );
    final channelIndex = channels.indexWhere(
      (channel) => channel.componentIndex == componentIndex,
    );
    if (channelIndex < 0) {
      return;
    }
    final keyframes = [
      for (final keyframe in channels[channelIndex].keyframes)
        resolvedTimeUnits.contains(keyframe.timeUnits)
            ? EngineAnimationKeyframeSnapshot(
                compositionId: keyframe.compositionId,
                layerId: keyframe.layerId,
                domain: keyframe.domain,
                slotIndex: keyframe.slotIndex,
                componentIndex: keyframe.componentIndex,
                timeUnits: keyframe.timeUnits,
                value: keyframe.value,
                interpolation: interpolation,
                inTangentMode: keyframe.inTangentMode,
                outTangentMode: keyframe.outTangentMode,
                inTangentSlope: keyframe.inTangentSlope,
                outTangentSlope: keyframe.outTangentSlope,
              )
            : keyframe,
    ];
    channels[channelIndex] = EngineAnimatedPropertyChannelSnapshot(
      compositionId: compositionId,
      layerId: layerId,
      domain: domain,
      slotIndex: slotIndex,
      componentIndex: componentIndex,
      keyframes: keyframes,
    );
    _writeAnimatedChannels(
      layerId: layerId,
      compositionId: compositionId,
      domain: domain,
      slotIndex: slotIndex,
      channels: channels,
    );
  }

  @override
  Future<void> setKeyframeTangents({
    required int compositionId,
    required int layerId,
    required EngineAnimatedPropertyDomain domain,
    required int slotIndex,
    required int componentIndex,
    int? effectInstanceId,
    String effectParameterId = '',
    List<int>? frames,
    List<int>? timeUnits,
    required EngineAnimationTangentMode inTangentMode,
    required EngineAnimationTangentMode outTangentMode,
    required double inTangentSlope,
    required double outTangentSlope,
    required double inTangentFrameDelta,
    required double outTangentFrameDelta,
  }) async {
    final resolvedTimeUnits = _resolveTimeUnits(
      frames: frames,
      timeUnits: timeUnits,
    );
    final channels = _channelsFor(
      layerId: layerId,
      domain: domain,
      slotIndex: slotIndex,
    );
    final channelIndex = channels.indexWhere(
      (channel) => channel.componentIndex == componentIndex,
    );
    if (channelIndex < 0) {
      return;
    }
    final keyframes = [
      for (final keyframe in channels[channelIndex].keyframes)
        resolvedTimeUnits.contains(keyframe.timeUnits)
            ? EngineAnimationKeyframeSnapshot(
                compositionId: keyframe.compositionId,
                layerId: keyframe.layerId,
                domain: keyframe.domain,
                slotIndex: keyframe.slotIndex,
                componentIndex: keyframe.componentIndex,
                timeUnits: keyframe.timeUnits,
                value: keyframe.value,
                interpolation: keyframe.interpolation,
                inTangentMode: inTangentMode,
                outTangentMode: outTangentMode,
                inTangentSlope: inTangentSlope,
                outTangentSlope: outTangentSlope,
                inTangentFrameDelta: inTangentFrameDelta,
                outTangentFrameDelta: outTangentFrameDelta,
              )
            : keyframe,
    ];
    channels[channelIndex] = EngineAnimatedPropertyChannelSnapshot(
      compositionId: compositionId,
      layerId: layerId,
      domain: domain,
      slotIndex: slotIndex,
      componentIndex: componentIndex,
      keyframes: keyframes,
    );
    _writeAnimatedChannels(
      layerId: layerId,
      compositionId: compositionId,
      domain: domain,
      slotIndex: slotIndex,
      channels: channels,
    );
  }

  @override
  Future<Uint8List> setRasterExposureFrameRangeForUndo({
    required int compositionId,
    required int layerId,
    required int originalStartFrame,
    required int startFrame,
    required int endFrameExclusive,
  }) async {
    _recordExposureFrameRange(
      compositionId: compositionId,
      layerId: layerId,
      originalStartFrame: originalStartFrame,
      startFrame: startFrame,
      endFrameExclusive: endFrameExclusive,
    );
    return Uint8List.fromList([13, 14, 15]);
  }

  @override
  Future<EngineRasterPayloadThumbnailHandle> requestRasterPayloadThumbnail(
    EngineRasterPayloadThumbnailRequest request,
  ) async {
    rasterThumbnailRequests?.add(request);
    return EngineRasterPayloadThumbnailHandle(
      textureId: request.payloadId + 1000,
      width: request.outputSize,
      height: request.outputSize,
    );
  }

  @override
  Future<void> releaseRasterPayloadThumbnail({required int textureId}) async {
    return;
  }

  @override
  Future<void> deleteRasterPayloadReferences({required int payloadId}) async {
    deleteRasterPayloadCalls?.add(
      EngineDeleteRasterPayloadReferencesCall(payloadId: payloadId),
    );
  }

  void _recordExposureFrameRange({
    required int compositionId,
    required int layerId,
    required int originalStartFrame,
    required int startFrame,
    required int endFrameExclusive,
  }) {
    exposureFrameRangeCalls?.add(
      EngineSetExposureFrameRangeCall(
        compositionId: compositionId,
        layerId: layerId,
        originalStartFrame: originalStartFrame,
        startFrame: startFrame,
        endFrameExclusive: endFrameExclusive,
      ),
    );
    final current = rasterTimelineOverrides[layerId];
    if (current == null) {
      return;
    }
    rasterTimelineOverrides[layerId] = EngineRasterLayerTimelineSnapshot(
      compositionId: current.compositionId,
      layerId: current.layerId,
      creationMode: current.creationMode,
      fixedExposureLength: current.fixedExposureLength,
      preBehavior: current.preBehavior,
      postBehavior: current.postBehavior,
      exposures: [
        for (final exposure in current.exposures)
          if (exposure.start == originalStartFrame)
            EngineExposureSpanSnapshot(
              compositionId: compositionId,
              layerId: layerId,
              start: startFrame,
              length: endFrameExclusive - startFrame,
              drawingId: exposure.drawingId,
              isBlank: exposure.isBlank,
            )
          else
            exposure,
      ]..sort((left, right) => left.start.compareTo(right.start)),
    );
  }

  @override
  void postPointerUnawaited(EnginePointerEvent event) {
    pointerEvents?.add(event);
  }

  @override
  Future<void> postPointerAwaited(EnginePointerEvent event) async {
    pointerEvents?.add(event);
  }

  int _compositionDurationFrames(int compositionId) {
    final snapshot = projectSnapshotOverride ?? defaultHarnessProjectSnapshot();
    return snapshot.compositions
        .firstWhere(
          (composition) => composition.id == compositionId,
          orElse: () => snapshot.compositions.first,
        )
        .durationFrames;
  }

  void _syncMaskSummaryFlags() {
    final targetBySource = <int, int>{};
    for (final entry in maskStacksByTargetLayerId.entries) {
      for (final slot in entry.value.slots) {
        targetBySource[slot.sourceLayerId] = entry.key;
      }
    }
    timelineLayers = [
      for (final layer in timelineLayers)
        _copyLayer(
          layer,
          maskCount: maskStacksByTargetLayerId[layer.id]?.slots.length ?? 0,
          isMaskSource: targetBySource.containsKey(layer.id),
          maskTargetLayerId: targetBySource[layer.id] ?? 0,
        ),
    ];
  }

  int _nextMaskSlotId() {
    var maxSlotId = 0;
    for (final stack in maskStacksByTargetLayerId.values) {
      for (final slot in stack.slots) {
        if (slot.slotId > maxSlotId) {
          maxSlotId = slot.slotId;
        }
      }
    }
    return maxSlotId + 1;
  }

  EngineLayerMaskStackSnapshot _maskStack({
    required int compositionId,
    required int targetLayerId,
    required List<EngineLayerMaskSlotSnapshot> slots,
  }) {
    return EngineLayerMaskStackSnapshot(
      compositionId: compositionId,
      targetLayerId: targetLayerId,
      slots: [
        for (var index = 0; index < slots.length; index += 1)
          EngineLayerMaskSlotSnapshot(
            compositionId: compositionId,
            targetLayerId: targetLayerId,
            slotId: slots[index].slotId,
            order: index,
            sourceLayerId: slots[index].sourceLayerId,
            enabled: slots[index].enabled,
            inverted: slots[index].inverted,
            mode: slots[index].mode,
            opacity: slots[index].opacity,
            featherRadius: slots[index].featherRadius,
          ),
      ],
    );
  }

  List<EngineAnimatedPropertyChannelSnapshot> _channelsFor({
    required int layerId,
    required EngineAnimatedPropertyDomain domain,
    required int slotIndex,
  }) {
    final groups = animatedPropertyGroupOverrides[layerId] ?? const [];
    for (final group in groups) {
      if (group.domain == domain && group.slotIndex == slotIndex) {
        return List<EngineAnimatedPropertyChannelSnapshot>.from(group.channels);
      }
    }
    return <EngineAnimatedPropertyChannelSnapshot>[];
  }

  void _writeAnimatedChannels({
    required int layerId,
    required int compositionId,
    required EngineAnimatedPropertyDomain domain,
    required int slotIndex,
    required List<EngineAnimatedPropertyChannelSnapshot> channels,
  }) {
    final groups =
        List<EngineAnimatedPropertyGroupSnapshot>.from(
          animatedPropertyGroupOverrides[layerId] ?? const [],
        )..removeWhere(
          (group) => group.domain == domain && group.slotIndex == slotIndex,
        );
    if (channels.isNotEmpty) {
      groups.add(
        EngineAnimatedPropertyGroupSnapshot(
          compositionId: compositionId,
          layerId: layerId,
          domain: domain,
          slotIndex: slotIndex,
          channels: channels,
        ),
      );
    }
    if (groups.isEmpty) {
      animatedPropertyGroupOverrides.remove(layerId);
    } else {
      animatedPropertyGroupOverrides[layerId] = groups;
    }
  }

  List<int> _resolveTimeUnits({List<int>? frames, List<int>? timeUnits}) {
    if (timeUnits != null) {
      return List<int>.from(timeUnits);
    }
    if (frames != null) {
      return [
        for (final frame in frames) frame * engineAnimationTimeUnitsPerFrame,
      ];
    }
    throw ArgumentError('frames or timeUnits required');
  }

  double _propertyValueFor(
    EngineLayerSnapshot layer, {
    required EngineAnimatedPropertyDomain domain,
    required int slotIndex,
    required int componentIndex,
  }) {
    return switch ((domain, slotIndex, componentIndex)) {
      (EngineAnimatedPropertyDomain.layerTransform, 0, 0) => layer.anchorX,
      (EngineAnimatedPropertyDomain.layerTransform, 0, 1) => layer.anchorY,
      (EngineAnimatedPropertyDomain.layerTransform, 1, 0) => layer.positionX,
      (EngineAnimatedPropertyDomain.layerTransform, 1, 1) => layer.positionY,
      (EngineAnimatedPropertyDomain.layerTransform, 2, 0) => layer.scaleX,
      (EngineAnimatedPropertyDomain.layerTransform, 2, 1) => layer.scaleY,
      (EngineAnimatedPropertyDomain.layerTransform, 3, _) =>
        layer.rotationDegrees,
      (EngineAnimatedPropertyDomain.layerOpacity, 0, _) => layer.opacity,
      (EngineAnimatedPropertyDomain.layerAudio, 0, _) => layer.audioGain,
      (EngineAnimatedPropertyDomain.layerAudio, 1, _) => layer.audioPan,
      (EngineAnimatedPropertyDomain.layerAudio, 2, _) =>
        layer.audioMuted ? 1 : 0,
      (EngineAnimatedPropertyDomain.layerAudio, 3, _) =>
        layer.audioSolo ? 1 : 0,
      (EngineAnimatedPropertyDomain.layerMask, _, 0) => _maskSlotValue(
        layer.id,
        slotIndex,
        opacity: true,
      ),
      (EngineAnimatedPropertyDomain.layerMask, _, 1) => _maskSlotValue(
        layer.id,
        slotIndex,
        opacity: false,
      ),
      _ => 0,
    };
  }

  double _maskSlotValue(
    int targetLayerId,
    int slotIndex, {
    required bool opacity,
  }) {
    final slots = maskStacksByTargetLayerId[targetLayerId]?.slots;
    if (slots == null || slotIndex < 0 || slotIndex >= slots.length) {
      return 0;
    }
    final slot = slots[slotIndex];
    return opacity ? slot.opacity : slot.featherRadius;
  }
}

EngineLayerSnapshot _copyLayer(
  EngineLayerSnapshot layer, {
  int? compositionId,
  bool? visible,
  bool? audioEnabled,
  EngineLayerBlendMode? blendMode,
  String? name,
  int? labelSlot,
  int? order,
  int? maskCount,
  bool? isMaskSource,
  int? maskTargetLayerId,
  int? startFrame,
  int? endFrameExclusive,
  double? anchorX,
  double? anchorY,
  double? positionX,
  double? positionY,
  double? scaleX,
  double? scaleY,
  double? rotationDegrees,
  double? opacity,
  int? audioSourceId,
  int? audioStreamIndex,
  int? audioSourceStartSample,
  int? audioSourceLengthSamples,
  double? audioGain,
  double? audioPan,
  bool? audioMuted,
  bool? audioSolo,
}) {
  return EngineLayerSnapshot(
    compositionId: compositionId ?? layer.compositionId,
    id: layer.id,
    order: order ?? layer.order,
    kind: layer.kind,
    name: name ?? layer.name,
    labelSlot: labelSlot ?? layer.labelSlot,
    visible: visible ?? layer.visible,
    audioEnabled: audioEnabled ?? layer.audioEnabled,
    fxCount: layer.fxCount,
    blendMode: blendMode ?? layer.blendMode,
    sourceCompositionId: layer.sourceCompositionId,
    maskCount: maskCount ?? layer.maskCount,
    isMaskSource: isMaskSource ?? layer.isMaskSource,
    maskTargetLayerId: maskTargetLayerId ?? layer.maskTargetLayerId,
    startFrame: startFrame ?? layer.startFrame,
    endFrameExclusive: endFrameExclusive ?? layer.endFrameExclusive,
    anchorX: anchorX ?? layer.anchorX,
    anchorY: anchorY ?? layer.anchorY,
    positionX: positionX ?? layer.positionX,
    positionY: positionY ?? layer.positionY,
    scaleX: scaleX ?? layer.scaleX,
    scaleY: scaleY ?? layer.scaleY,
    rotationDegrees: rotationDegrees ?? layer.rotationDegrees,
    opacity: opacity ?? layer.opacity,
    mediaSourceType: layer.mediaSourceType,
    mediaWidth: layer.mediaWidth,
    mediaHeight: layer.mediaHeight,
    mediaDurationFrames: layer.mediaDurationFrames,
    mediaFpsNumerator: layer.mediaFpsNumerator,
    mediaFpsDenominator: layer.mediaFpsDenominator,
    mediaResolved: layer.mediaResolved,
    mediaMissing: layer.mediaMissing,
    audioSourceId: audioSourceId ?? layer.audioSourceId,
    audioStreamIndex: audioStreamIndex ?? layer.audioStreamIndex,
    audioSourceStartSample:
        audioSourceStartSample ?? layer.audioSourceStartSample,
    audioSourceLengthSamples:
        audioSourceLengthSamples ?? layer.audioSourceLengthSamples,
    audioGain: audioGain ?? layer.audioGain,
    audioPan: audioPan ?? layer.audioPan,
    audioMuted: audioMuted ?? layer.audioMuted,
    audioSolo: audioSolo ?? layer.audioSolo,
  );
}

EngineRasterLayerTimelineSnapshot _defaultRasterTimeline(
  EngineLayerSnapshot layer,
  int durationFrames,
) {
  return EngineRasterLayerTimelineSnapshot(
    compositionId: layer.compositionId,
    layerId: layer.id,
    creationMode: defaultEngineDefaultsFixture.exposureCreationMode,
    fixedExposureLength: defaultEngineDefaultsFixture.fixedExposureLength,
    preBehavior: defaultEngineDefaultsFixture.preBehavior,
    postBehavior: defaultEngineDefaultsFixture.postBehavior,
    exposures: const [],
  );
}

List<EngineLayerSnapshot> _normalizeLayerOrders(
  List<EngineLayerSnapshot> layers,
) {
  return [
    for (var index = 0; index < layers.length; index += 1)
      _copyLayer(layers[index], order: index),
  ];
}

EngineProjectSnapshot defaultHarnessProjectSnapshot() {
  final composition = defaultEngineDefaultsFixture.newProjectComposition;
  return EngineProjectSnapshot(
    defaultCompositionId: 1,
    activeCompositionId: 1,
    compositions: [
      EngineCompositionSnapshot(
        id: 1,
        name: 'Composition 1',
        width: composition.width,
        height: composition.height,
        fpsNumerator: composition.fpsNumerator,
        fpsDenominator: composition.fpsDenominator,
        durationFrames: composition.durationFrames,
        backgroundR: composition.backgroundR,
        backgroundG: composition.backgroundG,
        backgroundB: composition.backgroundB,
        backgroundA: composition.backgroundA,
      ),
    ],
  );
}

EngineDefaults defaultHarnessEngineDefaults() {
  return defaultEngineDefaultsFixture;
}

EngineMediaExportCapabilities defaultHarnessMediaExportCapabilities() {
  return const EngineMediaExportCapabilities(
    capabilities: [
      EngineMediaExportCapability(
        container: EngineMediaExportContainer.mp4,
        codec: EngineMediaExportCodec.h264,
        hardwareEncoders: [
          EngineMediaExportEncoderDescriptor(
            id: 'h264_nvenc',
            name: 'NVIDIA H.264',
            family: EngineMediaExportEncoderFamily.hardware,
          ),
        ],
        softwareEncoders: [
          EngineMediaExportEncoderDescriptor(
            id: 'libopenh264',
            name: 'OpenH264',
            family: EngineMediaExportEncoderFamily.software,
          ),
        ],
        supportsAudio: true,
        audioEncoder: EngineMediaExportEncoderDescriptor(
          id: 'aac',
          name: 'AAC',
          family: EngineMediaExportEncoderFamily.software,
        ),
      ),
      EngineMediaExportCapability(
        container: EngineMediaExportContainer.mp4,
        codec: EngineMediaExportCodec.av1,
        hardwareEncoders: [
          EngineMediaExportEncoderDescriptor(
            id: 'av1_nvenc',
            name: 'NVIDIA AV1',
            family: EngineMediaExportEncoderFamily.hardware,
          ),
        ],
        softwareEncoders: [
          EngineMediaExportEncoderDescriptor(
            id: 'libsvtav1',
            name: 'SVT-AV1',
            family: EngineMediaExportEncoderFamily.software,
          ),
        ],
        supportsAudio: true,
        audioEncoder: EngineMediaExportEncoderDescriptor(
          id: 'aac',
          name: 'AAC',
          family: EngineMediaExportEncoderFamily.software,
        ),
      ),
      EngineMediaExportCapability(
        container: EngineMediaExportContainer.webm,
        codec: EngineMediaExportCodec.vp8,
        hardwareEncoders: [],
        softwareEncoders: [
          EngineMediaExportEncoderDescriptor(
            id: 'libvpx',
            name: 'libvpx',
            family: EngineMediaExportEncoderFamily.software,
          ),
        ],
        supportsAudio: true,
        audioEncoder: EngineMediaExportEncoderDescriptor(
          id: 'libopus',
          name: 'Opus',
          family: EngineMediaExportEncoderFamily.software,
        ),
      ),
      EngineMediaExportCapability(
        container: EngineMediaExportContainer.webm,
        codec: EngineMediaExportCodec.vp9,
        hardwareEncoders: [],
        softwareEncoders: [
          EngineMediaExportEncoderDescriptor(
            id: 'libvpx-vp9',
            name: 'libvpx-vp9',
            family: EngineMediaExportEncoderFamily.software,
          ),
        ],
        supportsAudio: true,
        audioEncoder: EngineMediaExportEncoderDescriptor(
          id: 'libopus',
          name: 'Opus',
          family: EngineMediaExportEncoderFamily.software,
        ),
      ),
      EngineMediaExportCapability(
        container: EngineMediaExportContainer.webm,
        codec: EngineMediaExportCodec.av1,
        hardwareEncoders: [
          EngineMediaExportEncoderDescriptor(
            id: 'av1_nvenc',
            name: 'NVIDIA AV1',
            family: EngineMediaExportEncoderFamily.hardware,
          ),
        ],
        softwareEncoders: [
          EngineMediaExportEncoderDescriptor(
            id: 'libaom-av1',
            name: 'libaom-av1',
            family: EngineMediaExportEncoderFamily.software,
          ),
        ],
        supportsAudio: true,
        audioEncoder: EngineMediaExportEncoderDescriptor(
          id: 'libopus',
          name: 'Opus',
          family: EngineMediaExportEncoderFamily.software,
        ),
      ),
    ],
  );
}

EngineProjectSnapshot _copyProjectSnapshot(
  EngineProjectSnapshot snapshot, {
  int? defaultCompositionId,
  int? activeCompositionId,
  List<EngineCompositionSnapshot>? compositions,
  List<EngineImportedMediaSource>? importedMedia,
  List<EngineMissingMediaLayer>? missingMediaLayers,
}) {
  return EngineProjectSnapshot(
    defaultCompositionId: defaultCompositionId ?? snapshot.defaultCompositionId,
    activeCompositionId: activeCompositionId ?? snapshot.activeCompositionId,
    compositions: compositions ?? snapshot.compositions,
    importedMedia: importedMedia ?? snapshot.importedMedia,
    missingMediaLayers: missingMediaLayers ?? snapshot.missingMediaLayers,
  );
}

List<EngineImportedMediaSource> _appendImportedMedia(
  List<EngineImportedMediaSource> existing,
  List<EngineImportedMediaSource> additions,
) {
  final merged = <EngineImportedMediaSource>[...existing];
  for (final item in additions) {
    final duplicate = merged.any(
      (entry) =>
          entry.primaryUri == item.primaryUri &&
          entry.sequencePattern == item.sequencePattern &&
          entry.sourceType == item.sourceType,
    );
    if (!duplicate) {
      merged.add(item);
    }
  }
  return List<EngineImportedMediaSource>.unmodifiable(merged);
}

int _defaultMediaLayerDurationForComposition(
  EngineImportedMediaSource imported,
  EngineCompositionSnapshot? composition,
) {
  if (composition == null) {
    return imported.resolvedLayerDurationFrames;
  }
  if (imported.sourceType == EngineMediaSourceType.staticImage) {
    return composition.durationFrames <= 0 ? 1 : composition.durationFrames;
  }
  final fps = composition.fpsDenominator == 0
      ? 0.0
      : composition.fpsNumerator / composition.fpsDenominator;
  final playbackRate = imported.playbackRate > 0 ? imported.playbackRate : 1.0;
  if (fps > 0 &&
      imported.timingMode == EngineMediaTimingMode.preserveSourceTiming) {
    final seconds = imported.sourceType == EngineMediaSourceType.audio
        ? imported.audioDurationSeconds
        : imported.sourceOutSeconds - imported.sourceInSeconds;
    if (seconds > 0) {
      return ((seconds / playbackRate) * fps)
          .ceil()
          .clamp(1, composition.durationFrames)
          .toInt();
    }
  }
  return imported.resolvedLayerDurationFrames
      .clamp(1, composition.durationFrames)
      .toInt();
}

EngineCompositionSnapshot _copyComposition(
  EngineCompositionSnapshot composition, {
  int? id,
  String? name,
  EngineCompositionSettings? settings,
}) {
  return EngineCompositionSnapshot(
    id: id ?? composition.id,
    name: name ?? composition.name,
    width: settings?.width ?? composition.width,
    height: settings?.height ?? composition.height,
    fpsNumerator: settings?.fpsNumerator ?? composition.fpsNumerator,
    fpsDenominator: settings?.fpsDenominator ?? composition.fpsDenominator,
    durationFrames: settings?.durationFrames ?? composition.durationFrames,
    backgroundR: settings?.backgroundR ?? composition.backgroundR,
    backgroundG: settings?.backgroundG ?? composition.backgroundG,
    backgroundB: settings?.backgroundB ?? composition.backgroundB,
    backgroundA: settings?.backgroundA ?? composition.backgroundA,
  );
}

EngineTransformOverride _layerTransformOverrideFromLayer(
  EngineLayerSnapshot layer,
) {
  return EngineTransformOverride(
    compositionId: layer.compositionId,
    layerId: layer.id,
    targetKind: EngineTransformTargetKind.layer,
    sourceInstanceId: 0,
    positionX: layer.positionX,
    positionY: layer.positionY,
    scaleX: layer.scaleX,
    scaleY: layer.scaleY,
    rotationRadians: layer.rotationDegrees * 3.141592653589793 / 180.0,
    anchorX: layer.anchorX,
    anchorY: layer.anchorY,
  );
}

class _TransformOverrideKey {
  const _TransformOverrideKey({
    required this.compositionId,
    required this.layerId,
    required this.targetKind,
    required this.sourceInstanceId,
  });

  final int compositionId;
  final int layerId;
  final EngineTransformTargetKind targetKind;
  final int sourceInstanceId;

  @override
  bool operator ==(Object other) {
    return other is _TransformOverrideKey &&
        other.compositionId == compositionId &&
        other.layerId == layerId &&
        other.targetKind == targetKind &&
        other.sourceInstanceId == sourceInstanceId;
  }

  @override
  int get hashCode =>
      Object.hash(compositionId, layerId, targetKind, sourceInstanceId);
}
