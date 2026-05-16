import 'dart:async';

import 'package:animation_app/features/editor_shell/application/project_file_dialog_client.dart';
import 'package:file_picker/file_picker.dart';
import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  TestWidgetsFlutterBinding.ensureInitialized();

  testWidgets('guard ignores repeated picker requests while one is pending', (
    tester,
  ) async {
    FilePicker? originalPicker;
    try {
      originalPicker = FilePicker.platform;
    } catch (_) {
      originalPicker = null;
    }
    final fakePicker = _FakeFilePicker();
    FilePicker.platform = fakePicker;
    addTearDown(() {
      final picker = originalPicker;
      if (picker != null) {
        FilePicker.platform = picker;
      }
    });
    tester.binding.defaultBinaryMessenger.setMockMethodCallHandler(
      SystemChannels.platform,
      (_) async => null,
    );
    addTearDown(() {
      tester.binding.defaultBinaryMessenger.setMockMethodCallHandler(
        SystemChannels.platform,
        null,
      );
    });

    const client = FilePickerProjectFileDialogClient();
    final first = client.pickOpenProjectPath();
    final second = client.pickSaveProjectPath();
    await tester.pump();

    expect(fakePicker.pickFilesCalls, 1);
    expect(fakePicker.saveFileCalls, 0);

    fakePicker.openCompleter.complete(
      FilePickerResult([
        PlatformFile(
          name: 'open.animproj',
          path: 'D:/projects/open.animproj',
          size: 0,
        ),
      ]),
    );

    expect(await first, 'D:/projects/open.animproj');
    expect(await second, isNull);
  });
}

class _FakeFilePicker extends FilePicker {
  final Completer<FilePickerResult?> openCompleter =
      Completer<FilePickerResult?>();
  int pickFilesCalls = 0;
  int saveFileCalls = 0;

  @override
  Future<FilePickerResult?> pickFiles({
    String? dialogTitle,
    String? initialDirectory,
    FileType type = FileType.any,
    List<String>? allowedExtensions,
    Function(FilePickerStatus)? onFileLoading,
    bool allowCompression = true,
    int compressionQuality = 30,
    bool allowMultiple = false,
    bool withData = false,
    bool withReadStream = false,
    bool lockParentWindow = false,
    bool readSequential = false,
  }) {
    pickFilesCalls++;
    return openCompleter.future;
  }

  @override
  Future<String?> saveFile({
    String? dialogTitle,
    String? fileName,
    String? initialDirectory,
    FileType type = FileType.any,
    List<String>? allowedExtensions,
    Uint8List? bytes,
    bool lockParentWindow = false,
  }) {
    saveFileCalls++;
    return Future<String?>.value('D:/projects/save.animproj');
  }
}
