// Pure raster cel editing math used by `TimelinePanelController`'s cel
// action part. The functions take every input explicitly so they can be
// tested without spinning up a controller or an engine.
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';

/// Returns the cel selection that should be used for a copy/duplicate
/// command: the explicit selection if any, otherwise the single cel that
/// covers the playhead on the active layer.
List<TimelineCelSelection> effectiveTimelineCelSelection({
  required Set<TimelineCelSelection> selectedCels,
  required int activeLayerId,
  required int activeFrame,
  required Map<int, EngineRasterLayerTimelineSnapshot> timelinesByLayerId,
  required List<EngineLayerSnapshot> layers,
}) {
  if (selectedCels.isNotEmpty) {
    return sortTimelineCels(cels: selectedCels, layers: layers);
  }
  if (activeLayerId == 0) {
    return const [];
  }
  final timeline = timelinesByLayerId[activeLayerId];
  if (timeline == null) {
    return const [];
  }
  for (final exposure in timeline.exposures) {
    if (exposure.start <= activeFrame && exposure.endExclusive > activeFrame) {
      return [TimelineCelSelection.fromExposure(exposure)];
    }
  }
  return const [];
}

/// Sorts cels by timeline layer order, then by start frame. Layers that
/// are not present in [layers] are sorted to the end.
List<TimelineCelSelection> sortTimelineCels({
  required Iterable<TimelineCelSelection> cels,
  required List<EngineLayerSnapshot> layers,
}) {
  final layerOrder = {
    for (var index = 0; index < layers.length; index += 1)
      layers[index].id: index,
  };
  final sorted = cels.toList();
  sorted.sort((left, right) {
    final layerCompare = (layerOrder[left.layerId] ?? 999999).compareTo(
      layerOrder[right.layerId] ?? 999999,
    );
    if (layerCompare != 0) {
      return layerCompare;
    }
    return left.start.compareTo(right.start);
  });
  return List.unmodifiable(sorted);
}

/// Picks the clipboard anchor layer for a paste command. Prefers the
/// active layer if any of [cels] already lives there, otherwise the top
/// sorted cel.
int timelineCelClipboardAnchorLayerId({
  required Iterable<TimelineCelSelection> cels,
  required int activeLayerId,
  required List<EngineLayerSnapshot> layers,
}) {
  if (cels.any((cel) => cel.layerId == activeLayerId)) {
    return activeLayerId;
  }
  final sorted = sortTimelineCels(cels: cels, layers: layers);
  return sorted.isEmpty ? 0 : sorted.first.layerId;
}

/// Builds the spans for a paste at [targetFrame]. If the initial target
/// collides, walks nearby frames until it finds one that fits, then
/// returns the spans. Returns an empty list if no fit is found.
List<EngineRasterCelEditSpan> buildTimelinePasteSpans({
  required List<TimelineCelSelection> clipboard,
  required int clipboardAnchorLayerId,
  required int activeLayerId,
  required int targetFrame,
  required int durationFrames,
  required List<EngineLayerSnapshot> layers,
  required Map<int, EngineRasterLayerTimelineSnapshot> timelinesByLayerId,
}) {
  if (clipboard.isEmpty || activeLayerId == 0) {
    return const [];
  }
  final minStart = clipboard
      .map((cel) => cel.start)
      .reduce((left, right) => left < right ? left : right);
  final anchorSourceLayerId = clipboardAnchorLayerId == 0
      ? clipboard.first.layerId
      : clipboardAnchorLayerId;
  final activeLayerIndex = timelineLayerIndexOf(
    layerId: activeLayerId,
    layers: layers,
  );
  final anchorLayerIndex = timelineLayerIndexOf(
    layerId: anchorSourceLayerId,
    layers: layers,
  );
  if (activeLayerIndex < 0 || anchorLayerIndex < 0) {
    return const [];
  }
  final initialFrameDelta = targetFrame - minStart;
  for (final frameDelta in nearbyFrameDeltas(
    preferred: initialFrameDelta,
    durationFrames: durationFrames,
  )) {
    final spans = buildTimelineTargetSpans(
      cels: clipboard,
      frameDelta: frameDelta,
      layerDelta: activeLayerIndex - anchorLayerIndex,
      layers: layers,
    );
    if (spans.isNotEmpty &&
        timelineCelTargetsFit(
          spans: spans,
          ignoredSources: const {},
          timelinesByLayerId: timelinesByLayerId,
        )) {
      return spans;
    }
  }
  return const [];
}

/// Builds the spans for a move. Walks `frameDelta` neighbors so the move
/// can settle on a nearby non-colliding frame. Ignores [cels] when
/// checking target fit so the move does not collide with itself.
List<EngineRasterCelEditSpan> buildTimelineMoveSpans({
  required Iterable<TimelineCelSelection> cels,
  required int frameDelta,
  required int layerDelta,
  required List<EngineLayerSnapshot> layers,
  required Map<int, EngineRasterLayerTimelineSnapshot> timelinesByLayerId,
}) {
  final selected = Set<TimelineCelSelection>.of(cels);
  for (final candidateDelta in moveFrameDeltas(frameDelta)) {
    final spans = buildTimelineTargetSpans(
      cels: selected,
      frameDelta: candidateDelta,
      layerDelta: layerDelta,
      layers: layers,
    );
    if (spans.isNotEmpty &&
        timelineCelTargetsFit(
          spans: spans,
          ignoredSources: selected,
          timelinesByLayerId: timelinesByLayerId,
        )) {
      return spans;
    }
  }
  return const [];
}

/// Builds the spans for a delete. Each cel becomes a single source-only
/// span; the native engine drops the spans at the target range.
List<EngineRasterCelEditSpan> buildTimelineDeleteSpans({
  required Iterable<TimelineCelSelection> cels,
}) {
  return [
    for (final cel in cels)
      EngineRasterCelEditSpan(
        sourceLayerId: cel.layerId,
        sourceStartFrame: cel.start,
        sourceLength: cel.length,
        drawingId: cel.payloadId,
        targetLayerId: 0,
        targetStartFrame: 0,
        targetLength: cel.length,
      ),
  ];
}

/// Yields [preferred] first, then walks toward zero by ones. Used to
/// settle a move on a nearby non-colliding frame without skipping any
/// candidate.
Iterable<int> moveFrameDeltas(int preferred) sync* {
  yield preferred;
  if (preferred > 0) {
    for (var delta = preferred - 1; delta >= 0; delta -= 1) {
      yield delta;
    }
    return;
  }
  if (preferred < 0) {
    for (var delta = preferred + 1; delta <= 0; delta += 1) {
      yield delta;
    }
  }
}

/// Yields [preferred] first, then expands outward by frame distance up
/// to [durationFrames] in both directions. Used to settle a paste on a
/// nearby non-colliding frame.
Iterable<int> nearbyFrameDeltas({
  required int preferred,
  required int durationFrames,
}) sync* {
  yield preferred;
  final limit = durationFrames + 1;
  for (var distance = 1; distance <= limit; distance += 1) {
    yield preferred - distance;
    yield preferred + distance;
  }
}

/// Builds per-cel target spans with [frameDelta] / [layerDelta] applied.
/// Each input cel becomes one target span on the layer at
/// `sourceLayerIndex + layerDelta`. The span is dropped (and the whole
/// call returns an empty list) if:
///   - the source layer is not in [layers]
///   - the target layer is null or not a raster layer
///   - the target range falls outside the target layer's frame range
List<EngineRasterCelEditSpan> buildTimelineTargetSpans({
  required Iterable<TimelineCelSelection> cels,
  required int frameDelta,
  required int layerDelta,
  required List<EngineLayerSnapshot> layers,
}) {
  final spans = <EngineRasterCelEditSpan>[];
  for (final cel in cels) {
    final sourceLayerIndex = timelineLayerIndexOf(
      layerId: cel.layerId,
      layers: layers,
    );
    if (sourceLayerIndex < 0) {
      return const [];
    }
    final targetLayer = timelineLayerAtIndex(
      index: sourceLayerIndex + layerDelta,
      layers: layers,
    );
    if (targetLayer == null || targetLayer.kind != EngineLayerKind.raster) {
      return const [];
    }
    final targetStart = cel.start + frameDelta;
    if (targetStart < targetLayer.startFrame ||
        targetStart + cel.length > targetLayer.endFrameExclusive) {
      return const [];
    }
    spans.add(
      EngineRasterCelEditSpan(
        sourceLayerId: cel.layerId,
        sourceStartFrame: cel.start,
        sourceLength: cel.length,
        drawingId: cel.payloadId,
        targetLayerId: targetLayer.id,
        targetStartFrame: targetStart,
        targetLength: cel.length,
      ),
    );
  }
  return spans;
}

/// Returns true if no target span in [spans] overlaps an existing
/// exposure on its target layer, except exposures that match one of
/// [ignoredSources] (used by move to ignore the moving source spans).
bool timelineCelTargetsFit({
  required List<EngineRasterCelEditSpan> spans,
  required Set<TimelineCelSelection> ignoredSources,
  required Map<int, EngineRasterLayerTimelineSnapshot> timelinesByLayerId,
}) {
  for (final span in spans) {
    final timeline = timelinesByLayerId[span.targetLayerId];
    if (timeline == null) {
      return false;
    }
    for (final exposure in timeline.exposures) {
      final ignored = ignoredSources.any(
        (source) =>
            source.layerId == exposure.layerId &&
            source.start == exposure.start &&
            source.length == exposure.length &&
            source.payloadId == exposure.drawingId &&
            source.isBlank == exposure.isBlank,
      );
      if (ignored) {
        continue;
      }
      if (span.targetStartFrame < exposure.endExclusive &&
          span.targetStartFrame + span.targetLength > exposure.start) {
        return false;
      }
    }
  }
  return true;
}

/// Returns the index of the layer with [layerId] in [layers], or -1.
int timelineLayerIndexOf({
  required int layerId,
  required List<EngineLayerSnapshot> layers,
}) {
  return layers.indexWhere((layer) => layer.id == layerId);
}

/// Returns the layer at [index] in [layers], or null if out of bounds.
EngineLayerSnapshot? timelineLayerAtIndex({
  required int index,
  required List<EngineLayerSnapshot> layers,
}) {
  if (index < 0 || index >= layers.length) {
    return null;
  }
  return layers[index];
}
