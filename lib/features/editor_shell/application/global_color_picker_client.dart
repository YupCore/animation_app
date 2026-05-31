import 'package:animation_app/features/toolbar/domain/editor_color.dart';
import 'package:animation_app/shared/engine/bridge_transport_metrics.dart';
import 'package:flutter/services.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

final globalColorPickerClientProvider = Provider<GlobalColorPickerClient>(
  (ref) => const MethodChannelGlobalColorPickerClient(),
);

abstract class GlobalColorPickerClient {
  const GlobalColorPickerClient();

  Future<EditorColor?> pickGlobalColor();

  Future<bool> isGlobalColorPickerActive() async => false;

  Future<bool> cancelGlobalColorPick() async => false;
}

class MethodChannelGlobalColorPickerClient extends GlobalColorPickerClient {
  const MethodChannelGlobalColorPickerClient({
    MethodChannel channel = const MethodChannel('platform/color_picker'),
  }) : _channel = channel;

  final MethodChannel _channel;

  static Future<EditorColor?>? _activePick;

  @override
  Future<EditorColor?> pickGlobalColor() async {
    _debugLog('pick requested activePick=${_activePick != null}');
    if (_activePick != null) {
      _debugLog('pick ignored because Dart pick is already active');
      return null;
    }

    final pick = _pickGlobalColor();
    _activePick = pick;
    try {
      return await pick;
    } finally {
      if (identical(_activePick, pick)) {
        _activePick = null;
        _debugLog('pick cleared Dart active flag');
      }
    }
  }

  Future<EditorColor?> _pickGlobalColor() async {
    final Object? result;
    try {
      _debugLog('channel invoke pickGlobalColor');
      result = await _channel.invokeMethod<Object?>('pickGlobalColor');
    } on PlatformException catch (error) {
      _debugLog(
        'channel pickGlobalColor error code=${error.code} message=${error.message}',
      );
      if (error.code == 'PICKER_BUSY') {
        return null;
      }
      rethrow;
    }
    if (result == null) {
      _debugLog('channel pickGlobalColor completed cancelled/null');
      return null;
    }
    if (result is int) {
      final color = EditorColor(0xFF000000 | (result & 0x00FFFFFF));
      _debugLog(
        'channel pickGlobalColor completed argb=0x${color.argb.toRadixString(16).padLeft(8, '0')}',
      );
      return color;
    }
    _debugLog(
      'channel pickGlobalColor invalid response type=${result.runtimeType}',
    );
    throw PlatformException(
      code: 'PICKER_INVALID_RESPONSE',
      message: 'Global color picker returned an unexpected response.',
      details: result,
    );
  }

  @override
  Future<bool> isGlobalColorPickerActive() async {
    if (_activePick != null) {
      _debugLog('status active from Dart active flag');
      return true;
    }
    _debugLog('channel invoke isGlobalColorPickerActive');
    final result = await _channel.invokeMethod<Object?>(
      'isGlobalColorPickerActive',
    );
    if (result is bool) {
      _debugLog('status native active=$result');
      return result;
    }
    _debugLog('status invalid response type=${result.runtimeType}');
    throw PlatformException(
      code: 'PICKER_INVALID_RESPONSE',
      message: 'Global color picker status returned an unexpected response.',
      details: result,
    );
  }

  @override
  Future<bool> cancelGlobalColorPick() async {
    _debugLog('channel invoke cancelGlobalColorPick');
    final result = await _channel.invokeMethod<Object?>(
      'cancelGlobalColorPick',
    );
    if (result is bool) {
      _debugLog('cancel native result=$result');
      return result;
    }
    _debugLog('cancel invalid response type=${result.runtimeType}');
    throw PlatformException(
      code: 'PICKER_INVALID_RESPONSE',
      message: 'Global color picker cancel returned an unexpected response.',
      details: result,
    );
  }

  void _debugLog(String message) {
    BridgeTransportMetrics.instance.recordDebug(
      'global_color_picker.client $message',
    );
  }
}
