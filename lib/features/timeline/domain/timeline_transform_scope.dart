import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';

EngineLayerSnapshot? timelineActiveLayerForComposition(
  TimelinePanelState state,
  int activeCompositionId,
) {
  if (state.activeCompositionId != activeCompositionId ||
      state.activeLayerId <= 0) {
    return null;
  }
  for (final layer in state.layers) {
    if (layer.id == state.activeLayerId) {
      return layer;
    }
  }
  return null;
}

bool timelineActiveLayerAcceptsBrushInput(
  TimelinePanelState state,
  int activeCompositionId,
) {
  final layer = timelineActiveLayerForComposition(state, activeCompositionId);
  if (layer == null || state.activeFrameCommitInFlight) {
    return false;
  }
  return layer.visible &&
      !timelineLayerIsEditLocked(state, layer) &&
      layer.kind == EngineLayerKind.raster &&
      layer.containsFrame(state.activeFrame);
}

bool timelineActiveLayerAcceptsTransform(
  TimelinePanelState state,
  int activeCompositionId,
) {
  final layer = timelineActiveLayerForComposition(state, activeCompositionId);
  if (layer == null || state.activeFrameCommitInFlight) {
    return false;
  }
  return layer.visible &&
      !timelineLayerIsEditLocked(state, layer) &&
      timelineLayerSupportsTransform(layer) &&
      layer.containsFrame(state.activeFrame);
}

bool timelineLayerSupportsTransform(EngineLayerSnapshot layer) {
  return layer.kind != EngineLayerKind.audio;
}

int timelineActiveDrawingId(TimelinePanelState state) {
  final timeline = state.rasterLayerTimelinesByLayerId[state.activeLayerId];
  if (timeline == null) {
    return 0;
  }
  for (final exposure in timeline.exposures) {
    if (exposure.isBlank) {
      continue;
    }
    if (state.activeFrame >= exposure.start &&
        state.activeFrame < exposure.endExclusive) {
      return exposure.drawingId;
    }
  }
  return 0;
}

bool timelineActiveArtworkTransformAvailable(
  TimelinePanelState state,
  int activeCompositionId,
) {
  return timelineActiveLayerAcceptsBrushInput(state, activeCompositionId) &&
      timelineActiveDrawingId(state) > 0;
}
