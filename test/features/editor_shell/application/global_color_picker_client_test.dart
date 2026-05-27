import 'package:animation_app/features/editor_shell/application/global_color_picker_client.dart';
import 'package:animation_app/features/toolbar/domain/editor_color.dart';
import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  TestWidgetsFlutterBinding.ensureInitialized();

  const channel = MethodChannel('platform/color_picker');
  final messenger =
      TestDefaultBinaryMessengerBinding.instance.defaultBinaryMessenger;

  tearDown(() {
    messenger.setMockMethodCallHandler(channel, null);
  });

  test('pickGlobalColor parses opaque argb result', () async {
    messenger.setMockMethodCallHandler(channel, (call) async {
      expect(call.method, 'pickGlobalColor');
      return 0x00112233;
    });

    final client = MethodChannelGlobalColorPickerClient(channel: channel);

    expect(await client.pickGlobalColor(), const EditorColor(0xFF112233));
  });

  test(
    'pickGlobalColor returns null when native picker is cancelled',
    () async {
      messenger.setMockMethodCallHandler(channel, (call) async => null);

      final client = MethodChannelGlobalColorPickerClient(channel: channel);

      expect(await client.pickGlobalColor(), isNull);
    },
  );

  test('pickGlobalColor forwards platform errors', () async {
    messenger.setMockMethodCallHandler(channel, (call) async {
      throw PlatformException(code: 'PICKER_BUSY', message: 'busy');
    });

    final client = MethodChannelGlobalColorPickerClient(channel: channel);

    await expectLater(
      client.pickGlobalColor(),
      throwsA(
        isA<PlatformException>().having(
          (error) => error.code,
          'code',
          'PICKER_BUSY',
        ),
      ),
    );
  });

  test('pickGlobalColor rejects unexpected responses', () async {
    messenger.setMockMethodCallHandler(channel, (call) async => 'bad');

    final client = MethodChannelGlobalColorPickerClient(channel: channel);

    await expectLater(
      client.pickGlobalColor(),
      throwsA(
        isA<PlatformException>().having(
          (error) => error.code,
          'code',
          'PICKER_INVALID_RESPONSE',
        ),
      ),
    );
  });
}
