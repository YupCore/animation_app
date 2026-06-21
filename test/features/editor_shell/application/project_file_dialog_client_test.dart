import 'dart:async';
import 'dart:io';

import 'package:animation_app/features/editor_shell/application/project_file_dialog_client.dart';
import 'package:animation_app/shared/platform/platform.dart';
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

    fakePicker.openCompleter.complete('D:/projects/open.animproj');

    expect(await first, 'D:/projects/open.animproj');
    expect(await second, isNull);
  });

  test(
    'static project picker uses native dialogs on Windows',
    () async {
      final nativeDialogs = _FakeNativeFileDialogClient(
        openResult: 'D:/projects/open.animproj',
        saveResult: 'D:/projects/save.animproj',
      );
      final picker = StaticProjectFilePicker(nativeDialogs: nativeDialogs);

      expect(
        await picker.pickProjectFile(
          dialogTitle: 'Open Project',
          allowedExtensions: const ['animproj'],
        ),
        'D:/projects/open.animproj',
      );
      expect(
        await picker.saveProjectFile(
          dialogTitle: 'Save Project',
          fileName: 'untitled.animproj',
          type: FileType.custom,
          allowedExtensions: const ['animproj'],
        ),
        'D:/projects/save.animproj',
      );

      expect(nativeDialogs.lastOpenTitle, 'Open Project');
      expect(nativeDialogs.lastOpenFilterLabel, 'AnimationAPP Project');
      expect(nativeDialogs.lastOpenExtensions, const ['animproj']);
      expect(nativeDialogs.lastSaveTitle, 'Save Project');
      expect(nativeDialogs.lastSaveSuggestedName, 'untitled.animproj');
      expect(nativeDialogs.lastSaveFilterLabel, 'AnimationAPP Project');
      expect(nativeDialogs.lastSaveExtensions, const ['animproj']);
      expect(nativeDialogs.lastSaveDefaultExtension, 'animproj');
    },
    skip: !Platform.isWindows,
  );
}

class _FakeFilePicker extends ProjectFilePicker {
  final Completer<String?> openCompleter = Completer<String?>();
  int pickFilesCalls = 0;
  int saveFileCalls = 0;

  @override
  Future<String?> pickProjectFile({
    required String dialogTitle,
    required List<String> allowedExtensions,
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

class _FakeNativeFileDialogClient implements NativeFileDialogClient {
  _FakeNativeFileDialogClient({this.openResult, this.saveResult});

  final String? openResult;
  final String? saveResult;

  String? lastOpenTitle;
  String? lastOpenFilterLabel;
  List<String>? lastOpenExtensions;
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
    lastSaveTitle = title;
    lastSaveSuggestedName = suggestedName;
    lastSaveFilterLabel = filterLabel;
    lastSaveExtensions = List<String>.from(allowedExtensions);
    lastSaveDefaultExtension = defaultExtension;
    return saveResult;
  }
}
