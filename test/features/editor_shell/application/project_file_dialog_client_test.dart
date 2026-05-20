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
    final fakePicker = _FakeFilePicker();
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

    final client = FilePickerProjectFileDialogClient(picker: fakePicker);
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

class _FakeFilePicker extends ProjectFilePicker {
  final Completer<FilePickerResult?> openCompleter =
      Completer<FilePickerResult?>();
  int pickFilesCalls = 0;
  int saveFileCalls = 0;

  @override
  Future<FilePickerResult?> pickProjectFile({
    required String dialogTitle,
    required FileType type,
    required List<String> allowedExtensions,
    required bool allowMultiple,
  }) {
    pickFilesCalls++;
    return openCompleter.future;
  }

  @override
  Future<String?> saveProjectFile({
    required String dialogTitle,
    required String fileName,
    required FileType type,
    required List<String> allowedExtensions,
  }) {
    saveFileCalls++;
    return Future<String?>.value('D:/projects/save.animproj');
  }
}
