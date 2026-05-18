import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/engine/engine_project_settings.dart';
import 'package:flutter/services.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  TestWidgetsFlutterBinding.ensureInitialized();

  const lifecycleChannel = MethodChannel('engine/lifecycle');
  const pathProviderChannel = MethodChannel('plugins.flutter.io/path_provider');

  final messenger =
      TestDefaultBinaryMessengerBinding.instance.defaultBinaryMessenger;

  test('project settings defaults use opaque white background', () {
    expect(
      const EngineProjectSettings.defaults()
          .toMethodChannelPayload()['backgroundRgba'],
      <double>[1.0, 1.0, 1.0, 1.0],
    );
  });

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

  test('viewport texture commands use typed lifecycle payloads', () async {
    final calls = <String>[];
    final payloads = <String, Map<dynamic, dynamic>>{};
    messenger.setMockMethodCallHandler(lifecycleChannel, (call) async {
      calls.add(call.method);
      if (call.arguments is Map<dynamic, dynamic>) {
        payloads[call.method] = call.arguments as Map<dynamic, dynamic>;
      }
      switch (call.method) {
        case 'init':
          return 3;
        case 'createViewportTexture':
          return <String, Object>{
            'statusCode': 0,
            'textureId': 8,
            'viewportId': 42,
          };
        case 'resizeViewportTexture':
        case 'setViewportComposition':
        case 'destroyViewportTexture':
          return 0;
        default:
          return null;
      }
    });

    final container = ProviderContainer.test();
    addTearDown(container.dispose);
    final service = container.read(engineServiceProvider.notifier);

    await service.init(640, 480);
    final texture = await service.createViewportTexture(
      width: 320,
      height: 180,
      compositionId: 2,
      requestedFrame: 12,
    );
    await service.resizeViewportTexture(
      textureId: texture.textureId,
      width: 640,
      height: 360,
    );
    await service.setViewportComposition(
      nativeViewportId: texture.nativeViewportId,
      compositionId: 3,
      requestedFrame: 15,
    );
    await service.destroyViewportTexture(texture.textureId);

    expect(texture.textureId, 8);
    expect(texture.nativeViewportId, 42);
    expect(texture.compositionId, 2);
    expect(texture.requestedFrame, 12);
    expect(texture.outputWidth, 320);
    expect(texture.outputHeight, 180);
    expect(
      calls,
      containsAllInOrder(<String>[
        'init',
        'createViewportTexture',
        'resizeViewportTexture',
        'setViewportComposition',
        'destroyViewportTexture',
      ]),
    );
    expect(payloads['createViewportTexture']?['compositionId'], 2);
    expect(payloads['createViewportTexture']?['timelineFrame'], 12);
    expect(payloads['resizeViewportTexture']?['textureId'], 8);
    expect(payloads['resizeViewportTexture']?['width'], 640);
    expect(payloads['setViewportComposition']?['viewportId'], 42);
    expect(payloads['setViewportComposition']?['compositionId'], 3);
    expect(payloads['setViewportComposition']?['timelineFrame'], 15);
    expect(payloads['destroyViewportTexture']?['textureId'], 8);
  });

  test('createViewportTexture rejects invalid native response', () async {
    messenger.setMockMethodCallHandler(lifecycleChannel, (call) async {
      switch (call.method) {
        case 'init':
          return 3;
        case 'createViewportTexture':
          return <String, Object>{'statusCode': 0, 'textureId': 8};
        default:
          return null;
      }
    });

    final container = ProviderContainer.test();
    addTearDown(container.dispose);
    final service = container.read(engineServiceProvider.notifier);

    await service.init(640, 480);
    await expectLater(
      service.createViewportTexture(width: 320, height: 180, compositionId: 2),
      throwsA(isA<PlatformException>()),
    );
  });

  test(
    'createProject sends typed payload and stores returned settings',
    () async {
      Map<dynamic, dynamic>? createPayload;
      messenger.setMockMethodCallHandler(lifecycleChannel, (call) async {
        switch (call.method) {
          case 'init':
            return 3;
          case 'createProject':
            createPayload = call.arguments as Map<dynamic, dynamic>;
            return <String, Object>{
              'statusCode': 0,
              'settings': <String, Object>{
                'width': 1280,
                'height': 720,
                'fpsNumerator': 24,
                'fpsDenominator': 1,
                'durationFrames': 240,
                'backgroundRgba': <double>[0.1, 0.2, 0.3, 1.0],
              },
            };
          default:
            return null;
        }
      });

      final container = ProviderContainer.test();
      addTearDown(container.dispose);
      final service = container.read(engineServiceProvider.notifier);

      await service.init(640, 480);
      await service.createProject(
        const EngineProjectSettings(
          width: 1280,
          height: 720,
          fpsNumerator: 24,
          fpsDenominator: 1,
          durationFrames: 240,
          backgroundR: 0.1,
          backgroundG: 0.2,
          backgroundB: 0.3,
          backgroundA: 1.0,
        ),
      );

      expect(createPayload?['width'], 1280);
      expect(createPayload?['height'], 720);
      expect(createPayload?['backgroundRgba'], <double>[0.1, 0.2, 0.3, 1.0]);
      final state = container.read(engineServiceProvider);
      expect(state.projectReady, isTrue);
      expect(state.currentFilePath, isNull);
      expect(state.projectSettings?.width, 1280);
      expect(state.projectSettings?.height, 720);
      expect(state.projectSettings?.fpsNumerator, 24);
    },
  );

  test('createProject failure does not update active project state', () async {
    messenger.setMockMethodCallHandler(lifecycleChannel, (call) async {
      switch (call.method) {
        case 'init':
          return 3;
        case 'createProject':
          throw PlatformException(
            code: 'CREATE_PROJECT_FAILED',
            message: 'width and height must be > 0',
          );
        default:
          return null;
      }
    });

    final container = ProviderContainer.test();
    addTearDown(container.dispose);
    final service = container.read(engineServiceProvider.notifier);

    await service.init(640, 480);
    await expectLater(
      service.createProject(const EngineProjectSettings.defaults()),
      throwsA(isA<PlatformException>()),
    );
    expect(container.read(engineServiceProvider).projectReady, isFalse);
  });

  test(
    'updateProjectSettings sends payload and stores returned settings',
    () async {
      final calls = <String>[];
      Map<dynamic, dynamic>? updatePayload;
      messenger.setMockMethodCallHandler(lifecycleChannel, (call) async {
        calls.add(call.method);
        switch (call.method) {
          case 'init':
            return 3;
          case 'createProject':
            return <String, Object>{
              'statusCode': 0,
              'settings': const EngineProjectSettings.defaults()
                  .toMethodChannelPayload(),
            };
          case 'updateProjectSettings':
            updatePayload = call.arguments as Map<dynamic, dynamic>;
            return <String, Object>{
              'statusCode': 0,
              'settings': <String, Object>{
                'width': 1440,
                'height': 900,
                'fpsNumerator': 30,
                'fpsDenominator': 1,
                'durationFrames': 360,
                'backgroundRgba': <double>[0.2, 0.3, 0.4, 1.0],
              },
            };
          default:
            return null;
        }
      });

      final container = ProviderContainer.test();
      addTearDown(container.dispose);
      final service = container.read(engineServiceProvider.notifier);

      await service.init(640, 480);
      await service.createProject(const EngineProjectSettings.defaults());
      await service.updateProjectSettings(
        const EngineProjectSettings(
          width: 1440,
          height: 900,
          fpsNumerator: 30,
          fpsDenominator: 1,
          durationFrames: 360,
          backgroundR: 0.2,
          backgroundG: 0.3,
          backgroundB: 0.4,
          backgroundA: 1.0,
        ),
      );

      expect(
        calls,
        containsAllInOrder(<String>[
          'init',
          'createProject',
          'updateProjectSettings',
        ]),
      );
      expect(updatePayload?['width'], 1440);
      expect(updatePayload?['height'], 900);
      final state = container.read(engineServiceProvider);
      expect(state.projectSettings?.width, 1440);
      expect(state.projectSettings?.height, 900);
      expect(state.projectSettings?.durationFrames, 360);
    },
  );

  test('updateProjectSettings failure preserves previous settings', () async {
    messenger.setMockMethodCallHandler(lifecycleChannel, (call) async {
      switch (call.method) {
        case 'init':
          return 3;
        case 'createProject':
          return <String, Object>{
            'statusCode': 0,
            'settings': const EngineProjectSettings.defaults()
                .toMethodChannelPayload(),
          };
        case 'updateProjectSettings':
          throw PlatformException(
            code: 'UPDATE_PROJECT_SETTINGS_FAILED',
            message: 'native update failed',
          );
        default:
          return null;
      }
    });

    final container = ProviderContainer.test();
    addTearDown(container.dispose);
    final service = container.read(engineServiceProvider.notifier);

    await service.init(640, 480);
    await service.createProject(const EngineProjectSettings.defaults());
    await expectLater(
      service.updateProjectSettings(
        const EngineProjectSettings(
          width: 1440,
          height: 900,
          fpsNumerator: 30,
          fpsDenominator: 1,
          durationFrames: 360,
          backgroundR: 0.2,
          backgroundG: 0.3,
          backgroundB: 0.4,
          backgroundA: 1.0,
        ),
      ),
      throwsA(isA<PlatformException>()),
    );

    final settings = container.read(engineServiceProvider).projectSettings;
    expect(settings, const EngineProjectSettings.defaults());
  });

  test('load stores returned project settings after native success', () async {
    messenger.setMockMethodCallHandler(lifecycleChannel, (call) async {
      switch (call.method) {
        case 'init':
          return 3;
        case 'load':
          return <String, Object>{
            'statusCode': 0,
            'settings': <String, Object>{
              'width': 2048,
              'height': 1024,
              'fpsNumerator': 30,
              'fpsDenominator': 1,
              'durationFrames': 300,
              'backgroundRgba': <double>[0.0, 0.0, 0.0, 0.0],
            },
          };
        default:
          return null;
      }
    });

    final container = ProviderContainer.test();
    addTearDown(container.dispose);
    final service = container.read(engineServiceProvider.notifier);

    await service.init(640, 480);
    await service.load(r'D:\tmp\loaded.animproj');

    final state = container.read(engineServiceProvider);
    expect(state.currentFilePath, r'D:\tmp\loaded.animproj');
    expect(state.projectSettings?.width, 2048);
    expect(state.projectSettings?.height, 1024);
    expect(state.projectSettings?.durationFrames, 300);
  });

  test('createProject stores returned project snapshot', () async {
    messenger.setMockMethodCallHandler(lifecycleChannel, (call) async {
      switch (call.method) {
        case 'init':
          return 3;
        case 'createProject':
          return <String, Object>{
            'statusCode': 0,
            'settings': const EngineProjectSettings.defaults()
                .toMethodChannelPayload(),
            'projectSnapshot': <String, Object>{
              'defaultCompositionId': 1,
              'activeCompositionId': 1,
              'compositionCount': 1,
              'compositions': <Object>[
                <String, Object>{
                  'id': 1,
                  'name': 'Composition 1',
                  ...const EngineProjectSettings.defaults()
                      .toMethodChannelPayload(),
                },
              ],
            },
          };
        default:
          return null;
      }
    });

    final container = ProviderContainer.test();
    addTearDown(container.dispose);
    final service = container.read(engineServiceProvider.notifier);

    await service.init(640, 480);
    await service.createProject(const EngineProjectSettings.defaults());

    final snapshot = container.read(engineServiceProvider).projectSnapshot;
    expect(snapshot?.defaultCompositionId, 1);
    expect(snapshot?.activeCompositionId, 1);
    expect(snapshot?.compositions.single.id, 1);
    expect(snapshot?.compositions.single.name, 'Composition 1');
  });

  test('getProjectSnapshot parses explicit lifecycle snapshot', () async {
    messenger.setMockMethodCallHandler(lifecycleChannel, (call) async {
      switch (call.method) {
        case 'init':
          return 3;
        case 'createProject':
          return <String, Object>{
            'statusCode': 0,
            'settings': const EngineProjectSettings.defaults()
                .toMethodChannelPayload(),
          };
        case 'getProjectSnapshot':
          return <String, Object>{
            'statusCode': 0,
            'projectSnapshot': <String, Object>{
              'defaultCompositionId': 2,
              'activeCompositionId': 2,
              'compositionCount': 2,
              'compositions': <Object>[
                <String, Object>{
                  'id': 1,
                  'name': 'Composition 1',
                  ...const EngineProjectSettings.defaults()
                      .toMethodChannelPayload(),
                },
                <String, Object>{
                  'id': 2,
                  'name': 'Comp Two',
                  'width': 640,
                  'height': 360,
                  'fpsNumerator': 24,
                  'fpsDenominator': 1,
                  'durationFrames': 120,
                  'backgroundRgba': <double>[0.1, 0.2, 0.3, 1.0],
                },
              ],
            },
          };
        default:
          return null;
      }
    });

    final container = ProviderContainer.test();
    addTearDown(container.dispose);
    final service = container.read(engineServiceProvider.notifier);

    await service.init(640, 480);
    await service.createProject(const EngineProjectSettings.defaults());
    final snapshot = await service.getProjectSnapshot();

    expect(snapshot.defaultCompositionId, 2);
    expect(snapshot.activeCompositionId, 2);
    expect(snapshot.compositions.length, 2);
    expect(snapshot.compositions.last.id, 2);
    expect(snapshot.compositions.last.name, 'Comp Two');
    expect(snapshot.compositions.last.width, 640);
    expect(container.read(engineServiceProvider).projectSnapshot, snapshot);
  });

  test('composition and layer commands use typed lifecycle payloads', () async {
    final calls = <String>[];
    final payloads = <String, Map<dynamic, dynamic>>{};
    messenger.setMockMethodCallHandler(lifecycleChannel, (call) async {
      calls.add(call.method);
      if (call.arguments is Map<dynamic, dynamic>) {
        payloads[call.method] = call.arguments as Map<dynamic, dynamic>;
      }
      switch (call.method) {
        case 'init':
          return 3;
        case 'createProject':
          return <String, Object>{
            'statusCode': 0,
            'settings': const EngineProjectSettings.defaults()
                .toMethodChannelPayload(),
          };
        case 'createComposition':
          return <String, Object>{'statusCode': 0, 'compositionId': 2};
        case 'updateCompositionSettings':
          return 0;
        case 'setDefaultComposition':
        case 'setActiveComposition':
        case 'setActiveLayer':
          return 0;
        case 'createRasterLayer':
          return <String, Object>{'statusCode': 0, 'layerId': 4};
        case 'createCompositionLayer':
          return <String, Object>{'statusCode': 0, 'layerId': 5};
        default:
          return null;
      }
    });

    final container = ProviderContainer.test();
    addTearDown(container.dispose);
    final service = container.read(engineServiceProvider.notifier);

    await service.init(640, 480);
    await service.createProject(const EngineProjectSettings.defaults());
    final compositionId = await service.createComposition(
      width: 320,
      height: 180,
      durationFrames: 120,
    );
    await service.updateCompositionSettings(
      compositionId: compositionId,
      settings: const EngineProjectSettings(
        width: 640,
        height: 360,
        fpsNumerator: 24,
        fpsDenominator: 1,
        durationFrames: 240,
        backgroundR: 0.1,
        backgroundG: 0.2,
        backgroundB: 0.3,
        backgroundA: 1.0,
      ),
    );
    await service.setDefaultComposition(compositionId);
    final rasterLayerId = await service.createRasterLayer(
      compositionId: compositionId,
      exposureMode: EngineRasterExposureMode.exactFrame,
    );
    final compositionLayerId = await service.createCompositionLayer(
      compositionId: 1,
      sourceCompositionId: compositionId,
    );
    await service.setActiveComposition(compositionId);
    await service.setActiveLayer(
      compositionId: compositionId,
      layerId: rasterLayerId,
    );

    expect(compositionId, 2);
    expect(rasterLayerId, 4);
    expect(compositionLayerId, 5);
    expect(
      calls,
      containsAllInOrder(<String>[
        'init',
        'createProject',
        'createComposition',
        'updateCompositionSettings',
        'setDefaultComposition',
        'createRasterLayer',
        'createCompositionLayer',
        'setActiveComposition',
        'setActiveLayer',
      ]),
    );
    expect(payloads['createComposition']?['width'], 320);
    expect(payloads['createComposition']?['height'], 180);
    expect(payloads['createComposition']?['durationFrames'], 120);
    expect(payloads['updateCompositionSettings']?['compositionId'], 2);
    expect(payloads['updateCompositionSettings']?['width'], 640);
    expect(payloads['updateCompositionSettings']?['height'], 360);
    expect(payloads['updateCompositionSettings']?['fpsNumerator'], 24);
    expect(payloads['updateCompositionSettings']?['durationFrames'], 240);
    expect(payloads['updateCompositionSettings']?['backgroundRgba'], <double>[
      0.1,
      0.2,
      0.3,
      1.0,
    ]);
    expect(payloads['setDefaultComposition']?['compositionId'], 2);
    expect(payloads['createRasterLayer']?['compositionId'], 2);
    expect(
      payloads['createRasterLayer']?['exposureMode'],
      EngineRasterExposureMode.exactFrame.value,
    );
    expect(payloads['createRasterLayer']?['sourceCompositionId'], 0);
    expect(payloads['createCompositionLayer']?['compositionId'], 1);
    expect(payloads['createCompositionLayer']?['sourceCompositionId'], 2);
    expect(payloads['setActiveLayer']?['compositionId'], 2);
    expect(payloads['setActiveLayer']?['layerId'], 4);
  });

  test('createComposition rejects invalid native response', () async {
    messenger.setMockMethodCallHandler(lifecycleChannel, (call) async {
      switch (call.method) {
        case 'init':
          return 3;
        case 'createProject':
          return <String, Object>{
            'statusCode': 0,
            'settings': const EngineProjectSettings.defaults()
                .toMethodChannelPayload(),
          };
        case 'createComposition':
          return <String, Object>{'statusCode': 0};
        default:
          return null;
      }
    });

    final container = ProviderContainer.test();
    addTearDown(container.dispose);
    final service = container.read(engineServiceProvider.notifier);

    await service.init(640, 480);
    await service.createProject(const EngineProjectSettings.defaults());
    await expectLater(
      service.createComposition(width: 320, height: 180, durationFrames: 120),
      throwsA(isA<PlatformException>()),
    );
  });
}
