import 'package:animation_app/shared/platform/platform.dart';
import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  TestWidgetsFlutterBinding.ensureInitialized();

  test('method channel client maps open-file payload', () async {
    MethodCall? capturedCall;
    const channel = MethodChannel('platform/file_dialogs');
    TestDefaultBinaryMessengerBinding.instance.defaultBinaryMessenger
        .setMockMethodCallHandler(channel, (call) async {
          capturedCall = call;
          return 'D:/projects/open.animproj';
        });
    addTearDown(() {
      TestDefaultBinaryMessengerBinding.instance.defaultBinaryMessenger
          .setMockMethodCallHandler(channel, null);
    });

    const client = MethodChannelNativeFileDialogClient(channel: channel);
    final result = await client.pickOpenFile(
      title: 'Open Project',
      filterLabel: 'AnimationAPP Project',
      allowedExtensions: const ['animproj'],
    );

    expect(result, 'D:/projects/open.animproj');
    expect(capturedCall?.method, 'pickOpenFile');
    expect(capturedCall?.arguments, <String, Object?>{
      'title': 'Open Project',
      'initialDirectory': null,
      'filterLabel': 'AnimationAPP Project',
      'allowedExtensions': const ['animproj'],
    });
  });

  test('method channel client maps save-file payload', () async {
    MethodCall? capturedCall;
    const channel = MethodChannel('platform/file_dialogs');
    TestDefaultBinaryMessengerBinding.instance.defaultBinaryMessenger
        .setMockMethodCallHandler(channel, (call) async {
          capturedCall = call;
          return 'D:/exports/final.mp4';
        });
    addTearDown(() {
      TestDefaultBinaryMessengerBinding.instance.defaultBinaryMessenger
          .setMockMethodCallHandler(channel, null);
    });

    const client = MethodChannelNativeFileDialogClient(channel: channel);
    final result = await client.pickSaveFile(
      title: 'Export Video',
      suggestedName: 'final.mp4',
      filterLabel: 'MP4 Export',
      allowedExtensions: const ['mp4'],
      defaultExtension: 'mp4',
    );

    expect(result, 'D:/exports/final.mp4');
    expect(capturedCall?.method, 'pickSaveFile');
    expect(capturedCall?.arguments, <String, Object?>{
      'title': 'Export Video',
      'initialDirectory': null,
      'suggestedName': 'final.mp4',
      'filterLabel': 'MP4 Export',
      'allowedExtensions': const ['mp4'],
      'defaultExtension': 'mp4',
    });
  });

  test('method channel client treats busy errors as cancellation', () async {
    const channel = MethodChannel('platform/file_dialogs');
    TestDefaultBinaryMessengerBinding.instance.defaultBinaryMessenger
        .setMockMethodCallHandler(channel, (_) async {
          throw PlatformException(code: 'DIALOG_BUSY');
        });
    addTearDown(() {
      TestDefaultBinaryMessengerBinding.instance.defaultBinaryMessenger
          .setMockMethodCallHandler(channel, null);
    });

    const client = MethodChannelNativeFileDialogClient(channel: channel);
    final result = await client.pickDirectory(title: 'Import Media Folder');

    expect(result, isNull);
  });
}
