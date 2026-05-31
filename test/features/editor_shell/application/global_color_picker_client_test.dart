import 'dart:async';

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

  test(
    'pickGlobalColor returns null when native picker is already busy',
    () async {
      messenger.setMockMethodCallHandler(channel, (call) async {
        throw PlatformException(code: 'PICKER_BUSY', message: 'busy');
      });

      final client = MethodChannelGlobalColorPickerClient(channel: channel);

      expect(await client.pickGlobalColor(), isNull);
    },
  );

  test('pickGlobalColor forwards non-busy platform errors', () async {
    messenger.setMockMethodCallHandler(channel, (call) async {
      throw PlatformException(code: 'PICKER_FAILED', message: 'failed');
    });

    final client = MethodChannelGlobalColorPickerClient(channel: channel);

    await expectLater(
      client.pickGlobalColor(),
      throwsA(
        isA<PlatformException>().having(
          (error) => error.code,
          'code',
          'PICKER_FAILED',
        ),
      ),
    );
  });

  test(
    'pickGlobalColor ignores concurrent calls while a pick is active',
    () async {
      final pending = Completer<int>();
      var nativeCalls = 0;
      messenger.setMockMethodCallHandler(channel, (call) {
        nativeCalls += 1;
        return pending.future;
      });

      final client = MethodChannelGlobalColorPickerClient(channel: channel);

      final firstPick = client.pickGlobalColor();
      await Future<void>.delayed(Duration.zero);

      expect(await client.pickGlobalColor(), isNull);
      expect(nativeCalls, 1);

      pending.complete(0x00334455);
      expect(await firstPick, const EditorColor(0xFF334455));
    },
  );

  test('isGlobalColorPickerActive reads native status', () async {
    messenger.setMockMethodCallHandler(channel, (call) async {
      expect(call.method, 'isGlobalColorPickerActive');
      return true;
    });

    final client = MethodChannelGlobalColorPickerClient(channel: channel);

    expect(await client.isGlobalColorPickerActive(), isTrue);
  });

  test('cancelGlobalColorPick reads native result', () async {
    messenger.setMockMethodCallHandler(channel, (call) async {
      expect(call.method, 'cancelGlobalColorPick');
      return true;
    });

    final client = MethodChannelGlobalColorPickerClient(channel: channel);

    expect(await client.cancelGlobalColorPick(), isTrue);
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
