import 'dart:io';

import 'package:animation_app/shared/platform/platform.dart';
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

  Future<String?> pickProjectFile({
    required String dialogTitle,
    required List<String> allowedExtensions,
  });
}

class StaticProjectFilePicker extends ProjectFilePicker {
  const StaticProjectFilePicker({
    this.nativeDialogs = const MethodChannelNativeFileDialogClient(),
  });

  final NativeFileDialogClient nativeDialogs;

  @override
  Future<String?> saveProjectFile({
    required String dialogTitle,
    required String fileName,
    required FileType type,
    required List<String> allowedExtensions,
  }) {
    if (Platform.isWindows) {
      return nativeDialogs.pickSaveFile(
        title: dialogTitle,
        suggestedName: fileName,
        filterLabel: 'AnimationAPP Project',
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

  @override
  Future<String?> pickProjectFile({
    required String dialogTitle,
    required List<String> allowedExtensions,
  }) async {
    if (Platform.isWindows) {
      return nativeDialogs.pickOpenFile(
        title: dialogTitle,
        filterLabel: 'AnimationAPP Project',
        allowedExtensions: allowedExtensions,
      );
    }
    final result = await FilePicker.pickFiles(
      dialogTitle: dialogTitle,
      type: FileType.custom,
      allowedExtensions: allowedExtensions,
      allowMultiple: false,
    );
    return result?.files.singleOrNull?.path;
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
    return _runGuardedPicker(
      () => picker.pickProjectFile(
        dialogTitle: 'Open Project',
        allowedExtensions: ['animproj'],
      ),
    );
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
