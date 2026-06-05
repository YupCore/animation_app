import 'dart:io';

import 'package:animation_app/shared/platform/platform.dart';
import 'package:file_picker/file_picker.dart';
import 'package:flutter/services.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

final exportFileDialogClientProvider = Provider<ExportFileDialogClient>(
  (ref) => const FilePickerExportFileDialogClient(),
);

abstract class ExportFileDialogClient {
  Future<String?> pickExportSavePath({
    required String dialogTitle,
    required String fileName,
    required String containerId,
  });
}

abstract class ExportFilePicker {
  const ExportFilePicker();

  Future<String?> saveExportFile({
    required String dialogTitle,
    required String fileName,
    required FileType type,
    required List<String> allowedExtensions,
  });
}

class StaticExportFilePicker extends ExportFilePicker {
  const StaticExportFilePicker({
    this.nativeDialogs = const MethodChannelNativeFileDialogClient(),
  });

  final NativeFileDialogClient nativeDialogs;

  @override
  Future<String?> saveExportFile({
    required String dialogTitle,
    required String fileName,
    required FileType type,
    required List<String> allowedExtensions,
  }) {
    if (Platform.isWindows) {
      return nativeDialogs.pickSaveFile(
        title: dialogTitle,
        suggestedName: fileName,
        filterLabel: '${allowedExtensions.first.toUpperCase()} Export',
        allowedExtensions: allowedExtensions,
        defaultExtension: allowedExtensions.first,
      );
    }
    return FilePicker.saveFile(
      dialogTitle: dialogTitle,
      fileName: fileName,
      type: type,
      allowedExtensions: allowedExtensions,
    );
  }
}

class FilePickerExportFileDialogClient implements ExportFileDialogClient {
  const FilePickerExportFileDialogClient({
    this.picker = const StaticExportFilePicker(),
  });

  final ExportFilePicker picker;

  static bool _pickerActive = false;

  @override
  Future<String?> pickExportSavePath({
    required String dialogTitle,
    required String fileName,
    required String containerId,
  }) {
    return _runGuardedPicker(() {
      return picker.saveExportFile(
        dialogTitle: dialogTitle,
        fileName: fileName,
        type: FileType.custom,
        allowedExtensions: [containerId],
      );
    });
  }

  Future<String?> _runGuardedPicker(Future<String?> Function() pick) async {
    if (_pickerActive) {
      await SystemSound.play(SystemSoundType.alert);
      return null;
    }
    _pickerActive = true;
    try {
      return await pick();
    } finally {
      _pickerActive = false;
    }
  }
}
