import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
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

class EngineMissingMediaLayer {
  const EngineMissingMediaLayer({
    required this.compositionId,
    required this.layerId,
    required this.layerName,
    required this.sourceUri,
  });

  final int compositionId;
  final int layerId;
  final String layerName;
  final String sourceUri;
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

  List<EngineMissingMediaLayer> get layersWithMissingMedia => missingMediaLayers;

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
    final missingMedia = <EngineMissingMediaLayer>[];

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
        if (layer.kind == EngineLayerKind.media && layer.mediaMissing) {
          missingMedia.add(
            EngineMissingMediaLayer(
              compositionId: composition.id,
              layerId: layer.id,
              layerName: layer.name,
              sourceUri: '',
            ),
          );
        }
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

    final frames = <EngineFrameLibraryFrame>[];
    for (var index = 0; index < payloadOrder.length; index += 1) {
      final payloadId = payloadOrder[index];
      frames.add(
        EngineFrameLibraryFrame(
          payloadId: payloadId,
          ordinal: index,
          displayName: _formatFrameOrdinal(index),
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
      missingMediaLayers: List.unmodifiable(missingMedia),
    );
  }
}

String formatEngineFrameLibraryOrdinal(int ordinal) =>
    _formatFrameOrdinal(ordinal);

String _formatFrameOrdinal(int ordinal) => ordinal.toString().padLeft(4, '0');
