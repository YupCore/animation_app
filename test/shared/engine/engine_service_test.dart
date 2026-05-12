import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:flutter/services.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  TestWidgetsFlutterBinding.ensureInitialized();

  const lifecycleChannel = MethodChannel('engine/lifecycle');
  const pathProviderChannel = MethodChannel('plugins.flutter.io/path_provider');

  final messenger =
      TestDefaultBinaryMessengerBinding.instance.defaultBinaryMessenger;

  setUp(() {
    messenger.setMockMethodCallHandler(pathProviderChannel, (call) async {
      if (call.method == 'getApplicationDocumentsPath' ||
          call.method == 'getApplicationDocumentsDirectory') {
        return r'D:\tmp\docs';
      }
      return null;
    });
  });

  tearDown(() {
    messenger.setMockMethodCallHandler(lifecycleChannel, null);
    messenger.setMockMethodCallHandler(pathProviderChannel, null);
  });

  test(
    'getBrushSettingsCommand returns typed not-initialized failure',
    () async {
      final container = ProviderContainer.test();
      addTearDown(container.dispose);

      final service = container.read(engineServiceProvider.notifier);
      final response = await service.getBrushSettingsCommand();

      expect(response.isSuccess, isFalse);
      expect(response.failure?.type, EngineCommandFailureType.notInitialized);
    },
  );

  test('save/load update path only after native success', () async {
    var failSave = false;
    var failLoad = false;

    messenger.setMockMethodCallHandler(lifecycleChannel, (call) async {
      switch (call.method) {
        case 'init':
          return 99;
        case 'save':
          if (failSave) {
            throw PlatformException(
              code: 'save_failed',
              message: 'save failed',
            );
          }
          return null;
        case 'load':
          if (failLoad) {
            throw PlatformException(
              code: 'load_failed',
              message: 'load failed',
            );
          }
          return null;
        default:
          return null;
      }
    });

    final container = ProviderContainer.test();
    addTearDown(container.dispose);
    final service = container.read(engineServiceProvider.notifier);

    await service.init(640, 480);
    await service.save(r'D:\tmp\ok.animproj');
    expect(
      container.read(engineServiceProvider).currentFilePath,
      r'D:\tmp\ok.animproj',
    );

    failSave = true;
    await expectLater(
      service.save(r'D:\tmp\bad.animproj'),
      throwsA(isA<PlatformException>()),
    );
    expect(
      container.read(engineServiceProvider).currentFilePath,
      r'D:\tmp\ok.animproj',
    );

    await service.load(r'D:\tmp\opened.animproj');
    expect(
      container.read(engineServiceProvider).currentFilePath,
      r'D:\tmp\opened.animproj',
    );

    failLoad = true;
    await expectLater(
      service.load(r'D:\tmp\broken.animproj'),
      throwsA(isA<PlatformException>()),
    );
    expect(
      container.read(engineServiceProvider).currentFilePath,
      r'D:\tmp\opened.animproj',
    );
  });

  test(
    'save/load reject nonzero engine status and keep previous path',
    () async {
      var saveStatus = 0;
      var loadStatus = 0;

      messenger.setMockMethodCallHandler(lifecycleChannel, (call) async {
        switch (call.method) {
          case 'init':
            return 99;
          case 'save':
            return saveStatus;
          case 'load':
            return loadStatus;
          default:
            return null;
        }
      });

      final container = ProviderContainer.test();
      addTearDown(container.dispose);
      final service = container.read(engineServiceProvider.notifier);

      await service.init(640, 480);
      await service.save(r'D:\tmp\ok.animproj');
      expect(
        container.read(engineServiceProvider).currentFilePath,
        r'D:\tmp\ok.animproj',
      );

      saveStatus = 3;
      await expectLater(
        service.save(r'D:\tmp\bad.animproj'),
        throwsA(isA<PlatformException>()),
      );
      expect(
        container.read(engineServiceProvider).currentFilePath,
        r'D:\tmp\ok.animproj',
      );

      await service.load(r'D:\tmp\opened.animproj');
      expect(
        container.read(engineServiceProvider).currentFilePath,
        r'D:\tmp\opened.animproj',
      );

      loadStatus = 3;
      await expectLater(
        service.load(r'D:\tmp\broken.animproj'),
        throwsA(isA<PlatformException>()),
      );
      expect(
        container.read(engineServiceProvider).currentFilePath,
        r'D:\tmp\opened.animproj',
      );
    },
  );

  test(
    'listBrushPresetsCommand exposes typed platform failure details',
    () async {
      messenger.setMockMethodCallHandler(lifecycleChannel, (call) async {
        switch (call.method) {
          case 'init':
            return 7;
          case 'engineCommand':
            throw PlatformException(
              code: 'bridge_down',
              message: 'native command bridge unavailable',
              details: 'engine/lifecycle failed',
            );
          default:
            return null;
        }
      });

      final container = ProviderContainer.test();
      addTearDown(container.dispose);
      final service = container.read(engineServiceProvider.notifier);

      await service.init(320, 240);
      final response = await service.listBrushPresetsCommand();

      expect(response.isSuccess, isFalse);
      expect(response.failure?.type, EngineCommandFailureType.platformError);
      expect(response.failure?.platformCode, 'bridge_down');
      expect(
        response.failure?.message,
        contains('native command bridge unavailable'),
      );
    },
  );

  test('resizeOutput calls lifecycle resize only after init', () async {
    final methods = <String>[];
    messenger.setMockMethodCallHandler(lifecycleChannel, (call) async {
      methods.add(call.method);
      if (call.method == 'init') {
        return 3;
      }
      return null;
    });

    final container = ProviderContainer.test();
    addTearDown(container.dispose);
    final service = container.read(engineServiceProvider.notifier);

    await service.resizeOutput(100, 100);
    expect(methods, isEmpty);

    await service.init(640, 480);
    await service.resizeOutput(100, 100);
    expect(methods, containsAllInOrder(['init', 'resize']));
  });

  test('resizeOutput throws when engine status is nonzero', () async {
    var resizeStatus = 0;
    messenger.setMockMethodCallHandler(lifecycleChannel, (call) async {
      if (call.method == 'init') {
        return 3;
      }
      if (call.method == 'resize') {
        return resizeStatus;
      }
      return null;
    });

    final container = ProviderContainer.test();
    addTearDown(container.dispose);
    final service = container.read(engineServiceProvider.notifier);

    await service.init(640, 480);
    resizeStatus = 2;
    await expectLater(
      service.resizeOutput(100, 100),
      throwsA(isA<PlatformException>()),
    );
  });
}
