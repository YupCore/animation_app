import 'dart:io';

import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_project_settings.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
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

  test('exposure parser normalizes blank drawing ids only', () {
    final legacyBlank =
        EngineExposureSpanSnapshot.fromMethodChannelMap(<String, Object>{
          'compositionId': 1,
          'layerId': 2,
          'start': 0,
          'length': 4,
          'drawingId': -1,
          'isBlank': true,
        });
    expect(legacyBlank.isBlank, isTrue);
    expect(legacyBlank.drawingId, 0);

    final hostBlank =
        EngineExposureSpanSnapshot.fromMethodChannelMap(<String, Object>{
          'compositionId': 1,
          'layerId': 2,
          'start': 4,
          'length': 2,
          'drawingId': 0,
          'isBlank': true,
        });
    expect(hostBlank.isBlank, isTrue);
    expect(hostBlank.drawingId, 0);

    final painted =
        EngineExposureSpanSnapshot.fromMethodChannelMap(<String, Object>{
          'compositionId': 1,
          'layerId': 2,
          'start': 6,
          'length': 3,
          'drawingId': 42,
          'isBlank': false,
        });
    expect(painted.isBlank, isFalse);
    expect(painted.drawingId, 42);

    expect(
      () => EngineExposureSpanSnapshot.fromMethodChannelMap(<String, Object>{
        'compositionId': 1,
        'layerId': 2,
        'start': 9,
        'length': 1,
        'drawingId': -1,
        'isBlank': false,
      }),
      throwsA(
        isA<FormatException>().having(
          (error) => error.message,
          'message',
          contains('nonblank exposure drawingId'),
        ),
      ),
    );
  });

  setUp(() {
    messenger.setMockMethodCallHandler(pathProviderChannel, (call) async {
      if (call.method == 'getApplicationDocumentsPath' ||
          call.method == 'getApplicationDocumentsDirectory') {
        return r'D:\tmp\docs';
      }
      if (call.method == 'getApplicationSupportPath' ||
          call.method == 'getApplicationSupportDirectory') {
        return r'D:\tmp\support';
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

  test('init passes app data as native preferences base path', () async {
    Map<Object?, Object?>? initPayload;
    messenger.setMockMethodCallHandler(lifecycleChannel, (call) async {
      if (call.method == 'init') {
        initPayload = Map<Object?, Object?>.from(call.arguments! as Map);
        return 99;
      }
      return null;
    });

    final container = ProviderContainer.test();
    addTearDown(container.dispose);

    await container.read(engineServiceProvider.notifier).init(640, 480);

    final windowsAppData = Platform.environment['APPDATA'];
    final expectedPrefsBase =
        Platform.isWindows &&
            windowsAppData != null &&
            windowsAppData.trim().isNotEmpty
        ? windowsAppData
        : r'D:\tmp\support';
    expect(initPayload?['docsPath'], expectedPrefsBase);
  });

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

  test('setActiveComposition stores returned native snapshot', () async {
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
                  'name': 'Nested Comp',
                  ...const EngineProjectSettings.defaults()
                      .toMethodChannelPayload(),
                },
              ],
            },
          };
        case 'setActiveComposition':
          return <String, Object>{
            'statusCode': 0,
            'projectSnapshot': <String, Object>{
              'defaultCompositionId': 1,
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
                  'name': 'Nested Native Truth',
                  'width': 1280,
                  'height': 720,
                  'fpsNumerator': 24,
                  'fpsDenominator': 1,
                  'durationFrames': 240,
                  'backgroundRgba': <double>[0.0, 0.0, 0.0, 1.0],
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
    await service.setActiveComposition(2);

    final snapshot = container.read(engineServiceProvider).projectSnapshot;
    expect(snapshot?.defaultCompositionId, 1);
    expect(snapshot?.activeCompositionId, 2);
    expect(snapshot?.compositions.last.name, 'Nested Native Truth');
    expect(snapshot?.compositions.last.width, 1280);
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
          return <String, Object>{
            'statusCode': 0,
            'compositionId': 2,
            'projectSnapshot': <String, Object>{
              'defaultCompositionId': 1,
              'activeCompositionId': 1,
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
                  'name': 'Composition 2',
                  ...const EngineProjectSettings.defaults()
                      .toMethodChannelPayload(),
                },
              ],
            },
          };
        case 'updateCompositionSettings':
          return 0;
        case 'setDefaultComposition':
          return <String, Object>{
            'statusCode': 0,
            'projectSnapshot': <String, Object>{
              'defaultCompositionId': 2,
              'activeCompositionId': 1,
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
                  'name': 'Composition 2',
                  ...const EngineProjectSettings.defaults()
                      .toMethodChannelPayload(),
                },
              ],
            },
          };
        case 'renameComposition':
          return <String, Object>{
            'statusCode': 0,
            'projectSnapshot': <String, Object>{
              'defaultCompositionId': 2,
              'activeCompositionId': 1,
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
                  ...const EngineProjectSettings.defaults()
                      .toMethodChannelPayload(),
                },
              ],
            },
          };
        case 'setActiveComposition':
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
                  ...const EngineProjectSettings.defaults()
                      .toMethodChannelPayload(),
                },
              ],
            },
          };
        case 'setActiveLayer':
        case 'setActiveFrame':
        case 'createBlankFrame':
        case 'duplicateDrawing':
        case 'duplicateLinkedDrawing':
        case 'insertHoldFrame':
        case 'clearExposure':
        case 'setOnionSkinSettings':
        case 'setPaintLayerExposureOptions':
          return 0;
        case 'createRasterLayer':
          return <String, Object>{'statusCode': 0, 'layerId': 4};
        case 'createCompositionLayer':
          return <String, Object>{'statusCode': 0, 'layerId': 5};
        case 'getCompositionLayers':
          return <String, Object>{
            'statusCode': 0,
            'compositionLayerList': <String, Object>{
              'compositionId': 2,
              'activeLayerId': 4,
              'layerCount': 1,
              'layers': <Object>[
                <String, Object>{
                  'compositionId': 2,
                  'id': 4,
                  'order': 0,
                  'kind': EngineLayerKind.raster.value,
                  'name': 'Ink',
                  'visible': true,
                  'locked': false,
                  'fxCount': 0,
                  'sourceCompositionId': 0,
                  'startFrame': 3,
                  'endFrameExclusive': 48,
                },
              ],
            },
          };
        case 'getCompositionTimeline':
          return <String, Object>{
            'statusCode': 0,
            'compositionTimeline': <String, Object>{
              'compositionId': 2,
              'activeLayerId': 4,
              'activeFrame': 12,
              'durationFrames': 240,
              'fpsNumerator': 24,
              'fpsDenominator': 1,
              'rasterLayerCount': 1,
              'exposureCount': 2,
              'onionEnabled': true,
              'onionPreviousCount': 2,
              'onionNextCount': 1,
              'onionPreviousOpacity': 0.4,
              'onionNextOpacity': 0.5,
              'onionPreviousTintRgba': <double>[1, 0, 0, 1],
              'onionNextTintRgba': <double>[0, 0, 1, 1],
              'onionSampling': EngineOnionSkinSampling.byDistinctDrawing.value,
              'rasterLayers': <Object>[
                <String, Object>{
                  'compositionId': 2,
                  'layerId': 4,
                  'creationMode':
                      EngineExposureCreationMode.fixedExposure.value,
                  'fixedExposureLength': 3,
                  'preBehavior': EnginePrePostBehavior.none.value,
                  'postBehavior': EnginePrePostBehavior.loop.value,
                  'exposureCount': 2,
                  'exposures': <Object>[
                    <String, Object>{
                      'compositionId': 2,
                      'layerId': 4,
                      'start': 0,
                      'length': 4,
                      'drawingId': 10,
                      'isBlank': false,
                    },
                    <String, Object>{
                      'compositionId': 2,
                      'layerId': 4,
                      'start': 4,
                      'length': 2,
                      'drawingId': -1,
                      'isBlank': true,
                    },
                  ],
                },
              ],
            },
          };
        case 'renameLayer':
        case 'setLayerVisible':
        case 'setLayerFrameRange':
        case 'deleteLayer':
        case 'moveLayer':
          return 0;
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
    await service.renameComposition(
      compositionId: compositionId,
      name: 'Comp Two',
    );
    final rasterLayerId = await service.createRasterLayer(
      compositionId: compositionId,
      creationMode: EngineExposureCreationMode.singleFrame,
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
    await service.setActiveFrame(compositionId: compositionId, frameIndex: 12);
    await service.createBlankFrame(
      compositionId: compositionId,
      layerId: rasterLayerId,
      frameIndex: 12,
    );
    await service.duplicateDrawing(
      compositionId: compositionId,
      layerId: rasterLayerId,
      frameIndex: 12,
    );
    await service.duplicateLinkedDrawing(
      compositionId: compositionId,
      layerId: rasterLayerId,
      frameIndex: 12,
    );
    await service.insertHoldFrame(
      compositionId: compositionId,
      layerId: rasterLayerId,
      frameIndex: 12,
    );
    await service.clearExposure(
      compositionId: compositionId,
      layerId: rasterLayerId,
      frameIndex: 12,
    );
    await service.setOnionSkinSettings(
      compositionId: compositionId,
      enabled: true,
      previousCount: 2,
      nextCount: 1,
      previousOpacity: 0.4,
      nextOpacity: 0.5,
      previousTintRgba: const <double>[1, 0, 0, 1],
      nextTintRgba: const <double>[0, 0, 1, 1],
      sampling: EngineOnionSkinSampling.byDistinctDrawing,
    );
    await service.setPaintLayerExposureOptions(
      compositionId: compositionId,
      layerId: rasterLayerId,
      creationMode: EngineExposureCreationMode.fixedExposure,
      fixedExposureLength: 3,
      postBehavior: EnginePrePostBehavior.loop,
      preBehavior: EnginePrePostBehavior.hold,
    );
    final layers = await service.getCompositionLayers(compositionId);
    final timeline = await service.getCompositionTimeline(compositionId);
    await service.renameLayer(
      compositionId: compositionId,
      layerId: rasterLayerId,
      name: 'Ink',
    );
    await service.setLayerVisible(
      compositionId: compositionId,
      layerId: rasterLayerId,
      visible: false,
    );
    await service.setLayerFrameRange(
      compositionId: compositionId,
      layerId: rasterLayerId,
      startFrame: 3,
      endFrameExclusive: 48,
    );
    await service.deleteLayer(
      compositionId: compositionId,
      layerId: compositionLayerId,
    );
    await service.moveLayer(
      compositionId: compositionId,
      layerId: rasterLayerId,
      beforeLayerId: 0,
    );

    expect(compositionId, 2);
    expect(rasterLayerId, 4);
    expect(compositionLayerId, 5);
    expect(layers.compositionId, compositionId);
    expect(layers.layers.single.kind, EngineLayerKind.raster);
    expect(layers.layers.single.name, 'Ink');
    expect(layers.layers.single.startFrame, 3);
    expect(layers.layers.single.endFrameExclusive, 48);
    expect(timeline.activeFrame, 12);
    expect(timeline.rasterLayers.single.exposures.last.isBlank, isTrue);
    expect(timeline.rasterLayers.single.exposures.last.drawingId, 0);
    expect(
      calls,
      containsAllInOrder(<String>[
        'init',
        'createProject',
        'createComposition',
        'updateCompositionSettings',
        'setDefaultComposition',
        'renameComposition',
        'createRasterLayer',
        'createCompositionLayer',
        'setActiveComposition',
        'setActiveLayer',
        'setActiveFrame',
        'createBlankFrame',
        'duplicateDrawing',
        'duplicateLinkedDrawing',
        'insertHoldFrame',
        'clearExposure',
        'setOnionSkinSettings',
        'setPaintLayerExposureOptions',
        'getCompositionLayers',
        'getCompositionTimeline',
        'renameLayer',
        'setLayerVisible',
        'setLayerFrameRange',
        'deleteLayer',
        'moveLayer',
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
    expect(payloads['renameComposition']?['compositionId'], 2);
    expect(payloads['renameComposition']?['name'], 'Comp Two');
    expect(payloads['createRasterLayer']?['compositionId'], 2);
    expect(
      payloads['createRasterLayer']?['creationMode'],
      EngineExposureCreationMode.singleFrame.value,
    );
    expect(payloads['createRasterLayer']?['sourceCompositionId'], 0);
    expect(payloads['createCompositionLayer']?['compositionId'], 1);
    expect(payloads['createCompositionLayer']?['sourceCompositionId'], 2);
    expect(payloads['setActiveLayer']?['compositionId'], 2);
    expect(payloads['setActiveLayer']?['layerId'], 4);
    expect(payloads['setActiveFrame']?['compositionId'], 2);
    expect(payloads['setActiveFrame']?['frameIndex'], 12);
    for (final method in <String>[
      'createBlankFrame',
      'duplicateDrawing',
      'duplicateLinkedDrawing',
      'insertHoldFrame',
      'clearExposure',
    ]) {
      expect(payloads[method]?['compositionId'], 2);
      expect(payloads[method]?['layerId'], 4);
      expect(payloads[method]?['frameIndex'], 12);
    }
    expect(payloads['setOnionSkinSettings']?['compositionId'], 2);
    expect(payloads['setOnionSkinSettings']?['enabled'], isTrue);
    expect(payloads['setOnionSkinSettings']?['previousCount'], 2);
    expect(payloads['setOnionSkinSettings']?['nextCount'], 1);
    expect(payloads['setOnionSkinSettings']?['previousOpacity'], 0.4);
    expect(payloads['setOnionSkinSettings']?['nextOpacity'], 0.5);
    expect(payloads['setOnionSkinSettings']?['previousTintRgba'], <double>[
      1,
      0,
      0,
      1,
    ]);
    expect(payloads['setOnionSkinSettings']?['nextTintRgba'], <double>[
      0,
      0,
      1,
      1,
    ]);
    expect(
      payloads['setOnionSkinSettings']?['sampling'],
      EngineOnionSkinSampling.byDistinctDrawing.value,
    );
    expect(payloads['setPaintLayerExposureOptions']?['compositionId'], 2);
    expect(payloads['setPaintLayerExposureOptions']?['layerId'], 4);
    expect(
      payloads['setPaintLayerExposureOptions']?['creationMode'],
      EngineExposureCreationMode.fixedExposure.value,
    );
    expect(payloads['setPaintLayerExposureOptions']?['fixedExposureLength'], 3);
    expect(
      payloads['setPaintLayerExposureOptions']?['preBehavior'],
      EnginePrePostBehavior.hold.value,
    );
    expect(
      payloads['setPaintLayerExposureOptions']?['postBehavior'],
      EnginePrePostBehavior.loop.value,
    );
    expect(payloads['getCompositionLayers']?['compositionId'], 2);
    expect(payloads['getCompositionTimeline']?['compositionId'], 2);
    expect(payloads['renameLayer']?['compositionId'], 2);
    expect(payloads['renameLayer']?['layerId'], 4);
    expect(payloads['renameLayer']?['name'], 'Ink');
    expect(payloads['setLayerVisible']?['compositionId'], 2);
    expect(payloads['setLayerVisible']?['layerId'], 4);
    expect(payloads['setLayerVisible']?['visible'], isFalse);
    expect(payloads['setLayerFrameRange']?['compositionId'], 2);
    expect(payloads['setLayerFrameRange']?['layerId'], 4);
    expect(payloads['setLayerFrameRange']?['startFrame'], 3);
    expect(payloads['setLayerFrameRange']?['endFrameExclusive'], 48);
    expect(payloads['deleteLayer']?['compositionId'], 2);
    expect(payloads['deleteLayer']?['layerId'], 5);
    expect(payloads['moveLayer']?['compositionId'], 2);
    expect(payloads['moveLayer']?['layerId'], 4);
    expect(payloads['moveLayer']?['beforeLayerId'], 0);
    expect(
      container
          .read(engineServiceProvider)
          .projectSnapshot
          ?.compositions
          .last
          .name,
      'Comp Two',
    );
    expect(
      container
          .read(engineServiceProvider)
          .projectSnapshot
          ?.defaultCompositionId,
      2,
    );
    expect(
      container
          .read(engineServiceProvider)
          .projectSnapshot
          ?.activeCompositionId,
      2,
    );
  });

  test('setActiveFrame rejects nonzero engine status', () async {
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
        case 'setActiveFrame':
          return 3;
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
      service.setActiveFrame(compositionId: 1, frameIndex: 12),
      throwsA(isA<PlatformException>()),
    );
  });

  test('deleteComposition sends typed payload and updates snapshot', () async {
    Map<dynamic, dynamic>? deletePayload;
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
                  'name': 'Nested',
                  ...const EngineProjectSettings.defaults()
                      .toMethodChannelPayload(),
                },
              ],
            },
          };
        case 'deleteComposition':
          deletePayload = call.arguments as Map<dynamic, dynamic>;
          return <String, Object>{
            'statusCode': 0,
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
    await service.deleteComposition(2);

    expect(deletePayload?['compositionId'], 2);
    final snapshot = container.read(engineServiceProvider).projectSnapshot;
    expect(snapshot?.activeCompositionId, 1);
    expect(snapshot?.compositions.map((composition) => composition.id), [1]);
  });

  test(
    'getCompositionLayers parses valid lists and rejects malformed responses',
    () async {
      var malformed = false;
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
          case 'getCompositionLayers':
            return <String, Object>{
              'statusCode': 0,
              'compositionLayerList': <String, Object>{
                'compositionId': 1,
                'activeLayerId': 7,
                'layerCount': malformed ? 2 : 1,
                'layers': <Object>[
                  <String, Object>{
                    'compositionId': 1,
                    'id': 7,
                    'order': 0,
                    'kind': EngineLayerKind.composition.value,
                    'name': 'Nested Comp',
                    'visible': true,
                    'locked': false,
                    'fxCount': 0,
                    'sourceCompositionId': 2,
                    'startFrame': 0,
                    'endFrameExclusive': 120,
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
      final layers = await service.getCompositionLayers(1);

      expect(layers.compositionId, 1);
      expect(layers.activeLayerId, 7);
      expect(layers.layers.single.kind, EngineLayerKind.composition);
      expect(layers.layers.single.sourceCompositionId, 2);

      malformed = true;
      await expectLater(
        service.getCompositionLayers(1),
        throwsA(isA<FormatException>()),
      );
    },
  );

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
