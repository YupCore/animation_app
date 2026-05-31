import 'package:animation_app/features/toolbar/domain/editor_color.dart';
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
    if (_activePick != null) {
      return null;
    }

    final pick = _pickGlobalColor();
    _activePick = pick;
    try {
      return await pick;
    } finally {
      if (identical(_activePick, pick)) {
        _activePick = null;
      }
    }
  }

  Future<EditorColor?> _pickGlobalColor() async {
    final Object? result;
    try {
      result = await _channel.invokeMethod<Object?>('pickGlobalColor');
    } on PlatformException catch (error) {
      if (error.code == 'PICKER_BUSY') {
        return null;
      }
      rethrow;
    }
    if (result == null) {
      return null;
    }
    if (result is int) {
      return EditorColor(0xFF000000 | (result & 0x00FFFFFF));
    }
    throw PlatformException(
      code: 'PICKER_INVALID_RESPONSE',
      message: 'Global color picker returned an unexpected response.',
      details: result,
    );
  }

  @override
  Future<bool> isGlobalColorPickerActive() async {
    if (_activePick != null) {
      return true;
    }
    final result = await _channel.invokeMethod<Object?>(
      'isGlobalColorPickerActive',
    );
    if (result is bool) {
      return result;
    }
    throw PlatformException(
      code: 'PICKER_INVALID_RESPONSE',
      message: 'Global color picker status returned an unexpected response.',
      details: result,
    );
  }

  @override
  Future<bool> cancelGlobalColorPick() async {
    final result = await _channel.invokeMethod<Object?>(
      'cancelGlobalColorPick',
    );
    if (result is bool) {
      return result;
    }
    throw PlatformException(
      code: 'PICKER_INVALID_RESPONSE',
      message: 'Global color picker cancel returned an unexpected response.',
      details: result,
    );
  }
}
