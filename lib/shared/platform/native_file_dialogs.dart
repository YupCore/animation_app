import 'package:flutter/services.dart';

abstract class NativeFileDialogClient {
  const NativeFileDialogClient();

  Future<String?> pickOpenFile({
    String? title,
    String? initialDirectory,
    required String filterLabel,
    required List<String> allowedExtensions,
  });

  Future<List<String>> pickOpenFiles({
    String? title,
    String? initialDirectory,
    required String filterLabel,
    required List<String> allowedExtensions,
  });

  Future<String?> pickSaveFile({
    String? title,
    String? initialDirectory,
    String? suggestedName,
    required String filterLabel,
    required List<String> allowedExtensions,
    required String defaultExtension,
  });

  Future<String?> pickDirectory({String? title, String? initialDirectory});
}

class MethodChannelNativeFileDialogClient implements NativeFileDialogClient {
  const MethodChannelNativeFileDialogClient({
    MethodChannel channel = const MethodChannel('platform/file_dialogs'),
  }) : _channel = channel;

  final MethodChannel _channel;

  @override
  Future<String?> pickOpenFile({
    String? title,
    String? initialDirectory,
    required String filterLabel,
    required List<String> allowedExtensions,
  }) {
    return _invoke<String>('pickOpenFile', <String, Object?>{
      'title': title,
      'initialDirectory': initialDirectory,
      'filterLabel': filterLabel,
      'allowedExtensions': allowedExtensions,
    });
  }

  @override
  Future<String?> pickSaveFile({
    String? title,
    String? initialDirectory,
    String? suggestedName,
    required String filterLabel,
    required List<String> allowedExtensions,
    required String defaultExtension,
  }) {
    return _invoke<String>('pickSaveFile', <String, Object?>{
      'title': title,
      'initialDirectory': initialDirectory,
      'suggestedName': suggestedName,
      'filterLabel': filterLabel,
      'allowedExtensions': allowedExtensions,
      'defaultExtension': defaultExtension,
    });
  }

  @override
  Future<List<String>> pickOpenFiles({
    String? title,
    String? initialDirectory,
    required String filterLabel,
    required List<String> allowedExtensions,
  }) async {
    final List<dynamic>? result = await _invoke<List<dynamic>>(
      'pickOpenFiles',
      <String, Object?>{
        'title': title,
        'initialDirectory': initialDirectory,
        'filterLabel': filterLabel,
        'allowedExtensions': allowedExtensions,
      },
    );
    if (result == null) {
      return const <String>[];
    }
    return result.whereType<String>().toList(growable: false);
  }

  @override
  Future<String?> pickDirectory({String? title, String? initialDirectory}) {
    return _invoke<String>('pickDirectory', <String, Object?>{
      'title': title,
      'initialDirectory': initialDirectory,
    });
  }

  Future<T?> _invoke<T>(String method, Map<String, Object?> arguments) async {
    try {
      return await _channel.invokeMethod<T>(method, arguments);
    } on PlatformException catch (error) {
      if (error.code == 'DIALOG_BUSY') {
        return null;
      }
      rethrow;
    }
  }
}
