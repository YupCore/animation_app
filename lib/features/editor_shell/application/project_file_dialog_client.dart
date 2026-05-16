import 'package:file_picker/file_picker.dart';
import 'package:flutter/services.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

final projectFileDialogClientProvider = Provider<ProjectFileDialogClient>(
  (ref) => const FilePickerProjectFileDialogClient(),
);

abstract class ProjectFileDialogClient {
  Future<String?> pickSaveProjectPath();
  Future<String?> pickOpenProjectPath();
}

class FilePickerProjectFileDialogClient implements ProjectFileDialogClient {
  const FilePickerProjectFileDialogClient();

  static bool _pickerActive = false;

  @override
  Future<String?> pickSaveProjectPath() {
    return _runGuardedPicker(
      () => FilePicker.platform.saveFile(
        dialogTitle: 'Save Project',
        fileName: 'untitled.animproj',
        type: FileType.custom,
        allowedExtensions: ['animproj'],
      ),
    );
  }

  @override
  Future<String?> pickOpenProjectPath() async {
    return _runGuardedPicker(() async {
      final result = await FilePicker.platform.pickFiles(
        dialogTitle: 'Open Project',
        type: FileType.custom,
        allowedExtensions: ['animproj'],
        allowMultiple: false,
      );
      return result?.files.singleOrNull?.path;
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
