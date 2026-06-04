import 'package:flutter/services.dart';

class EnginePresentationEvent {
  const EnginePresentationEvent({
    required this.compositionId,
    required this.frameIndex,
    required this.renderTimeUs,
    required this.readbackTimeUs,
    required this.publishTimeUs,
    required this.contentRendered,
    required this.reason,
  });

  final int compositionId;
  final int frameIndex;
  final int renderTimeUs;
  final int readbackTimeUs;
  final int publishTimeUs;
  final bool contentRendered;
  final String reason;

  static EnginePresentationEvent fromEvent(Object? event) {
    if (event is! Map) {
      throw PlatformException(
        code: 'ENGINE_INVALID_EVENT',
        message: 'Presentation event has unexpected shape.',
        details: event,
      );
    }
    return EnginePresentationEvent(
      compositionId: _readInt(event, 'compositionId'),
      frameIndex: _readInt(event, 'frameIndex'),
      renderTimeUs: _readInt(event, 'renderTimeUs'),
      readbackTimeUs: _readInt(event, 'readbackTimeUs'),
      publishTimeUs: _readInt(event, 'publishTimeUs'),
      contentRendered: _readBool(event, 'contentRendered'),
      reason: _readString(event, 'reason'),
    );
  }
}

int _readInt(Map<dynamic, dynamic> map, String key) {
  final value = map[key];
  if (value is! int) {
    throw PlatformException(
      code: 'ENGINE_INVALID_EVENT',
      message: 'Presentation event missing integer $key.',
      details: value,
    );
  }
  return value;
}

String _readString(Map<dynamic, dynamic> map, String key) {
  final value = map[key];
  if (value is! String) {
    throw PlatformException(
      code: 'ENGINE_INVALID_EVENT',
      message: 'Presentation event missing string $key.',
      details: value,
    );
  }
  return value;
}

bool _readBool(Map<dynamic, dynamic> map, String key) {
  final value = map[key];
  if (value is! bool) {
    throw PlatformException(
      code: 'ENGINE_INVALID_EVENT',
      message: 'Presentation event missing bool $key.',
      details: value,
    );
  }
  return value;
}
