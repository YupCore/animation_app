import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';

enum EngineMediaAlphaMode {
  opaque(0),
  straight(1),
  premultiplied(2);

  const EngineMediaAlphaMode(this.value);
  final int value;

  static EngineMediaAlphaMode fromValue(int value) {
    for (final mode in EngineMediaAlphaMode.values) {
      if (mode.value == value) {
        return mode;
      }
    }
    throw const FormatException('unsupported media alpha mode');
  }
}

enum EngineMediaTimingMode {
  preserveSourceTiming(0),
  useCompositionFps(1),
  interpretAsFps(2),
  stretchToLayerRange(3);

  const EngineMediaTimingMode(this.value);
  final int value;

  static EngineMediaTimingMode fromValue(int value) {
    for (final mode in EngineMediaTimingMode.values) {
      if (mode.value == value) {
        return mode;
      }
    }
    throw const FormatException('unsupported media timing mode');
  }
}

enum EngineMediaImportProbeKind {
  unsupported(0),
  staticImage(1),
  imageSequence(2),
  video(3),
  folderSequences(4),
  audio(5);

  const EngineMediaImportProbeKind(this.value);
  final int value;

  static EngineMediaImportProbeKind fromValue(int value) {
    for (final kind in EngineMediaImportProbeKind.values) {
      if (kind.value == value) {
        return kind;
      }
    }
    throw const FormatException('unsupported media import probe kind');
  }
}

class EngineMediaImportProbe {
  const EngineMediaImportProbe({
    required this.kind,
    required this.displayName,
    required this.sequenceCount,
    required this.width,
    required this.height,
  });

  final EngineMediaImportProbeKind kind;
  final String displayName;
  final int sequenceCount;
  final int width;
  final int height;

  bool get isSupported => kind != EngineMediaImportProbeKind.unsupported;
  bool get isVideo => kind == EngineMediaImportProbeKind.video;
  bool get isAudio => kind == EngineMediaImportProbeKind.audio;
  bool get isStill => kind == EngineMediaImportProbeKind.staticImage;
  bool get isSequence =>
      kind == EngineMediaImportProbeKind.imageSequence ||
      kind == EngineMediaImportProbeKind.folderSequences;
  bool get isSingleSequenceFolder =>
      kind == EngineMediaImportProbeKind.folderSequences && sequenceCount == 1;
  bool get isMultiSequenceFolder =>
      kind == EngineMediaImportProbeKind.folderSequences && sequenceCount > 1;

  static EngineMediaImportProbe fromMethodChannelMap(
    Map<dynamic, dynamic> map,
  ) {
    int readInt(String key) {
      final value = map[key];
      if (value is int) {
        return value;
      }
      throw FormatException('media import probe $key must be int');
    }

    final displayName = map['displayName'];
    if (displayName is! String) {
      throw const FormatException(
        'media import probe displayName must be string',
      );
    }
    return EngineMediaImportProbe(
      kind: EngineMediaImportProbeKind.fromValue(readInt('kind')),
      displayName: displayName,
      sequenceCount: readInt('sequenceCount'),
      width: readInt('width'),
      height: readInt('height'),
    );
  }
}

class EngineImportedMediaSource {
  const EngineImportedMediaSource({
    required this.sourceId,
    required this.sourceType,
    required this.timingMode,
    required this.alphaMode,
    required this.hasVideo,
    required this.hasAudio,
    required this.canCreateMediaLayer,
    required this.canCreateAudioLayer,
    this.audioStreamIndex = 0,
    required this.audioSampleRate,
    required this.audioChannelCount,
    required this.streamIndex,
    required this.width,
    required this.height,
    required this.sourceFpsNumerator,
    required this.sourceFpsDenominator,
    required this.interpretFpsNumerator,
    required this.interpretFpsDenominator,
    required this.durationFrames,
    required this.defaultLayerDurationFrames,
    required this.sourceInFrame,
    required this.sourceOutFrameExclusive,
    required this.sourceInSeconds,
    required this.sourceOutSeconds,
    required this.audioDurationSeconds,
    required this.playbackRate,
    required this.sourceRevision,
    required this.primaryUri,
    required this.displayName,
    required this.sequencePattern,
    required this.sequenceEntries,
  });

  final int sourceId;
  final EngineMediaSourceType sourceType;
  final EngineMediaTimingMode timingMode;
  final EngineMediaAlphaMode alphaMode;
  final bool hasVideo;
  final bool hasAudio;
  final bool canCreateMediaLayer;
  final bool canCreateAudioLayer;
  final int audioStreamIndex;
  final int audioSampleRate;
  final int audioChannelCount;
  final int streamIndex;
  final int width;
  final int height;
  final int sourceFpsNumerator;
  final int sourceFpsDenominator;
  final int interpretFpsNumerator;
  final int interpretFpsDenominator;
  final int durationFrames;
  final int defaultLayerDurationFrames;
  final int sourceInFrame;
  final int sourceOutFrameExclusive;
  final double sourceInSeconds;
  final double sourceOutSeconds;
  final double audioDurationSeconds;
  final double playbackRate;
  final int sourceRevision;
  final String primaryUri;
  final String displayName;
  final String sequencePattern;
  final List<String> sequenceEntries;

  int get resolvedLayerDurationFrames => defaultLayerDurationFrames > 0
      ? defaultLayerDurationFrames
      : durationFrames;

  Map<String, Object?> toMethodChannelPayload() => <String, Object?>{
    'sourceId': sourceId,
    'sourceType': sourceType.value,
    'timingMode': timingMode.value,
    'alphaMode': alphaMode.value,
    'hasVideo': hasVideo,
    'hasAudio': hasAudio,
    'canCreateMediaLayer': canCreateMediaLayer,
    'canCreateAudioLayer': canCreateAudioLayer,
    'audioStreamIndex': audioStreamIndex,
    'audioSampleRate': audioSampleRate,
    'audioChannelCount': audioChannelCount,
    'streamIndex': streamIndex,
    'width': width,
    'height': height,
    'sourceFpsNumerator': sourceFpsNumerator,
    'sourceFpsDenominator': sourceFpsDenominator,
    'interpretFpsNumerator': interpretFpsNumerator,
    'interpretFpsDenominator': interpretFpsDenominator,
    'durationFrames': durationFrames,
    'defaultLayerDurationFrames': defaultLayerDurationFrames,
    'sourceInFrame': sourceInFrame,
    'sourceOutFrameExclusive': sourceOutFrameExclusive,
    'sourceInSeconds': sourceInSeconds,
    'sourceOutSeconds': sourceOutSeconds,
    'audioDurationSeconds': audioDurationSeconds,
    'playbackRate': playbackRate,
    'sourceRevision': sourceRevision,
    'primaryUri': primaryUri,
    'displayName': displayName,
    'sequencePattern': sequencePattern,
    'sequenceEntries': sequenceEntries,
  };

  static EngineImportedMediaSource fromMethodChannelMap(
    Map<dynamic, dynamic> map,
  ) {
    int readInt(String key) {
      final value = map[key];
      if (value is int) {
        return value;
      }
      throw FormatException('imported media $key must be int');
    }

    double readDouble(String key) {
      final value = map[key];
      if (value is num) {
        return value.toDouble();
      }
      throw FormatException('imported media $key must be numeric');
    }

    String readString(String key) {
      final value = map[key];
      if (value is String) {
        return value;
      }
      throw FormatException('imported media $key must be string');
    }

    bool readBool(String key) {
      final value = map[key];
      if (value is bool) {
        return value;
      }
      throw FormatException('imported media $key must be bool');
    }

    List<String> readStringList(String key) {
      final value = map[key];
      if (value is! List) {
        throw FormatException('imported media $key must be list');
      }
      return List<String>.unmodifiable([
        for (final entry in value)
          if (entry is String)
            entry
          else
            throw FormatException('imported media $key entries must be string'),
      ]);
    }

    return EngineImportedMediaSource(
      sourceId: readInt('sourceId'),
      sourceType: EngineMediaSourceType.fromValue(readInt('sourceType')),
      timingMode: EngineMediaTimingMode.fromValue(readInt('timingMode')),
      alphaMode: EngineMediaAlphaMode.fromValue(readInt('alphaMode')),
      hasVideo: readBool('hasVideo'),
      hasAudio: readBool('hasAudio'),
      canCreateMediaLayer: readBool('canCreateMediaLayer'),
      canCreateAudioLayer: readBool('canCreateAudioLayer'),
      audioStreamIndex: readInt('audioStreamIndex'),
      audioSampleRate: readInt('audioSampleRate'),
      audioChannelCount: readInt('audioChannelCount'),
      streamIndex: readInt('streamIndex'),
      width: readInt('width'),
      height: readInt('height'),
      sourceFpsNumerator: readInt('sourceFpsNumerator'),
      sourceFpsDenominator: readInt('sourceFpsDenominator'),
      interpretFpsNumerator: readInt('interpretFpsNumerator'),
      interpretFpsDenominator: readInt('interpretFpsDenominator'),
      durationFrames: readInt('durationFrames'),
      defaultLayerDurationFrames: readInt('defaultLayerDurationFrames'),
      sourceInFrame: readInt('sourceInFrame'),
      sourceOutFrameExclusive: readInt('sourceOutFrameExclusive'),
      sourceInSeconds: readDouble('sourceInSeconds'),
      sourceOutSeconds: readDouble('sourceOutSeconds'),
      audioDurationSeconds: readDouble('audioDurationSeconds'),
      playbackRate: readDouble('playbackRate'),
      sourceRevision: readInt('sourceRevision'),
      primaryUri: readString('primaryUri'),
      displayName: readString('displayName'),
      sequencePattern: readString('sequencePattern'),
      sequenceEntries: readStringList('sequenceEntries'),
    );
  }

  @override
  bool operator ==(Object other) {
    return other is EngineImportedMediaSource &&
        other.sourceId == sourceId &&
        other.sourceType == sourceType &&
        other.timingMode == timingMode &&
        other.alphaMode == alphaMode &&
        other.hasVideo == hasVideo &&
        other.hasAudio == hasAudio &&
        other.canCreateMediaLayer == canCreateMediaLayer &&
        other.canCreateAudioLayer == canCreateAudioLayer &&
        other.audioStreamIndex == audioStreamIndex &&
        other.audioSampleRate == audioSampleRate &&
        other.audioChannelCount == audioChannelCount &&
        other.streamIndex == streamIndex &&
        other.width == width &&
        other.height == height &&
        other.sourceFpsNumerator == sourceFpsNumerator &&
        other.sourceFpsDenominator == sourceFpsDenominator &&
        other.interpretFpsNumerator == interpretFpsNumerator &&
        other.interpretFpsDenominator == interpretFpsDenominator &&
        other.durationFrames == durationFrames &&
        other.defaultLayerDurationFrames == defaultLayerDurationFrames &&
        other.sourceInFrame == sourceInFrame &&
        other.sourceOutFrameExclusive == sourceOutFrameExclusive &&
        other.sourceInSeconds == sourceInSeconds &&
        other.sourceOutSeconds == sourceOutSeconds &&
        other.audioDurationSeconds == audioDurationSeconds &&
        other.playbackRate == playbackRate &&
        other.sourceRevision == sourceRevision &&
        other.primaryUri == primaryUri &&
        other.displayName == displayName &&
        other.sequencePattern == sequencePattern &&
        _listEquals(other.sequenceEntries, sequenceEntries);
  }

  @override
  int get hashCode => Object.hashAll([
    sourceId,
    sourceType,
    timingMode,
    alphaMode,
    hasVideo,
    hasAudio,
    canCreateMediaLayer,
    canCreateAudioLayer,
    audioStreamIndex,
    audioSampleRate,
    audioChannelCount,
    streamIndex,
    width,
    height,
    sourceFpsNumerator,
    sourceFpsDenominator,
    interpretFpsNumerator,
    interpretFpsDenominator,
    durationFrames,
    defaultLayerDurationFrames,
    sourceInFrame,
    sourceOutFrameExclusive,
    sourceInSeconds,
    sourceOutSeconds,
    audioDurationSeconds,
    playbackRate,
    sourceRevision,
    primaryUri,
    displayName,
    sequencePattern,
    Object.hashAll(sequenceEntries),
  ]);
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

  static EngineMissingMediaLayer fromMethodChannelMap(
    Map<dynamic, dynamic> map,
  ) {
    final compositionId = map['compositionId'];
    final layerId = map['layerId'];
    final layerName = map['layerName'];
    final sourceUri = map['sourceUri'];
    if (compositionId is! int || compositionId <= 0) {
      throw const FormatException('missing media compositionId must be > 0');
    }
    if (layerId is! int || layerId <= 0) {
      throw const FormatException('missing media layerId must be > 0');
    }
    if (layerName is! String || layerName.trim().isEmpty) {
      throw const FormatException('missing media layerName missing');
    }
    if (sourceUri is! String) {
      throw const FormatException('missing media sourceUri must be string');
    }
    return EngineMissingMediaLayer(
      compositionId: compositionId,
      layerId: layerId,
      layerName: layerName,
      sourceUri: sourceUri,
    );
  }

  @override
  bool operator ==(Object other) {
    return other is EngineMissingMediaLayer &&
        other.compositionId == compositionId &&
        other.layerId == layerId &&
        other.layerName == layerName &&
        other.sourceUri == sourceUri;
  }

  @override
  int get hashCode => Object.hash(compositionId, layerId, layerName, sourceUri);
}

bool _listEquals<T>(List<T> left, List<T> right) {
  if (identical(left, right)) {
    return true;
  }
  if (left.length != right.length) {
    return false;
  }
  for (var index = 0; index < left.length; index += 1) {
    if (left[index] != right[index]) {
      return false;
    }
  }
  return true;
}
