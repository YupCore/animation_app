import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_media_models.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';

class EngineFrameLibraryPayload {
  const EngineFrameLibraryPayload({
    required this.payloadId,
    required this.width,
    required this.height,
  });

  final int payloadId;
  final int width;
  final int height;
}

class EngineFrameLibraryReference {
  const EngineFrameLibraryReference({
    required this.compositionId,
    required this.compositionName,
    required this.layerId,
    required this.layerName,
    required this.layerOrder,
    required this.startFrame,
    required this.length,
  });

  final int compositionId;
  final String compositionName;
  final int layerId;
  final String layerName;
  final int layerOrder;
  final int startFrame;
  final int length;

  int get endExclusive => startFrame + length;

  String get layerKey => '$compositionId:$layerId';
}

class EngineFrameLibraryFrame {
  const EngineFrameLibraryFrame({
    required this.payloadId,
    required this.ordinal,
    required this.displayName,
    required this.references,
  });

  final int payloadId;
  final int ordinal;
  final String displayName;
  final List<EngineFrameLibraryReference> references;

  bool get isSharedAcrossLayers =>
      references.map((reference) => reference.layerKey).toSet().length > 1;

  bool get isUnused => references.isEmpty;

  EngineFrameLibraryReference? get representativeReference =>
      references.isEmpty ? null : references.first;
}

class EngineFrameLibraryLayerFolder {
  const EngineFrameLibraryLayerFolder({
    required this.compositionId,
    required this.compositionName,
    required this.layerId,
    required this.layerName,
    required this.layerOrder,
    required this.frames,
  });

  final int compositionId;
  final String compositionName;
  final int layerId;
  final String layerName;
  final int layerOrder;
  final List<EngineFrameLibraryFrame> frames;

  String get displayName => layerName;
  String get layerKey => '$compositionId:$layerId';
}

class EngineFrameLibrarySnapshot {
  const EngineFrameLibrarySnapshot({
    required this.frames,
    required this.framesByPayloadId,
    required this.sharedFrames,
    required this.unusedFrames,
    required this.layerFolders,
    this.missingMediaLayers = const <EngineMissingMediaLayer>[],
  });

  final List<EngineFrameLibraryFrame> frames;
  final Map<int, EngineFrameLibraryFrame> framesByPayloadId;
  final List<EngineFrameLibraryFrame> sharedFrames;
  final List<EngineFrameLibraryFrame> unusedFrames;
  final List<EngineFrameLibraryLayerFolder> layerFolders;
  final List<EngineMissingMediaLayer> missingMediaLayers;

  List<EngineMissingMediaLayer> get layersWithMissingMedia =>
      missingMediaLayers;

  static const empty = EngineFrameLibrarySnapshot(
    frames: <EngineFrameLibraryFrame>[],
    framesByPayloadId: <int, EngineFrameLibraryFrame>{},
    sharedFrames: <EngineFrameLibraryFrame>[],
    unusedFrames: <EngineFrameLibraryFrame>[],
    layerFolders: <EngineFrameLibraryLayerFolder>[],
  );

  String? labelForPayload(int payloadId) =>
      framesByPayloadId[payloadId]?.displayName;

  static EngineFrameLibrarySnapshot build({
    required EngineProjectSnapshot project,
    required List<EngineFrameLibraryPayload> payloads,
    required Map<int, EngineCompositionLayerList> layersByCompositionId,
    required Map<int, EngineCompositionTimelineSnapshot>
    timelinesByCompositionId,
  }) {
    final referencesByPayload = <int, List<EngineFrameLibraryReference>>{};
    final payloadOrder = <int>[];
    final layerMetadata = <String, EngineFrameLibraryReference>{};
    // Per-layer exposure lists captured during collection so we can number
    // cels paint-layer-locally after all references are gathered.
    final exposuresByLayerKey = <String, List<EngineExposureSpanSnapshot>>{};

    for (final composition in project.compositions) {
      final layerList = layersByCompositionId[composition.id];
      final timeline = timelinesByCompositionId[composition.id];
      if (layerList == null) {
        continue;
      }
      final rasterTimelines =
          timeline?.rasterLayersByLayerId ??
          const <int, EngineRasterLayerTimelineSnapshot>{};
      for (final layer in layerList.layers) {
        if (layer.kind != EngineLayerKind.raster) {
          continue;
        }
        final layerKey = '${composition.id}:${layer.id}';
        layerMetadata.putIfAbsent(
          layerKey,
          () => EngineFrameLibraryReference(
            compositionId: composition.id,
            compositionName: composition.name,
            layerId: layer.id,
            layerName: layer.name,
            layerOrder: layer.order,
            startFrame: 0,
            length: 0,
          ),
        );
        final rasterTimeline = rasterTimelines[layer.id];
        if (rasterTimeline == null) {
          continue;
        }
        final sortedExposures = rasterTimeline.exposures.toList()
          ..sort((left, right) => left.start.compareTo(right.start));
        exposuresByLayerKey[layerKey] = sortedExposures;
        for (final exposure in sortedExposures) {
          if (exposure.isBlank) {
            continue;
          }
          if (!referencesByPayload.containsKey(exposure.drawingId)) {
            referencesByPayload[exposure.drawingId] =
                <EngineFrameLibraryReference>[];
            payloadOrder.add(exposure.drawingId);
          }
          final reference = EngineFrameLibraryReference(
            compositionId: composition.id,
            compositionName: composition.name,
            layerId: layer.id,
            layerName: layer.name,
            layerOrder: layer.order,
            startFrame: exposure.start,
            length: exposure.length,
          );
          referencesByPayload[exposure.drawingId]!.add(reference);
          layerMetadata.putIfAbsent(reference.layerKey, () => reference);
        }
      }
    }

    for (final payload in payloads) {
      if (!referencesByPayload.containsKey(payload.payloadId)) {
        referencesByPayload[payload.payloadId] =
            <EngineFrameLibraryReference>[];
        payloadOrder.add(payload.payloadId);
      }
    }

    // Sort layer keys up front: this drives both per-layer cel numbering and
    // folder ordering, so a layer's first cel always gets ordinal 0.
    final sortedLayerKeys = layerMetadata.keys.toList()
      ..sort((leftKey, rightKey) {
        final left = layerMetadata[leftKey]!;
        final right = layerMetadata[rightKey]!;
        final compCompare = left.compositionId.compareTo(right.compositionId);
        if (compCompare != 0) {
          return compCompare;
        }
        return left.layerOrder.compareTo(right.layerOrder);
      });

    // Cels are numbered per paint layer, not globally. Walk layers in display
    // order and assign 0..N within each layer keyed by exposure start frame.
    // Shared payloads (referenced by more than one layer) take the ordinal of
    // the first layer they appear in.
    final ordinalByPayload = <int, int>{};
    for (final layerKey in sortedLayerKeys) {
      final layerExposures = exposuresByLayerKey[layerKey] ?? const [];
      var nextOrdinal = 0;
      for (final exposure in layerExposures) {
        if (exposure.isBlank) {
          continue;
        }
        if (ordinalByPayload.containsKey(exposure.drawingId)) {
          continue;
        }
        ordinalByPayload[exposure.drawingId] = nextOrdinal;
        nextOrdinal += 1;
      }
    }
    // Payloads that exist but have no exposure reference (e.g. imported but
    // unused) keep their global creation order so labels stay stable.
    var fallbackOrdinal = 0;
    for (final payloadId in payloadOrder) {
      if (ordinalByPayload.containsKey(payloadId)) {
        continue;
      }
      ordinalByPayload[payloadId] = fallbackOrdinal;
      fallbackOrdinal += 1;
    }

    final frames = <EngineFrameLibraryFrame>[];
    for (var index = 0; index < payloadOrder.length; index += 1) {
      final payloadId = payloadOrder[index];
      final ordinal = ordinalByPayload[payloadId] ?? index;
      frames.add(
        EngineFrameLibraryFrame(
          payloadId: payloadId,
          ordinal: ordinal,
          displayName: _formatFrameOrdinal(ordinal),
          references: List.unmodifiable(
            referencesByPayload[payloadId] ?? const [],
          ),
        ),
      );
    }

    final framesByPayloadId = {
      for (final frame in frames) frame.payloadId: frame,
    };
    final sharedFrames = frames
        .where((frame) => frame.isSharedAcrossLayers)
        .toList(growable: false);

    final framesByLayerKey = <String, List<EngineFrameLibraryFrame>>{};
    final unusedFrames = <EngineFrameLibraryFrame>[];
    for (final frame in frames) {
      if (frame.isUnused) {
        unusedFrames.add(frame);
        continue;
      }
      if (frame.isSharedAcrossLayers) {
        continue;
      }
      final layerKey = frame.representativeReference!.layerKey;
      framesByLayerKey.putIfAbsent(layerKey, () => []).add(frame);
    }

    final folders = <EngineFrameLibraryLayerFolder>[];
    for (final layerKey in sortedLayerKeys) {
      final reference = layerMetadata[layerKey]!;
      final layerFrames = framesByLayerKey[layerKey] ?? const [];
      folders.add(
        EngineFrameLibraryLayerFolder(
          compositionId: reference.compositionId,
          compositionName: reference.compositionName,
          layerId: reference.layerId,
          layerName: reference.layerName,
          layerOrder: reference.layerOrder,
          frames: List.unmodifiable(layerFrames),
        ),
      );
    }

    return EngineFrameLibrarySnapshot(
      frames: List.unmodifiable(frames),
      framesByPayloadId: Map.unmodifiable(framesByPayloadId),
      sharedFrames: List.unmodifiable(sharedFrames),
      unusedFrames: List.unmodifiable(unusedFrames),
      layerFolders: List.unmodifiable(folders),
      missingMediaLayers: List.unmodifiable(project.missingMediaLayers),
    );
  }
}

String formatEngineFrameLibraryOrdinal(int ordinal) =>
    _formatFrameOrdinal(ordinal);

String _formatFrameOrdinal(int ordinal) => ordinal.toString().padLeft(4, '0');
