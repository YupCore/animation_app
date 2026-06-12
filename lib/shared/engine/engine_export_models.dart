import 'package:flutter/services.dart';

enum EngineMediaExportContainer {
  mp4('mp4', 'MP4'),
  webm('webm', 'WebM');

  const EngineMediaExportContainer(this.id, this.label);

  final String id;
  final String label;

  static EngineMediaExportContainer fromId(String id) {
    for (final container in EngineMediaExportContainer.values) {
      if (container.id == id) {
        return container;
      }
    }
    throw FormatException('Unknown export container id: $id');
  }
}

enum EngineMediaExportCodec {
  h264('h264', 'H.264'),
  av1('av1', 'AV1'),
  vp8('vp8', 'VP8'),
  vp9('vp9', 'VP9');

  const EngineMediaExportCodec(this.id, this.label);

  final String id;
  final String label;

  static EngineMediaExportCodec fromId(String id) {
    for (final codec in EngineMediaExportCodec.values) {
      if (codec.id == id) {
        return codec;
      }
    }
    throw FormatException('Unknown export codec id: $id');
  }

  bool isSupportedIn(EngineMediaExportContainer container) {
    switch (container) {
      case EngineMediaExportContainer.mp4:
        return this == EngineMediaExportCodec.h264 ||
            this == EngineMediaExportCodec.av1;
      case EngineMediaExportContainer.webm:
        return this == EngineMediaExportCodec.vp8 ||
            this == EngineMediaExportCodec.vp9 ||
            this == EngineMediaExportCodec.av1;
    }
  }
}

enum EngineMediaExportEncoderMode {
  auto('auto', 'Auto'),
  hardware('hardware', 'Hardware'),
  software('software', 'Software');

  const EngineMediaExportEncoderMode(this.id, this.label);

  final String id;
  final String label;

  static EngineMediaExportEncoderMode fromId(String id) {
    for (final mode in EngineMediaExportEncoderMode.values) {
      if (mode.id == id) {
        return mode;
      }
    }
    throw FormatException('Unknown export encoder mode id: $id');
  }
}

enum EngineMediaExportRateControl {
  cbr('cbr', 'CBR'),
  vbr('vbr', 'VBR'),
  cq('cq', 'Constant Quality');

  const EngineMediaExportRateControl(this.id, this.label);

  final String id;
  final String label;

  static EngineMediaExportRateControl fromId(String id) {
    for (final rateControl in EngineMediaExportRateControl.values) {
      if (rateControl.id == id) {
        return rateControl;
      }
    }
    throw FormatException('Unknown export rate control id: $id');
  }
}

enum EngineMediaExportEncoderFamily {
  hardware('hardware'),
  software('software');

  const EngineMediaExportEncoderFamily(this.id);

  final String id;

  static EngineMediaExportEncoderFamily fromId(String id) {
    for (final family in EngineMediaExportEncoderFamily.values) {
      if (family.id == id) {
        return family;
      }
    }
    throw FormatException('Unknown export encoder family id: $id');
  }
}

class EngineMediaExportEncoderDescriptor {
  const EngineMediaExportEncoderDescriptor({
    required this.id,
    required this.name,
    required this.family,
  });

  final String id;
  final String name;
  final EngineMediaExportEncoderFamily family;

  static EngineMediaExportEncoderDescriptor fromMethodChannelMap(
    Map<dynamic, dynamic> map,
  ) {
    return EngineMediaExportEncoderDescriptor(
      id: _readStringField(
        map,
        key: 'id',
        code: 'ENGINE_INVALID_RESPONSE',
        context: 'Export encoder',
      ),
      name: _readStringField(
        map,
        key: 'name',
        code: 'ENGINE_INVALID_RESPONSE',
        context: 'Export encoder',
      ),
      family: EngineMediaExportEncoderFamily.fromId(
        _readStringField(
          map,
          key: 'family',
          code: 'ENGINE_INVALID_RESPONSE',
          context: 'Export encoder',
        ),
      ),
    );
  }

  @override
  bool operator ==(Object other) {
    return other is EngineMediaExportEncoderDescriptor &&
        other.id == id &&
        other.name == name &&
        other.family == family;
  }

  @override
  int get hashCode => Object.hash(id, name, family);
}

class EngineMediaExportCapability {
  const EngineMediaExportCapability({
    required this.container,
    required this.codec,
    required this.hardwareEncoders,
    required this.softwareEncoders,
    required this.supportsAudio,
    this.audioEncoder,
  });

  final EngineMediaExportContainer container;
  final EngineMediaExportCodec codec;
  final List<EngineMediaExportEncoderDescriptor> hardwareEncoders;
  final List<EngineMediaExportEncoderDescriptor> softwareEncoders;
  final bool supportsAudio;
  final EngineMediaExportEncoderDescriptor? audioEncoder;

  bool get isUsable =>
      hardwareEncoders.isNotEmpty || softwareEncoders.isNotEmpty;

  bool get hasHardware => hardwareEncoders.isNotEmpty;

  static EngineMediaExportCapability fromMethodChannelMap(
    Map<dynamic, dynamic> map,
  ) {
    return EngineMediaExportCapability(
      container: EngineMediaExportContainer.fromId(
        _readStringField(
          map,
          key: 'container',
          code: 'ENGINE_INVALID_RESPONSE',
          context: 'Export capability',
        ),
      ),
      codec: EngineMediaExportCodec.fromId(
        _readStringField(
          map,
          key: 'codec',
          code: 'ENGINE_INVALID_RESPONSE',
          context: 'Export capability',
        ),
      ),
      hardwareEncoders: _readEncoderList(
        map,
        key: 'hardwareEncoders',
        context: 'Export capability',
      ),
      softwareEncoders: _readEncoderList(
        map,
        key: 'softwareEncoders',
        context: 'Export capability',
      ),
      supportsAudio: _readBoolField(
        map,
        key: 'supportsAudio',
        code: 'ENGINE_INVALID_RESPONSE',
        context: 'Export capability',
      ),
      audioEncoder: _readOptionalEncoder(
        map,
        key: 'audioEncoder',
        context: 'Export capability',
      ),
    );
  }

  @override
  bool operator ==(Object other) {
    return other is EngineMediaExportCapability &&
        other.container == container &&
        other.codec == codec &&
        _listEquals(other.hardwareEncoders, hardwareEncoders) &&
        _listEquals(other.softwareEncoders, softwareEncoders) &&
        other.supportsAudio == supportsAudio &&
        other.audioEncoder == audioEncoder;
  }

  @override
  int get hashCode => Object.hash(
    container,
    codec,
    Object.hashAll(hardwareEncoders),
    Object.hashAll(softwareEncoders),
    supportsAudio,
    audioEncoder,
  );
}

class EngineMediaExportCapabilities {
  const EngineMediaExportCapabilities({required this.capabilities});

  final List<EngineMediaExportCapability> capabilities;

  EngineMediaExportCapability? findCapability({
    required EngineMediaExportContainer container,
    required EngineMediaExportCodec codec,
  }) {
    for (final capability in capabilities) {
      if (capability.container == container && capability.codec == codec) {
        return capability;
      }
    }
    return null;
  }

  static EngineMediaExportCapabilities fromMethodChannelResult(Object? result) {
    if (result is! Map) {
      throw PlatformException(
        code: 'ENGINE_INVALID_RESPONSE',
        message: 'Export capabilities response has unexpected shape.',
        details: result,
      );
    }
    final rawCapabilities = result['capabilities'];
    if (rawCapabilities is! List) {
      throw PlatformException(
        code: 'ENGINE_INVALID_RESPONSE',
        message: 'Export capabilities response missing capabilities list.',
        details: result,
      );
    }
    return EngineMediaExportCapabilities(
      capabilities: List<EngineMediaExportCapability>.unmodifiable([
        for (final entry in rawCapabilities)
          if (entry is Map)
            EngineMediaExportCapability.fromMethodChannelMap(entry)
          else
            throw PlatformException(
              code: 'ENGINE_INVALID_RESPONSE',
              message: 'Export capabilities response entries must be maps.',
              details: entry,
            ),
      ]),
    );
  }

  @override
  bool operator ==(Object other) {
    return other is EngineMediaExportCapabilities &&
        _listEquals(other.capabilities, capabilities);
  }

  @override
  int get hashCode => Object.hashAll(capabilities);
}

class EngineMediaExportRequest {
  const EngineMediaExportRequest({
    required this.compositionId,
    required this.outputPath,
    required this.container,
    required this.codec,
    required this.encoderMode,
    required this.rateControl,
    required this.bitrateMbps,
    required this.includeAudio,
  });

  final int compositionId;
  final String outputPath;
  final EngineMediaExportContainer container;
  final EngineMediaExportCodec codec;
  final EngineMediaExportEncoderMode encoderMode;
  final EngineMediaExportRateControl rateControl;
  final double bitrateMbps;
  final bool includeAudio;

  Map<String, Object?> toMethodChannelPayload() => <String, Object?>{
    'compositionId': compositionId,
    'outputPath': outputPath,
    'container': container.id,
    'codec': codec.id,
    'encoderMode': encoderMode.id,
    'rateControl': rateControl.id,
    'bitrateMbps': bitrateMbps,
    'includeAudio': includeAudio,
  };
}

enum EngineMediaExportEventKind {
  started('started'),
  progress('progress'),
  completed('completed'),
  failed('failed');

  const EngineMediaExportEventKind(this.id);

  final String id;

  static EngineMediaExportEventKind fromId(String id) {
    for (final kind in EngineMediaExportEventKind.values) {
      if (kind.id == id) {
        return kind;
      }
    }
    throw FormatException('Unknown export event type: $id');
  }
}

sealed class EngineMediaExportEvent {
  const EngineMediaExportEvent({
    required this.kind,
    required this.compositionId,
    required this.outputPath,
    required this.progress,
    this.errorText,
  });

  final EngineMediaExportEventKind kind;
  final int compositionId;
  final String outputPath;
  final double progress;
  final String? errorText;

  static EngineMediaExportEvent fromEvent(Object? event) {
    if (event is! Map) {
      throw PlatformException(
        code: 'ENGINE_INVALID_EXPORT_EVENT',
        message: 'Export event has unexpected shape.',
        details: event,
      );
    }
    final kind = EngineMediaExportEventKind.fromId(
      _readStringField(
        event,
        key: 'type',
        code: 'ENGINE_INVALID_EXPORT_EVENT',
        context: 'Export event',
      ),
    );
    final compositionId = _readIntField(
      event,
      key: 'compositionId',
      code: 'ENGINE_INVALID_EXPORT_EVENT',
      context: 'Export event',
    );
    final outputPath = _readStringField(
      event,
      key: 'outputPath',
      code: 'ENGINE_INVALID_EXPORT_EVENT',
      context: 'Export event',
    );
    final progress = _readDoubleField(
      event,
      key: 'progress',
      code: 'ENGINE_INVALID_EXPORT_EVENT',
      context: 'Export event',
    ).clamp(0.0, 1.0);
    final errorText = kind == EngineMediaExportEventKind.failed
        ? _readStringField(
            event,
            key: 'errorText',
            code: 'ENGINE_INVALID_EXPORT_EVENT',
            context: 'Export event',
          )
        : null;
    switch (kind) {
      case EngineMediaExportEventKind.started:
        return EngineMediaExportStartedEvent(
          compositionId: compositionId,
          outputPath: outputPath,
          progress: progress,
        );
      case EngineMediaExportEventKind.progress:
        return EngineMediaExportProgressEvent(
          compositionId: compositionId,
          outputPath: outputPath,
          progress: progress,
        );
      case EngineMediaExportEventKind.completed:
        return EngineMediaExportCompletedEvent(
          compositionId: compositionId,
          outputPath: outputPath,
          progress: 1.0,
        );
      case EngineMediaExportEventKind.failed:
        return EngineMediaExportFailedEvent(
          compositionId: compositionId,
          outputPath: outputPath,
          progress: progress,
          errorText: errorText,
        );
    }
  }
}

class EngineMediaExportStartedEvent extends EngineMediaExportEvent {
  const EngineMediaExportStartedEvent({
    required super.compositionId,
    required super.outputPath,
    required super.progress,
  }) : super(kind: EngineMediaExportEventKind.started);
}

class EngineMediaExportProgressEvent extends EngineMediaExportEvent {
  const EngineMediaExportProgressEvent({
    required super.compositionId,
    required super.outputPath,
    required super.progress,
  }) : super(kind: EngineMediaExportEventKind.progress);
}

class EngineMediaExportCompletedEvent extends EngineMediaExportEvent {
  const EngineMediaExportCompletedEvent({
    required super.compositionId,
    required super.outputPath,
    required super.progress,
  }) : super(kind: EngineMediaExportEventKind.completed);
}

class EngineMediaExportFailedEvent extends EngineMediaExportEvent {
  const EngineMediaExportFailedEvent({
    required super.compositionId,
    required super.outputPath,
    required super.progress,
    super.errorText,
  }) : super(kind: EngineMediaExportEventKind.failed);
}

List<EngineMediaExportEncoderDescriptor> _readEncoderList(
  Map<dynamic, dynamic> map, {
  required String key,
  required String context,
}) {
  final rawValue = map[key];
  if (rawValue is! List) {
    throw PlatformException(
      code: 'ENGINE_INVALID_RESPONSE',
      message: '$context missing $key list.',
      details: rawValue,
    );
  }
  return List<EngineMediaExportEncoderDescriptor>.unmodifiable([
    for (final entry in rawValue)
      if (entry is Map)
        EngineMediaExportEncoderDescriptor.fromMethodChannelMap(entry)
      else
        throw PlatformException(
          code: 'ENGINE_INVALID_RESPONSE',
          message: '$context $key entries must be maps.',
          details: entry,
        ),
  ]);
}

EngineMediaExportEncoderDescriptor? _readOptionalEncoder(
  Map<dynamic, dynamic> map, {
  required String key,
  required String context,
}) {
  final rawValue = map[key];
  if (rawValue == null) {
    return null;
  }
  if (rawValue is! Map) {
    throw PlatformException(
      code: 'ENGINE_INVALID_RESPONSE',
      message: '$context $key entry must be a map.',
      details: rawValue,
    );
  }
  return EngineMediaExportEncoderDescriptor.fromMethodChannelMap(rawValue);
}

int _readIntField(
  Map<dynamic, dynamic> map, {
  required String key,
  required String code,
  required String context,
}) {
  final value = map[key];
  if (value is! int) {
    throw PlatformException(
      code: code,
      message: '$context missing integer $key.',
      details: value,
    );
  }
  return value;
}

double _readDoubleField(
  Map<dynamic, dynamic> map, {
  required String key,
  required String code,
  required String context,
}) {
  final rawValue = map[key];
  if (rawValue is int) {
    return rawValue.toDouble();
  }
  if (rawValue is double) {
    return rawValue;
  }
  throw PlatformException(
    code: code,
    message: '$context field "$key" must be numeric.',
    details: rawValue,
  );
}

bool _readBoolField(
  Map<dynamic, dynamic> map, {
  required String key,
  required String code,
  required String context,
}) {
  final value = map[key];
  if (value is! bool) {
    throw PlatformException(
      code: code,
      message: '$context missing bool $key.',
      details: value,
    );
  }
  return value;
}

String _readStringField(
  Map<dynamic, dynamic> map, {
  required String key,
  required String code,
  required String context,
}) {
  final value = map[key];
  if (value is! String) {
    throw PlatformException(
      code: code,
      message: '$context missing string $key.',
      details: value,
    );
  }
  return value;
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
