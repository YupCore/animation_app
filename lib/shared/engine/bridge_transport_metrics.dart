import 'dart:async';
import 'dart:developer' as developer;
import 'dart:io';

import 'package:animation_app/shared/env/env_truthy.dart';
import 'package:flutter/services.dart';

class BridgeTransportMetrics {
  BridgeTransportMetrics._();

  static const _category = 'bridge.transport';
  static const _lifecycle = MethodChannel('engine/lifecycle');
  static final bool _enabled =
      envTruthy(Platform.environment['ANIMATIONAPP_INPUT_DEBUG']) ||
      envTruthy(Platform.environment['ANIMATIONAPP_UNDO_DEBUG']);
  static final bool _bucketFillDebugEnabled =
      envTruthy(Platform.environment['ANIMATIONAPP_RENDER_DEBUG']);
  static final BridgeTransportMetrics instance = BridgeTransportMetrics._();
  static const Set<int> _undoCommandTypes = <int>{
    24, // deleteLayerForUndo
    25, // deleteCompositionForUndo
    26, // restoreUndoSnapshot
    27, // createBlankFrameForUndo
    28, // duplicateDrawingForUndo
    29, // undoFrameCreation
    30, // redoFrameCreation
    39, // insertHoldFrameForUndo
    40, // clearExposureForUndo
    41, // setRasterExposureFrameRangeForUndo
    42, // batchEditRasterExposuresForUndo
    43, // releaseNativeUndoToken
  };

  int _pointerEventsWindow = 0;
  int _stateCommandRequestBytesWindow = 0;
  int _stateCommandResponseBytesWindow = 0;
  int _undoCommandCountWindow = 0;
  int _undoCommandRequestBytesWindow = 0;
  int _undoCommandResponseBytesWindow = 0;
  int _undoCommandElapsedMicrosWindow = 0;
  DateTime _windowStartedAt = DateTime.now();

  void recordPointerEvent() {
    if (!_enabled) {
      return;
    }
    _pointerEventsWindow += 1;
    _flushIfWindowElapsed();
  }

  void recordDebug(String message) {
    if (!_enabled) {
      return;
    }
    _log(message);
  }

  void recordBucketFillDebug(String message) {
    if (!_bucketFillDebugEnabled) {
      return;
    }
    _log('bucket.fill.bridge $message');
  }

  void recordStateCommandBytes(int bytes) {
    if (!_enabled) {
      return;
    }
    _stateCommandRequestBytesWindow += bytes;
    _flushIfWindowElapsed();
  }

  void recordStateCommandRoundTrip({
    required int commandType,
    required String commandName,
    required int requestBytes,
    required int responseBytes,
    required int elapsedMicros,
  }) {
    if (!_enabled) {
      return;
    }
    _stateCommandRequestBytesWindow += requestBytes;
    _stateCommandResponseBytesWindow += responseBytes;
    if (_undoCommandTypes.contains(commandType)) {
      _undoCommandCountWindow += 1;
      _undoCommandRequestBytesWindow += requestBytes;
      _undoCommandResponseBytesWindow += responseBytes;
      _undoCommandElapsedMicrosWindow += elapsedMicros;
      _log(
        'undo_command=$commandName type=$commandType request_bytes=$requestBytes '
        'response_bytes=$responseBytes elapsed_ms='
        '${(elapsedMicros / 1000.0).toStringAsFixed(3)}',
      );
    }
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
    final undoAvgMs = _undoCommandCountWindow == 0
        ? 0.0
        : (_undoCommandElapsedMicrosWindow / _undoCommandCountWindow) / 1000.0;
    _log(
      'pointer_events_per_second=${pointerEventsPerSecond.toStringAsFixed(2)} '
      'state_command_request_bytes_per_second='
      '${(_stateCommandRequestBytesWindow / elapsedSeconds).toStringAsFixed(2)} '
      'state_command_response_bytes_per_second='
      '${(_stateCommandResponseBytesWindow / elapsedSeconds).toStringAsFixed(2)} '
      'undo_command_count=$_undoCommandCountWindow '
      'undo_request_bytes=$_undoCommandRequestBytesWindow '
      'undo_response_bytes=$_undoCommandResponseBytesWindow '
      'undo_avg_ms=${undoAvgMs.toStringAsFixed(3)}',
    );

    _pointerEventsWindow = 0;
    _stateCommandRequestBytesWindow = 0;
    _stateCommandResponseBytesWindow = 0;
    _undoCommandCountWindow = 0;
    _undoCommandRequestBytesWindow = 0;
    _undoCommandResponseBytesWindow = 0;
    _undoCommandElapsedMicrosWindow = 0;
    _windowStartedAt = now;
  }

  void _log(String message) {
    developer.log(message, name: _category);
    unawaited(
      _lifecycle
          .invokeMethod<void>('logMessage', <String, Object?>{
            'level': 0,
            'message': '[$_category] $message',
          })
          .catchError((_) {}),
    );
  }
}
