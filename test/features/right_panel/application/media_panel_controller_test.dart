import 'dart:io';

import 'package:animation_app/features/right_panel/application/media_panel_controller.dart';
import 'package:animation_app/shared/platform/platform.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test(
    'media picker routes file and folder requests through native dialogs',
    () async {
      final nativeDialogs = _FakeNativeFileDialogClient(
        openResult: 'D:/media/still.png',
        directoryResult: 'D:/media/folder',
      );
      final picker = FilePickerMediaFilePickerClient(
        nativeDialogs: nativeDialogs,
      );

      expect(await picker.pickMediaFile(), 'D:/media/still.png');
      expect(await picker.pickMediaFolder(), 'D:/media/folder');

      expect(nativeDialogs.lastOpenTitle, 'Import Media');
      expect(nativeDialogs.lastOpenFilterLabel, 'Supported Media');
      expect(
        nativeDialogs.lastOpenExtensions,
        MediaImportController.supportedFileExtensions,
      );
      expect(nativeDialogs.lastDirectoryTitle, 'Import Media Folder');
    },
    skip: !Platform.isWindows,
  );
}

class _FakeNativeFileDialogClient implements NativeFileDialogClient {
  _FakeNativeFileDialogClient({this.openResult, this.directoryResult});

  final String? openResult;
  final String? directoryResult;

  String? lastOpenTitle;
  String? lastOpenFilterLabel;
  List<String>? lastOpenExtensions;
  String? lastDirectoryTitle;

  @override
  Future<String?> pickDirectory({
    String? title,
    String? initialDirectory,
  }) async {
    lastDirectoryTitle = title;
    return directoryResult;
  }

  @override
  Future<String?> pickOpenFile({
    String? title,
    String? initialDirectory,
    required String filterLabel,
    required List<String> allowedExtensions,
  }) async {
    lastOpenTitle = title;
    lastOpenFilterLabel = filterLabel;
    lastOpenExtensions = List<String>.from(allowedExtensions);
    return openResult;
  }

  @override
  Future<List<String>> pickOpenFiles({
    String? title,
    String? initialDirectory,
    required String filterLabel,
    required List<String> allowedExtensions,
  }) async {
    return const <String>[];
  }

  @override
  Future<String?> pickSaveFile({
    String? title,
    String? initialDirectory,
    String? suggestedName,
    required String filterLabel,
    required List<String> allowedExtensions,
    required String defaultExtension,
  }) async {
    return null;
  }
}
