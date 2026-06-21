import 'dart:io';

import 'package:animation_app/features/export/application/export_file_dialog_client.dart';
import 'package:animation_app/shared/platform/platform.dart';
import 'package:file_picker/file_picker.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test(
    'static export picker uses native dialogs on Windows',
    () async {
      final nativeDialogs = _FakeNativeFileDialogClient(
        saveResult: 'D:/exports/final.mp4',
      );
      final picker = StaticExportFilePicker(nativeDialogs: nativeDialogs);

      expect(
        await picker.saveExportFile(
          dialogTitle: 'Export Video',
          fileName: 'final.mp4',
          type: FileType.custom,
          allowedExtensions: const ['mp4'],
        ),
        'D:/exports/final.mp4',
      );

      expect(nativeDialogs.lastSaveTitle, 'Export Video');
      expect(nativeDialogs.lastSaveSuggestedName, 'final.mp4');
      expect(nativeDialogs.lastSaveFilterLabel, 'MP4 Export');
      expect(nativeDialogs.lastSaveExtensions, const ['mp4']);
      expect(nativeDialogs.lastSaveDefaultExtension, 'mp4');
    },
    skip: !Platform.isWindows,
  );
}

class _FakeNativeFileDialogClient implements NativeFileDialogClient {
  _FakeNativeFileDialogClient({this.saveResult});

  final String? saveResult;

  String? lastSaveTitle;
  String? lastSaveSuggestedName;
  String? lastSaveFilterLabel;
  List<String>? lastSaveExtensions;
  String? lastSaveDefaultExtension;

  @override
  Future<String?> pickDirectory({
    String? title,
    String? initialDirectory,
  }) async {
    return null;
  }

  @override
  Future<String?> pickOpenFile({
    String? title,
    String? initialDirectory,
    required String filterLabel,
    required List<String> allowedExtensions,
  }) async {
    return null;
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
    lastSaveTitle = title;
    lastSaveSuggestedName = suggestedName;
    lastSaveFilterLabel = filterLabel;
    lastSaveExtensions = List<String>.from(allowedExtensions);
    lastSaveDefaultExtension = defaultExtension;
    return saveResult;
  }
}
