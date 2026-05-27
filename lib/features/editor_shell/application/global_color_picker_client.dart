import 'package:animation_app/features/toolbar/domain/editor_color.dart';
import 'package:flutter/services.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

final globalColorPickerClientProvider = Provider<GlobalColorPickerClient>(
  (ref) => const MethodChannelGlobalColorPickerClient(),
);

abstract class GlobalColorPickerClient {
  const GlobalColorPickerClient();

  Future<EditorColor?> pickGlobalColor();
}

class MethodChannelGlobalColorPickerClient extends GlobalColorPickerClient {
  const MethodChannelGlobalColorPickerClient({
    MethodChannel channel = const MethodChannel('platform/color_picker'),
  }) : _channel = channel;

  final MethodChannel _channel;

  @override
  Future<EditorColor?> pickGlobalColor() async {
    final result = await _channel.invokeMethod<Object?>('pickGlobalColor');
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
}
