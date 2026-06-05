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

abstract class ProjectFilePicker {
  const ProjectFilePicker();

  Future<String?> saveProjectFile({
    required String dialogTitle,
    required String fileName,
    required FileType type,
    required List<String> allowedExtensions,
  });

  Future<FilePickerResult?> pickProjectFile({
    required String dialogTitle,
    required FileType type,
    required List<String> allowedExtensions,
    required bool allowMultiple,
  });
}

class StaticProjectFilePicker extends ProjectFilePicker {
  const StaticProjectFilePicker();

  @override
  Future<String?> saveProjectFile({
    required String dialogTitle,
    required String fileName,
    required FileType type,
    required List<String> allowedExtensions,
  }) {
    return FilePicker.saveFile(
      dialogTitle: dialogTitle,
      fileName: fileName,
      type: type,
      allowedExtensions: allowedExtensions,
      lockParentWindow: true,
    );
  }

  @override
  Future<FilePickerResult?> pickProjectFile({
    required String dialogTitle,
    required FileType type,
    required List<String> allowedExtensions,
    required bool allowMultiple,
  }) {
    return FilePicker.pickFiles(
      dialogTitle: dialogTitle,
      type: type,
      allowedExtensions: allowedExtensions,
      allowMultiple: allowMultiple,
      lockParentWindow: true,
    );
  }
}

class FilePickerProjectFileDialogClient implements ProjectFileDialogClient {
  const FilePickerProjectFileDialogClient({
    this.picker = const StaticProjectFilePicker(),
  });

  final ProjectFilePicker picker;

  static bool _pickerActive = false;

  @override
  Future<String?> pickSaveProjectPath() {
    return _runGuardedPicker(
      () => picker.saveProjectFile(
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
      final result = await picker.pickProjectFile(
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
