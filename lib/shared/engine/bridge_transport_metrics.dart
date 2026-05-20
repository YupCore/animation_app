import 'dart:developer' as developer;
import 'dart:io';

class BridgeTransportMetrics {
  BridgeTransportMetrics._();

  static const _category = 'bridge.transport';
  static final bool _enabled = _envTruthy(
    Platform.environment['ANIMATIONAPP_INPUT_DEBUG'],
  );
  static final BridgeTransportMetrics instance = BridgeTransportMetrics._();

  int _pointerEventsWindow = 0;
  int _stateCommandBytesWindow = 0;
  DateTime _windowStartedAt = DateTime.now();

  void recordPointerEvent() {
    if (!_enabled) {
      return;
    }
    _pointerEventsWindow += 1;
    _flushIfWindowElapsed();
  }

  void recordStateCommandBytes(int bytes) {
    if (!_enabled) {
      return;
    }
    _stateCommandBytesWindow += bytes;
    _flushIfWindowElapsed();
  }

  void _flushIfWindowElapsed() {
    final now = DateTime.now();
    final elapsedMs = now.difference(_windowStartedAt).inMilliseconds;
    if (elapsedMs < 1000) {
      return;
    }

    final elapsedSeconds = elapsedMs / 1000.0;
    final pointerEventsPerSecond = _pointerEventsWindow / elapsedSeconds;
    developer.log(
      'pointer_events_per_second=${pointerEventsPerSecond.toStringAsFixed(2)} '
      'state_command_bytes_per_second='
      '${(_stateCommandBytesWindow / elapsedSeconds).toStringAsFixed(2)}',
      name: _category,
    );

    _pointerEventsWindow = 0;
    _stateCommandBytesWindow = 0;
    _windowStartedAt = now;
  }

  static bool _envTruthy(String? value) {
    if (value == null || value.isEmpty) {
      return false;
    }
    switch (value.toLowerCase()) {
      case '1':
      case 'true':
      case 'yes':
      case 'on':
        return true;
      default:
        return false;
    }
  }
}
