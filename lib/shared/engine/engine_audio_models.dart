import 'package:flutter/services.dart';

enum EngineAudioPlaybackState {
  stopped(0),
  playing(1),
  paused(2);

  const EngineAudioPlaybackState(this.value);
  final int value;

  static EngineAudioPlaybackState fromValue(int value) {
    for (final state in EngineAudioPlaybackState.values) {
      if (state.value == value) {
        return state;
      }
    }
    throw PlatformException(
      code: 'ENGINE_INVALID_RESPONSE',
      message: 'Unknown engine audio playback state: $value',
    );
  }
}

class EngineAudioPlaybackStatus {
  const EngineAudioPlaybackStatus({
    required this.deviceReady,
    required this.state,
    required this.timelineSampleCursor,
    required this.timelineSeconds,
    required this.underrunCount,
  });

  final bool deviceReady;
  final EngineAudioPlaybackState state;
  final int timelineSampleCursor;
  final double timelineSeconds;
  final int underrunCount;

  static EngineAudioPlaybackStatus fromMethodChannelResult(Object? result) {
    if (result is! Map) {
      throw PlatformException(
        code: 'ENGINE_INVALID_RESPONSE',
        message: 'Engine audio playback status has unexpected shape.',
        details: result,
      );
    }
    final deviceReady = result['deviceReady'];
    final state = result['state'];
    final timelineSampleCursor = result['timelineSampleCursor'];
    final timelineSeconds = result['timelineSeconds'];
    final underrunCount = result['underrunCount'];
    if (deviceReady is! bool ||
        state is! int ||
        timelineSampleCursor is! int ||
        timelineSeconds is! double ||
        underrunCount is! int) {
      throw PlatformException(
        code: 'ENGINE_INVALID_RESPONSE',
        message: 'Engine audio playback status missing fields.',
        details: result,
      );
    }
    return EngineAudioPlaybackStatus(
      deviceReady: deviceReady,
      state: EngineAudioPlaybackState.fromValue(state),
      timelineSampleCursor: timelineSampleCursor,
      timelineSeconds: timelineSeconds,
      underrunCount: underrunCount,
    );
  }
}
