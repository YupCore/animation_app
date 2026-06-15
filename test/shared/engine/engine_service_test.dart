import 'dart:async';
import 'dart:convert';
import 'dart:io';

import 'package:animation_app/shared/engine/engine_effect_package.dart';
import 'package:animation_app/shared/engine/engine_frame_library_provider.dart';
import 'package:animation_app/shared/engine/engine_input.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_composition_settings.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:animation_app/shared/engine/engine_viewport_debug_state.dart';
import 'package:animation_app/shared/engine/engine_viewport_sampling_mode.dart';
import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:animation_app/shared/engine/binary/binary_reader.dart';
import 'package:flutter/services.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:path/path.dart' as p;

import '../../test_helpers/engine_defaults_fixture.dart';

void main() {
  TestWidgetsFlutterBinding.ensureInitialized();

  const lifecycleChannel = MethodChannel('engine/lifecycle');
  const inputChannel = MethodChannel('engine/input');
  const pathProviderChannel = MethodChannel('plugins.flutter.io/path_provider');
  const presentationEventsChannelName = 'engine/presentation_events';
  const exportEventsChannelName = 'engine/export_events';
  const presentationCodec = StandardMethodCodec();

  final messenger =
      TestDefaultBinaryMessengerBinding.instance.defaultBinaryMessenger;

  void setLifecycleHandler(Future<Object?> Function(MethodCall call) handler) {
    messenger.setMockMethodCallHandler(lifecycleChannel, (call) async {
      if (call.method == 'engineCommand') {
        final args = Map<Object?, Object?>.from(call.arguments! as Map);
        if (args['type'] == EngineCommandType.engineDefaultsGet.value) {
          return defaultEngineDefaultsCommandResponseFixture();
        }
      }
      return handler(call);
    });
  }

  void setPresentationEventsHandler() {
    messenger.setMockMessageHandler(presentationEventsChannelName, (
      ByteData? message,
    ) async {
      if (message == null) {
        return null;
      }
      final call = presentationCodec.decodeMethodCall(message);
      if (call.method == 'listen' || call.method == 'cancel') {
        return presentationCodec.encodeSuccessEnvelope(null);
      }
      return null;
    });
  }

  void setExportEventsHandler() {
    messenger.setMockMessageHandler(exportEventsChannelName, (
      ByteData? message,
    ) async {
      if (message == null) {
        return null;
      }
      final call = presentationCodec.decodeMethodCall(message);
      if (call.method == 'listen' || call.method == 'cancel') {
        return presentationCodec.encodeSuccessEnvelope(null);
      }
      return null;
    });
  }

  Future<void> pushPresentationEvent(Map<String, Object?> event) async {
    final completer = Completer<void>();
    await messenger.handlePlatformMessage(
      presentationEventsChannelName,
      presentationCodec.encodeSuccessEnvelope(event),
      (_) => completer.complete(),
    );
    await completer.future;
  }

  Future<void> pushExportEvent(Map<String, Object?> event) async {
    final completer = Completer<void>();
    await messenger.handlePlatformMessage(
      exportEventsChannelName,
      presentationCodec.encodeSuccessEnvelope(event),
      (_) => completer.complete(),
    );
    await completer.future;
  }

  test('Composition Settings defaults use opaque white background', () {
    expect(
      const EngineCompositionSettings.defaults()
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
    messenger.setMockMethodCallHandler(inputChannel, null);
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
    setLifecycleHandler((call) async {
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
    expect(
      initPayload?['userEffectsPath'],
      p.join(
        p.dirname(Platform.resolvedExecutable),
        'assets',
        'effects',
        'user',
      ),
    );
    final defaults = container.read(engineServiceProvider).engineDefaults;
    expect(defaults, isNotNull);
    expect(defaults!.newProjectComposition.width, 1920);
    expect(defaults.newProjectComposition.height, 1080);
    expect(defaults.newCompositionBackgroundRgba, <double>[0, 0, 0, 0]);
    expect(defaults.fixedExposureLength, 2);
    expect(defaults.smudgeToolSettings.type, BrushType.smudge);
    expect(defaults.smudgeToolSettings.size.baseValue, closeTo(42.0, 0.0001));
    expect(defaults.blurToolSettings.type, BrushType.blur);
    expect(
      defaults.blurToolSettings.blur.strength.baseValue,
      closeTo(0.75, 0.0001),
    );
    expect(defaults.liquifyToolSettings.type, BrushType.liquify);
    expect(defaults.liquifyToolSettings.liquify.mode, LiquifyMode.push);
    expect(
      defaults.liquifyToolSettings.liquify.strength.baseValue,
      closeTo(0.75, 0.0001),
    );
  });

  test('save/load update path only after native success', () async {
    var failSave = false;
    var failLoad = false;

    setLifecycleHandler((call) async {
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
    'getEffectPackageList and getEffectDiagnostics parse JSON lifecycle payloads',
    () async {
      setLifecycleHandler((call) async {
        switch (call.method) {
          case 'init':
            return 3;
          case 'getEffectPackageList':
            return <String, Object?>{
              'statusCode': 0,
              'packagesJson': jsonEncode(<Object?>[
                <String, Object?>{
                  'id': 'app.effects.invert',
                  'version': '1.0.0',
                  'name': 'Invert',
                  'category': 'color',
                  'tags': <String>['utility'],
                  'thumbnailRef': r'D:\assets\effects\invert\assets\thumb.webp',
                  'boundsExpansionPx': 0.0,
                  'timeDependent': false,
                  'parameterGroupCount': 1,
                  'programCount': 1,
                  'operationCount': 1,
                },
              ]),
            };
          case 'getEffectDiagnostics':
            return <String, Object?>{
              'statusCode': 0,
              'diagnosticsJson': jsonEncode(<Object?>[
                <String, Object?>{
                  'packagePath': r'D:\assets\effects\user\broken',
                  'effectId': 'app.effects.broken',
                  'category': 'validation',
                  'fieldPath': 'shaderApi',
                  'message': 'unsupported shader API',
                },
              ]),
            };
          default:
            return null;
        }
      });

      final container = ProviderContainer.test();
      addTearDown(container.dispose);
      final service = container.read(engineServiceProvider.notifier);

      await service.init(640, 480);
      final packages = await service.getEffectPackageList();
      final diagnostics = await service.getEffectDiagnostics();

      expect(packages, hasLength(1));
      expect(packages.single, isA<EngineEffectPackageInfo>());
      expect(packages.single.id, 'app.effects.invert');
      expect(diagnostics, hasLength(1));
      expect(diagnostics.single, isA<EngineEffectDiagnostic>());
      expect(diagnostics.single.fieldPath, 'shaderApi');
    },
  );

  test(
    'save/load reject nonzero engine status and keep previous path',
    () async {
      var saveStatus = 0;
      var loadStatus = 0;

      setLifecycleHandler((call) async {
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

  test('getMediaExportCapabilities parses typed response', () async {
    setLifecycleHandler((call) async {
      switch (call.method) {
        case 'init':
          return 7;
        case 'getMediaExportCapabilities':
          return <String, Object?>{
            'capabilities': <Object?>[
              <String, Object?>{
                'container': 'mp4',
                'codec': 'h264',
                'hardwareEncoders': <Object?>[
                  <String, Object?>{
                    'id': 'h264_nvenc',
                    'name': 'NVIDIA H.264',
                    'family': 'hardware',
                  },
                ],
                'softwareEncoders': <Object?>[
                  <String, Object?>{
                    'id': 'libx264',
                    'name': 'libx264',
                    'family': 'software',
                  },
                ],
                'supportsAudio': true,
                'audioEncoder': <String, Object?>{
                  'id': 'aac',
                  'name': 'AAC',
                  'family': 'software',
                },
              },
            ],
          };
        default:
          return null;
      }
    });

    final container = ProviderContainer.test();
    addTearDown(container.dispose);
    final service = container.read(engineServiceProvider.notifier);

    await service.init(640, 480);
    final capabilities = await service.getMediaExportCapabilities();
    final capability = capabilities.findCapability(
      container: EngineMediaExportContainer.mp4,
      codec: EngineMediaExportCodec.h264,
    );

    expect(capability, isNotNull);
    expect(capability!.hardwareEncoders.single.id, 'h264_nvenc');
    expect(capability.softwareEncoders.single.id, 'libx264');
  });

  test('getMediaExportCapabilities rejects malformed responses', () async {
    setLifecycleHandler((call) async {
      switch (call.method) {
        case 'init':
          return 7;
        case 'getMediaExportCapabilities':
          return <String, Object?>{'capabilities': 'bad'};
        default:
          return null;
      }
    });

    final container = ProviderContainer.test();
    addTearDown(container.dispose);
    final service = container.read(engineServiceProvider.notifier);

    await service.init(640, 480);
    await expectLater(
      service.getMediaExportCapabilities(),
      throwsA(isA<PlatformException>()),
    );
  });

  test('startMediaExport sends typed lifecycle payload', () async {
    Map<dynamic, dynamic>? exportPayload;
    setLifecycleHandler((call) async {
      switch (call.method) {
        case 'init':
          return 7;
        case 'createProject':
          return <String, Object?>{
            'statusCode': 0,
            'projectSnapshot': _projectSnapshotMap(),
          };
        case 'startMediaExport':
          exportPayload = call.arguments as Map<dynamic, dynamic>;
          return 0;
        default:
          return null;
      }
    });

    final container = ProviderContainer.test();
    addTearDown(container.dispose);
    final service = container.read(engineServiceProvider.notifier);

    await service.init(640, 480);
    await service.createProject(const EngineCompositionSettings.defaults());
    await service.startMediaExport(
      const EngineMediaExportRequest(
        compositionId: 1,
        outputPath: r'D:\exports\shot.mp4',
        container: EngineMediaExportContainer.mp4,
        codec: EngineMediaExportCodec.h264,
        encoderMode: EngineMediaExportEncoderMode.auto,
        rateControl: EngineMediaExportRateControl.vbr,
        bitrateMbps: 14,
        includeAudio: true,
      ),
    );

    expect(exportPayload?['compositionId'], 1);
    expect(exportPayload?['outputPath'], r'D:\exports\shot.mp4');
    expect(exportPayload?['container'], 'mp4');
    expect(exportPayload?['codec'], 'h264');
    expect(exportPayload?['encoderMode'], 'auto');
    expect(exportPayload?['rateControl'], 'vbr');
    expect(exportPayload?['bitrateMbps'], 14.0);
    expect(exportPayload?['includeAudio'], true);
  });

  test('exportEvents maps typed native events', () async {
    setExportEventsHandler();
    addTearDown(
      () => messenger.setMockMessageHandler(exportEventsChannelName, null),
    );

    final container = ProviderContainer.test();
    addTearDown(container.dispose);
    final service = container.read(engineServiceProvider.notifier);

    final events = <EngineMediaExportEvent>[];
    final subscription = service.exportEvents.listen(events.add);
    addTearDown(subscription.cancel);

    await pushExportEvent(<String, Object?>{
      'type': 'progress',
      'compositionId': 2,
      'outputPath': r'D:\exports\shot.webm',
      'progress': 80 / 240,
      'resolvedEncoderId': 'vp9_qsv',
      'resolvedEncoderName': 'Intel VP9',
    });
    await container.pump();

    expect(events, hasLength(1));
    expect(events.single, isA<EngineMediaExportProgressEvent>());
    expect(
      (events.single as EngineMediaExportProgressEvent).progress,
      80 / 240,
    );
  });

  test(
    'listBrushPresetsCommand exposes typed platform failure details',
    () async {
      setLifecycleHandler((call) async {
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
    setLifecycleHandler((call) async {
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
    setLifecycleHandler((call) async {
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

  test('setViewportCameraContext sends typed payload after init', () async {
    Map<dynamic, dynamic>? contextPayload;
    setLifecycleHandler((call) async {
      switch (call.method) {
        case 'init':
          return 3;
        case 'setViewportCameraContext':
          contextPayload = call.arguments as Map<dynamic, dynamic>;
          return 0;
        default:
          return null;
      }
    });

    final container = ProviderContainer.test();
    addTearDown(container.dispose);
    final service = container.read(engineServiceProvider.notifier);

    await service.setViewportCameraContext(
      const EngineViewportCameraContext(
        viewportWidth: 1280,
        viewportHeight: 720,
        compositionWidth: 1920,
        compositionHeight: 1080,
        devicePixelRatio: 1.25,
      ),
    );
    expect(contextPayload, isNull);

    await service.init(640, 480);
    await service.setViewportCameraContext(
      const EngineViewportCameraContext(
        viewportWidth: 1280,
        viewportHeight: 720,
        compositionWidth: 1920,
        compositionHeight: 1080,
        devicePixelRatio: 1.25,
      ),
    );

    expect(contextPayload?['viewportWidth'], 1280);
    expect(contextPayload?['viewportHeight'], 720);
    expect(contextPayload?['compositionWidth'], 1920);
    expect(contextPayload?['compositionHeight'], 1080);
    expect(contextPayload?['devicePixelRatio'], 1.25);
  });

  test('viewport debug methods read and send typed payloads', () async {
    Map<dynamic, dynamic>? interactionPayload;
    setLifecycleHandler((call) async {
      switch (call.method) {
        case 'init':
          return <String, Object?>{
            'initialized': true,
            'textureId': -1,
            'viewportDebugState': <String, Object?>{
              'enabled': true,
              'detachedActive': true,
              'focused': false,
              'width': 1280,
              'height': 720,
              'devicePixelRatio': 1.0,
            },
          };
        case 'getViewportDebugState':
          return <String, Object?>{
            'enabled': true,
            'detachedActive': true,
            'focused': true,
            'width': 1440,
            'height': 900,
            'devicePixelRatio': 1.25,
          };
        case 'setViewportInteractionState':
          interactionPayload = call.arguments as Map<dynamic, dynamic>;
          return 0;
        default:
          return null;
      }
    });

    final container = ProviderContainer.test();
    addTearDown(container.dispose);
    final service = container.read(engineServiceProvider.notifier);

    await service.init(640, 480);
    final debugState = await service.getViewportDebugState();
    await service.setViewportInteractionState(
      const EngineViewportInteractionState(
        selectedTool: 'brush',
        activeCompositionId: 7,
        activeLayerId: 12,
        activeLayerAcceptsInput: true,
        brushToolActive: true,
        transformToolActive: false,
      ),
    );

    expect(debugState.detachedActive, isTrue);
    expect(debugState.focused, isTrue);
    expect(debugState.width, 1440);
    expect(debugState.height, 900);
    expect(interactionPayload?['selectedTool'], 'brush');
    expect(interactionPayload?['activeCompositionId'], 7);
    expect(interactionPayload?['activeLayerId'], 12);
    expect(interactionPayload?['activeLayerAcceptsInput'], isTrue);
    expect(interactionPayload?['brushToolActive'], isTrue);
    expect(interactionPayload?['transformToolActive'], isFalse);
  });

  test(
    'viewport camera command methods route typed lifecycle payloads',
    () async {
      final calls = <(String method, Map<dynamic, dynamic>? payload)>[];
      setLifecycleHandler((call) async {
        switch (call.method) {
          case 'init':
            return 3;
          case 'panViewportBy':
          case 'zoomViewportAt':
          case 'resetViewportCamera':
          case 'setViewportActualSize':
          case 'setViewportSamplingMode':
            calls.add((call.method, call.arguments as Map<dynamic, dynamic>?));
            return 0;
          default:
            return null;
        }
      });

      final container = ProviderContainer.test();
      addTearDown(container.dispose);
      final service = container.read(engineServiceProvider.notifier);

      await service.init(640, 480);
      await service.panViewportBy(outputDx: 12.0, outputDy: -5.0);
      await service.zoomViewportAt(
        anchorOutputX: 320.0,
        anchorOutputY: 240.0,
        zoomFactor: 1.2,
      );
      await service.resetViewportCamera();
      await service.setViewportActualSize();
      await service.setViewportSamplingMode(
        EngineViewportSamplingMode.filtered,
      );

      expect(calls.map((entry) => entry.$1), [
        'panViewportBy',
        'zoomViewportAt',
        'resetViewportCamera',
        'setViewportActualSize',
        'setViewportSamplingMode',
      ]);
      expect(calls[0].$2?['outputDx'], 12.0);
      expect(calls[0].$2?['outputDy'], -5.0);
      expect(calls[1].$2?['anchorOutputX'], 320.0);
      expect(calls[1].$2?['anchorOutputY'], 240.0);
      expect(calls[4].$2?['mode'], EngineViewportSamplingMode.filtered.value);
      expect(calls[1].$2?['zoomFactor'], 1.2);
      expect(calls[2].$2, isEmpty);
      expect(calls[3].$2, isEmpty);
    },
  );

  test('setTransformOverlaySettings sends typed payload after init', () async {
    Map<dynamic, dynamic>? overlayPayload;
    setLifecycleHandler((call) async {
      switch (call.method) {
        case 'init':
          return 3;
        case 'setTransformOverlaySettings':
          overlayPayload = call.arguments as Map<dynamic, dynamic>;
          return 0;
        default:
          return null;
      }
    });

    final container = ProviderContainer.test();
    addTearDown(container.dispose);
    final service = container.read(engineServiceProvider.notifier);

    await service.setTransformOverlaySettings(
      const EngineTransformOverlaySettings(
        enabled: true,
        mode: EngineTransformOverlayMode.rotate,
        activeCompositionId: 7,
        activeLayerId: 12,
        pivotCompensationEnabled: false,
      ),
    );
    expect(overlayPayload, isNull);

    await service.init(640, 480);
    await service.setTransformOverlaySettings(
      const EngineTransformOverlaySettings(
        enabled: true,
        mode: EngineTransformOverlayMode.rotate,
        activeCompositionId: 7,
        activeLayerId: 12,
        pivotCompensationEnabled: false,
      ),
    );

    expect(overlayPayload?['enabled'], isTrue);
    expect(overlayPayload?['mode'], EngineTransformOverlayMode.rotate.value);
    expect(overlayPayload?['activeCompositionId'], 7);
    expect(overlayPayload?['activeLayerId'], 12);
    expect(overlayPayload?['space'], EngineTransformOverlaySpace.local.value);
    expect(overlayPayload?['pivotCompensationEnabled'], isFalse);
    expect(overlayPayload?['snapEnabled'], isFalse);
    expect(overlayPayload?['translateSnap'], 8.0);
    expect(overlayPayload?['rotateSnapDegrees'], 15.0);
    expect(overlayPayload?['scaleSnap'], 0.1);
  });

  test(
    'transform lifecycle methods parse target kind and keep targetKind payload key',
    () async {
      final overridePayloads = <Map<dynamic, dynamic>>[];
      Map<dynamic, dynamic>? resetPayload;
      setLifecycleHandler((call) async {
        switch (call.method) {
          case 'init':
            return 3;
          case 'createProject':
            return <String, Object?>{
              'statusCode': 0,
              'projectSnapshot': _projectSnapshotMap(),
            };
          case 'getTransform':
            final payload = call.arguments as Map<dynamic, dynamic>;
            overridePayloads.add(payload);
            return <String, Object?>{
              'statusCode': 0,
              'transform': <String, Object?>{
                'compositionId': payload['compositionId'] as int,
                'layerId': payload['layerId'] as int,
                'targetKind': payload['targetKind'] as int,
                'sourceInstanceId': payload['sourceInstanceId'] as int,
                'anchorX': 12.0,
                'anchorY': 18.0,
                'positionX': 4.0,
                'positionY': -6.0,
                'scaleX': 1.25,
                'scaleY': 0.75,
                'rotationRadians': 0.5,
              },
            };
          case 'resetTransform':
            resetPayload = call.arguments as Map<dynamic, dynamic>;
            return 0;
          default:
            return null;
        }
      });

      final container = ProviderContainer.test();
      addTearDown(container.dispose);
      final service = container.read(engineServiceProvider.notifier);

      await service.init(640, 480);
      await service.createProject(const EngineCompositionSettings.defaults());
      final layerTransform = await service.getTransform(
        compositionId: 7,
        layerId: 11,
        targetKind: EngineTransformTargetKind.layer,
        sourceInstanceId: 0,
      );
      final sourceInstanceTransform = await service.getTransform(
        compositionId: 7,
        layerId: 11,
        targetKind: EngineTransformTargetKind.sourceInstance,
        sourceInstanceId: 42,
      );
      await service.resetTransform(
        compositionId: 7,
        layerId: 11,
        targetKind: EngineTransformTargetKind.sourceInstance,
        sourceInstanceId: 42,
      );

      expect(overridePayloads, hasLength(2));
      expect(
        overridePayloads[0]['targetKind'],
        EngineTransformTargetKind.layer.value,
      );
      expect(overridePayloads[0]['sourceInstanceId'], 0);
      expect(
        overridePayloads[1]['targetKind'],
        EngineTransformTargetKind.sourceInstance.value,
      );
      expect(overridePayloads[1]['sourceInstanceId'], 42);
      expect(layerTransform.targetKind, EngineTransformTargetKind.layer);
      expect(layerTransform.sourceInstanceId, 0);
      expect(
        sourceInstanceTransform.targetKind,
        EngineTransformTargetKind.sourceInstance,
      );
      expect(sourceInstanceTransform.sourceInstanceId, 42);
      expect(
        resetPayload?['targetKind'],
        EngineTransformTargetKind.sourceInstance.value,
      );
      expect(resetPayload?['sourceInstanceId'], 42);
    },
  );

  test(
    'createProject sends typed payload and stores returned settings',
    () async {
      Map<dynamic, dynamic>? createPayload;
      setLifecycleHandler((call) async {
        switch (call.method) {
          case 'init':
            return 3;
          case 'createProject':
            createPayload = call.arguments as Map<dynamic, dynamic>;
            return <String, Object>{
              'statusCode': 0,
              'projectSnapshot': _projectSnapshotMap(
                const EngineCompositionSettings(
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
              ),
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
        const EngineCompositionSettings(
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
      expect(state.projectSnapshot?.compositions.single.width, 1280);
      expect(state.projectSnapshot?.compositions.single.height, 720);
      expect(state.projectSnapshot?.compositions.single.fpsNumerator, 24);
    },
  );

  test('createProject failure does not update active project state', () async {
    setLifecycleHandler((call) async {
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
      service.createProject(const EngineCompositionSettings.defaults()),
      throwsA(isA<PlatformException>()),
    );
    expect(container.read(engineServiceProvider).projectReady, isFalse);
  });

  test('load stores returned project snapshot after native success', () async {
    setLifecycleHandler((call) async {
      switch (call.method) {
        case 'init':
          return 3;
        case 'load':
          return <String, Object>{
            'statusCode': 0,
            'projectSnapshot': _projectSnapshotMap(
              const EngineCompositionSettings(
                width: 2048,
                height: 1024,
                fpsNumerator: 30,
                fpsDenominator: 1,
                durationFrames: 300,
                backgroundR: 0.0,
                backgroundG: 0.0,
                backgroundB: 0.0,
                backgroundA: 0.0,
              ),
            ),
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
    expect(state.projectSnapshot?.compositions.single.width, 2048);
    expect(state.projectSnapshot?.compositions.single.height, 1024);
    expect(state.projectSnapshot?.compositions.single.durationFrames, 300);
  });

  test('createProject stores returned project snapshot', () async {
    setLifecycleHandler((call) async {
      switch (call.method) {
        case 'init':
          return 3;
        case 'createProject':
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
                  ...const EngineCompositionSettings.defaults()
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
    await service.createProject(const EngineCompositionSettings.defaults());

    final snapshot = container.read(engineServiceProvider).projectSnapshot;
    expect(snapshot?.defaultCompositionId, 1);
    expect(snapshot?.activeCompositionId, 1);
    expect(snapshot?.compositions.single.id, 1);
    expect(snapshot?.compositions.single.name, 'Composition 1');
  });

  test('getProjectSnapshot parses explicit lifecycle snapshot', () async {
    setLifecycleHandler((call) async {
      switch (call.method) {
        case 'init':
          return 3;
        case 'createProject':
          return <String, Object>{
            'statusCode': 0,
            'projectSnapshot': _projectSnapshotMap(),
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
                  ...const EngineCompositionSettings.defaults()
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
    await service.createProject(const EngineCompositionSettings.defaults());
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
    setLifecycleHandler((call) async {
      switch (call.method) {
        case 'init':
          return 3;
        case 'createProject':
          return <String, Object>{
            'statusCode': 0,
            'projectSnapshot': <String, Object>{
              'defaultCompositionId': 1,
              'activeCompositionId': 1,
              'compositionCount': 2,
              'compositions': <Object>[
                <String, Object>{
                  'id': 1,
                  'name': 'Composition 1',
                  ...const EngineCompositionSettings.defaults()
                      .toMethodChannelPayload(),
                },
                <String, Object>{
                  'id': 2,
                  'name': 'Nested Comp',
                  ...const EngineCompositionSettings.defaults()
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
                  ...const EngineCompositionSettings.defaults()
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
    await service.createProject(const EngineCompositionSettings.defaults());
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
    final commandTypes = <EngineCommandType>[];
    final commandPayloads = <EngineCommandType, Uint8List>{};
    setLifecycleHandler((call) async {
      calls.add(call.method);
      if (call.arguments is Map<dynamic, dynamic>) {
        payloads[call.method] = call.arguments as Map<dynamic, dynamic>;
      }
      switch (call.method) {
        case 'engineCommand':
          final args = Map<dynamic, dynamic>.from(call.arguments! as Map);
          final type = _engineCommandTypeFromValue(args['type'] as int);
          commandTypes.add(type);
          commandPayloads[type] = args['payload'] as Uint8List;
          return <String, Object>{
            'statusCode': 0,
            'payload': Uint8List(0),
            'payloadSize': 0,
          };
        case 'init':
          return 3;
        case 'createProject':
          return <String, Object>{
            'statusCode': 0,
            'projectSnapshot': _projectSnapshotMap(),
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
                  ...const EngineCompositionSettings.defaults()
                      .toMethodChannelPayload(),
                },
                <String, Object>{
                  'id': 2,
                  'name': 'Composition 2',
                  ...const EngineCompositionSettings.defaults()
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
                  ...const EngineCompositionSettings.defaults()
                      .toMethodChannelPayload(),
                },
                <String, Object>{
                  'id': 2,
                  'name': 'Composition 2',
                  ...const EngineCompositionSettings.defaults()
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
                  ...const EngineCompositionSettings.defaults()
                      .toMethodChannelPayload(),
                },
                <String, Object>{
                  'id': 2,
                  'name': 'Comp Two',
                  ...const EngineCompositionSettings.defaults()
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
                  ...const EngineCompositionSettings.defaults()
                      .toMethodChannelPayload(),
                },
                <String, Object>{
                  'id': 2,
                  'name': 'Comp Two',
                  ...const EngineCompositionSettings.defaults()
                      .toMethodChannelPayload(),
                },
              ],
            },
          };
        case 'setActiveLayer':
        case 'setActiveFrame':
          return 0;
        case 'createRasterLayer':
          return <String, Object>{'statusCode': 0, 'layerId': 4};
        case 'createCompositionLayer':
          return <String, Object>{'statusCode': 0, 'layerId': 5};
        case 'precomposeLayers':
          return <String, Object>{
            'statusCode': 0,
            'compositionId': 3,
            'layerId': 6,
            'projectSnapshot': <String, Object>{
              'defaultCompositionId': 2,
              'activeCompositionId': 2,
              'compositionCount': 3,
              'compositions': <Object>[
                <String, Object>{
                  'id': 1,
                  'name': 'Composition 1',
                  ...const EngineCompositionSettings.defaults()
                      .toMethodChannelPayload(),
                },
                <String, Object>{
                  'id': 2,
                  'name': 'Comp Two',
                  ...const EngineCompositionSettings.defaults()
                      .toMethodChannelPayload(),
                },
                <String, Object>{
                  'id': 3,
                  'name': 'Nested Ink',
                  ...const EngineCompositionSettings.defaults()
                      .toMethodChannelPayload(),
                },
              ],
            },
          };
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
                  'maskCount': 1,
                  'isMaskSource': true,
                  'maskTargetLayerId': 9,
                  'startFrame': 3,
                  'endFrameExclusive': 48,
                  'anchorX': 960.0,
                  'anchorY': 540.0,
                  'positionX': 0.0,
                  'positionY': 0.0,
                  'scaleX': 1.0,
                  'scaleY': 1.0,
                  'rotationDegrees': 0.0,
                  'opacity': 1.0,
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
              'animatedPropertyGroupCount': 0,
              'animatedPropertyChannelCount': 0,
              'keyframeCount': 0,
              'onionEnabled': true,
              'onionPreviousCount': 2,
              'onionNextCount': 1,
              'onionColorMode': EngineOnionSkinColorMode.halfColor.value,
              'onionOpacityLevelsEnabled': true,
              'onionOpacityStart': 0.4,
              'onionOpacityStep': 0.1,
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
              'animatedPropertyGroups': const <Object>[],
            },
          };
        case 'requestRasterPayloadThumbnail':
          return <String, Object>{
            'textureId': 77,
            'width': (call.arguments as Map)['outputSize'] as int,
            'height': (call.arguments as Map)['outputSize'] as int,
          };
        default:
          return null;
      }
    });

    final container = ProviderContainer.test();
    addTearDown(container.dispose);
    final service = container.read(engineServiceProvider.notifier);

    await service.init(640, 480);
    await service.createProject(const EngineCompositionSettings.defaults());
    final compositionId = await service.createComposition(
      const EngineCompositionSettings(
        width: 320,
        height: 180,
        fpsNumerator: 24,
        fpsDenominator: 1,
        durationFrames: 120,
        backgroundR: 0,
        backgroundG: 0,
        backgroundB: 0,
        backgroundA: 0,
      ),
    );
    await service.updateCompositionSettings(
      compositionId: compositionId,
      settings: const EngineCompositionSettings(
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
    final precomposeResult = await service.precomposeLayers(
      compositionId: compositionId,
      layerIds: [rasterLayerId, compositionLayerId],
      name: 'Nested Ink',
    );
    await service.setActiveComposition(compositionId);
    await service.setActiveLayer(
      compositionId: compositionId,
      layerId: rasterLayerId,
    );
    await service.setActiveFrame(compositionId: compositionId, frameIndex: 12);
    await service.createFrameReference(
      compositionId: compositionId,
      layerId: rasterLayerId,
      frameIndex: 13,
      payloadId: 0,
    );
    await service.setOnionSkinSettings(
      compositionId: compositionId,
      enabled: true,
      previousCount: 2,
      nextCount: 1,
      colorMode: EngineOnionSkinColorMode.halfColor,
      opacityLevelsEnabled: true,
      opacityStart: 0.4,
      opacityStep: 0.1,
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
    await service.setLayerAudioEnabled(
      compositionId: compositionId,
      layerId: rasterLayerId,
      audioEnabled: false,
    );
    await service.setLayerBlendMode(
      compositionId: compositionId,
      layerId: rasterLayerId,
      blendMode: EngineLayerBlendMode.overlay,
    );
    await service.setLayerFrameRange(
      compositionId: compositionId,
      layerId: rasterLayerId,
      startFrame: 3,
      endFrameExclusive: 48,
    );
    await service.setLayerProperties(
      compositionId: compositionId,
      layerId: rasterLayerId,
      positionX: 120.0,
      positionY: 80.0,
      scaleX: 1.25,
      scaleY: 0.75,
      rotationDegrees: 15.0,
      anchorX: 640.0,
      anchorY: 360.0,
      opacity: 0.5,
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
    final thumbnail = await service.requestRasterPayloadThumbnail(
      const EngineRasterPayloadThumbnailRequest(payloadId: 10, outputSize: 64),
    );
    await service.deleteRasterPayloadReferences(payloadId: 0);

    expect(compositionId, 2);
    expect(rasterLayerId, 4);
    expect(compositionLayerId, 5);
    expect(precomposeResult, const (3, 6));
    expect(layers.compositionId, compositionId);
    expect(layers.layers.single.kind, EngineLayerKind.raster);
    expect(layers.layers.single.name, 'Ink');
    expect(layers.layers.single.maskCount, 1);
    expect(layers.layers.single.isMaskSource, isTrue);
    expect(layers.layers.single.maskTargetLayerId, 9);
    expect(layers.layers.single.startFrame, 3);
    expect(layers.layers.single.endFrameExclusive, 48);
    expect(timeline.activeFrame, 12);
    expect(timeline.rasterLayers.single.exposures.last.isBlank, isTrue);
    expect(timeline.rasterLayers.single.exposures.last.drawingId, 0);
    expect(
      calls.where((method) => method != 'engineCommand').toList(),
      containsAllInOrder(<String>[
        'init',
        'createProject',
        'createComposition',
        'updateCompositionSettings',
        'setDefaultComposition',
        'renameComposition',
        'createRasterLayer',
        'createCompositionLayer',
        'precomposeLayers',
        'setActiveComposition',
        'setActiveLayer',
        'setActiveFrame',
        'getCompositionLayers',
        'getCompositionTimeline',
      ]),
    );
    expect(
      commandTypes,
      containsAllInOrder(<EngineCommandType>[
        EngineCommandType.createFrameReference,
        EngineCommandType.setOnionSkinSettings,
        EngineCommandType.setPaintLayerExposureOptions,
        EngineCommandType.renameLayer,
        EngineCommandType.setLayerVisible,
        EngineCommandType.setLayerAudioEnabled,
        EngineCommandType.setLayerBlendMode,
        EngineCommandType.setLayerFrameRange,
        EngineCommandType.setLayerProperties,
        EngineCommandType.deleteLayer,
        EngineCommandType.moveLayer,
        EngineCommandType.deleteRasterPayloadReferences,
      ]),
    );
    expect(thumbnail.textureId, 77);
    expect(thumbnail.width, 64);
    expect(thumbnail.height, 64);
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
    expect(payloads['precomposeLayers']?['compositionId'], 2);
    expect(payloads['precomposeLayers']?['layerIds'], [4, 5]);
    expect(payloads['precomposeLayers']?['name'], 'Nested Ink');
    expect(payloads['setActiveLayer']?['compositionId'], 2);
    expect(payloads['setActiveLayer']?['layerId'], 4);
    expect(payloads['setActiveFrame']?['compositionId'], 2);
    expect(payloads['setActiveFrame']?['frameIndex'], 12);
    expect(
      _readFrameReferenceCommand(
        commandPayloads[EngineCommandType.createFrameReference]!,
      ),
      (2, 4, 13, 0),
    );
    final onion = _readOnionSkinCommand(
      commandPayloads[EngineCommandType.setOnionSkinSettings]!,
    );
    expect(onion.compositionId, 2);
    expect(onion.enabled, isTrue);
    expect(onion.previousCount, 2);
    expect(onion.nextCount, 1);
    expect(onion.colorMode, EngineOnionSkinColorMode.halfColor.value);
    expect(onion.opacityLevelsEnabled, isTrue);
    expect(onion.opacityStart, closeTo(0.4, 0.0001));
    expect(onion.opacityStep, closeTo(0.1, 0.0001));
    expect(onion.previousTintRgba, <double>[1, 0, 0, 1]);
    expect(onion.nextTintRgba, <double>[0, 0, 1, 1]);
    expect(onion.sampling, EngineOnionSkinSampling.byDistinctDrawing.value);
    expect(
      _readPaintExposureOptionsCommand(
        commandPayloads[EngineCommandType.setPaintLayerExposureOptions]!,
      ),
      (
        2,
        4,
        EngineExposureCreationMode.fixedExposure.value,
        3,
        EnginePrePostBehavior.hold.value,
        EnginePrePostBehavior.loop.value,
      ),
    );
    expect(payloads['getCompositionLayers']?['compositionId'], 2);
    expect(payloads['getCompositionTimeline']?['compositionId'], 2);
    expect(
      _readLayerNameCommand(commandPayloads[EngineCommandType.renameLayer]!),
      (2, 4, 'Ink'),
    );
    expect(
      _readLayerVisibleCommand(
        commandPayloads[EngineCommandType.setLayerVisible]!,
      ),
      (2, 4, false),
    );
    expect(
      _readLayerVisibleCommand(
        commandPayloads[EngineCommandType.setLayerAudioEnabled]!,
      ),
      (2, 4, false),
    );
    expect(
      _readLayerBlendModeCommand(
        commandPayloads[EngineCommandType.setLayerBlendMode]!,
      ),
      (2, 4, EngineLayerBlendMode.overlay),
    );
    expect(
      _readLayerFrameRangeCommand(
        commandPayloads[EngineCommandType.setLayerFrameRange]!,
      ),
      (2, 4, 3, 48),
    );
    expect(
      _readLayerPropertiesCommand(
        commandPayloads[EngineCommandType.setLayerProperties]!,
      ),
      (2, 4, 120.0, 80.0, 1.25, 0.75, 15.0, 640.0, 360.0, 0.5),
    );
    expect(
      _readLayerIdCommand(commandPayloads[EngineCommandType.deleteLayer]!),
      (2, 5),
    );
    expect(
      _readLayerMoveCommand(commandPayloads[EngineCommandType.moveLayer]!),
      (2, 4, 0),
    );
    expect(
      _readRasterPayloadCommand(
        commandPayloads[EngineCommandType.deleteRasterPayloadReferences]!,
      ),
      0,
    );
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

  test(
    'media import and effect lifecycle methods use typed payloads',
    () async {
      final payloads = <String, Map<dynamic, dynamic>>{};
      const importedStill = <String, Object>{
        'sourceId': 1,
        'sourceType': 0,
        'timingMode': 1,
        'alphaMode': 1,
        'hasVideo': false,
        'hasAudio': false,
        'canCreateMediaLayer': true,
        'canCreateAudioLayer': false,
        'audioStreamIndex': 0,
        'audioSampleRate': 0,
        'audioChannelCount': 0,
        'streamIndex': 0,
        'width': 640,
        'height': 360,
        'sourceFpsNumerator': 0,
        'sourceFpsDenominator': 0,
        'interpretFpsNumerator': 24,
        'interpretFpsDenominator': 1,
        'durationFrames': 1,
        'defaultLayerDurationFrames': 120,
        'sourceInFrame': 0,
        'sourceOutFrameExclusive': 1,
        'sourceInSeconds': 0.0,
        'sourceOutSeconds': 1 / 24,
        'audioDurationSeconds': 0.0,
        'playbackRate': 1.0,
        'sourceRevision': 42,
        'primaryUri': 'file:///D:/media/still.png',
        'displayName': 'still.png',
        'sequencePattern': '',
        'sequenceEntries': <String>[],
      };
      const importedSequence = <String, Object>{
        'sourceId': 2,
        'sourceType': 1,
        'timingMode': 1,
        'alphaMode': 1,
        'hasVideo': false,
        'hasAudio': false,
        'canCreateMediaLayer': true,
        'canCreateAudioLayer': false,
        'audioStreamIndex': 0,
        'audioSampleRate': 0,
        'audioChannelCount': 0,
        'streamIndex': 0,
        'width': 1280,
        'height': 720,
        'sourceFpsNumerator': 0,
        'sourceFpsDenominator': 0,
        'interpretFpsNumerator': 24,
        'interpretFpsDenominator': 1,
        'durationFrames': 3,
        'defaultLayerDurationFrames': 3,
        'sourceInFrame': 0,
        'sourceOutFrameExclusive': 3,
        'sourceInSeconds': 0.0,
        'sourceOutSeconds': 0.125,
        'audioDurationSeconds': 0.0,
        'playbackRate': 1.0,
        'sourceRevision': 77,
        'primaryUri': 'file:///D:/media/shot_0001.png',
        'displayName': 'shot_0001.png',
        'sequencePattern': 'shot_%04d.png',
        'sequenceEntries': <String>[
          'file:///D:/media/shot_0001.png',
          'file:///D:/media/shot_0002.png',
          'file:///D:/media/shot_0003.png',
        ],
      };

      setLifecycleHandler((call) async {
        if (call.arguments case final Map<dynamic, dynamic> args) {
          payloads[call.method] = args;
        }
        switch (call.method) {
          case 'init':
            return 3;
          case 'createProject':
            return <String, Object>{
              'statusCode': 0,
              'projectSnapshot': _projectSnapshotMap(),
            };
          case 'importMediaFile':
            return <String, Object>{
              'statusCode': 0,
              'importedMedia': <Object>[importedStill],
            };
          case 'importMediaFolder':
            return <String, Object>{
              'statusCode': 0,
              'importedMedia': <Object>[importedSequence],
            };
          case 'createMediaLayer':
            return <String, Object>{'statusCode': 0, 'layerId': 12};
          case 'addLayerEffect':
            return <String, Object>{'statusCode': 0, 'effectIndex': 1};
          case 'updateLayerEffect':
          case 'removeLayerEffect':
          case 'setLayerEffectEnabled':
            return 0;
          default:
            return null;
        }
      });

      final container = ProviderContainer.test();
      addTearDown(container.dispose);
      final service = container.read(engineServiceProvider.notifier);

      await service.init(640, 480);
      await service.createProject(const EngineCompositionSettings.defaults());

      final imported = await service.importMediaFile(
        path: '  D:/media/still.png  ',
        compositionId: 1,
      );
      final still = imported.single;
      final sequences = await service.importMediaFolder(
        folderPath: 'D:/media',
        compositionId: 1,
      );
      final layerId = await service.createMediaLayer(
        compositionId: 1,
        importedMedia: still,
        startFrame: 6,
        layerDurationFrames: 90,
        labelSlot: 2,
        name: ' Imported Still ',
      );
      final effectIndex = await service.addLayerEffect(
        compositionId: 1,
        layerId: layerId,
        effectType: EngineEffectType.fastBlur,
        param0: 8.5,
        param1: 4.25,
        param2: 0.0,
        param3: 1.0,
      );
      await service.updateLayerEffect(
        compositionId: 1,
        layerId: layerId,
        effectIndex: effectIndex,
        effectType: EngineEffectType.fastBlur,
        enabled: false,
        param0: 12.0,
        param1: 6.0,
        param2: 0.0,
        param3: 1.0,
      );
      await service.setLayerEffectEnabled(
        compositionId: 1,
        layerId: layerId,
        effectIndex: effectIndex,
        enabled: true,
      );
      await service.removeLayerEffect(
        compositionId: 1,
        layerId: layerId,
        effectIndex: effectIndex,
      );

      expect(still.sourceType, EngineMediaSourceType.staticImage);
      expect(still.width, 640);
      expect(still.defaultLayerDurationFrames, 120);
      expect(still.primaryUri, 'file:///D:/media/still.png');
      expect(sequences.single.sourceType, EngineMediaSourceType.imageSequence);
      expect(sequences.single.sequencePattern, 'shot_%04d.png');
      expect(sequences.single.sequenceEntries, hasLength(3));
      expect(layerId, 12);
      expect(effectIndex, 1);

      expect(payloads['importMediaFile']?['path'], 'D:/media/still.png');
      expect(payloads['importMediaFile']?['compositionId'], 1);
      expect(payloads['importMediaFolder']?['folderPath'], 'D:/media');
      expect(payloads['createMediaLayer']?['compositionId'], 1);
      expect(payloads['createMediaLayer']?['startFrame'], 6);
      expect(payloads['createMediaLayer']?['layerDurationFrames'], 90);
      expect(payloads['createMediaLayer']?['labelSlot'], 2);
      expect(payloads['createMediaLayer']?['name'], 'Imported Still');
      expect(
        payloads['createMediaLayer']?['sourceType'],
        EngineMediaSourceType.staticImage.value,
      );
      expect(payloads['createMediaLayer']?['primaryUri'], still.primaryUri);
      expect(payloads['createMediaLayer']?['sequenceEntries'], <String>[]);
      expect(payloads['addLayerEffect']?['compositionId'], 1);
      expect(payloads['addLayerEffect']?['layerId'], 12);
      expect(
        payloads['addLayerEffect']?['effectType'],
        EngineEffectType.fastBlur.value,
      );
      expect(payloads['addLayerEffect']?['enabled'], isTrue);
      expect(payloads['addLayerEffect']?['param0'], 8.5);
      expect(payloads['updateLayerEffect']?['effectIndex'], 1);
      expect(payloads['updateLayerEffect']?['enabled'], isFalse);
      expect(payloads['updateLayerEffect']?['param0'], 12.0);
      expect(payloads['setLayerEffectEnabled']?['effectIndex'], 1);
      expect(payloads['setLayerEffectEnabled']?['enabled'], isTrue);
      expect(payloads['removeLayerEffect']?['effectIndex'], 1);
    },
  );

  test(
    'layer effect keyframe helpers target effect parameter domain',
    () async {
      final commandPayloads = <EngineCommandType, List<Uint8List>>{};
      setLifecycleHandler((call) async {
        switch (call.method) {
          case 'init':
            return 3;
          case 'createProject':
            return <String, Object>{
              'statusCode': 0,
              'projectSnapshot': _projectSnapshotMap(),
            };
          case 'engineCommand':
            final args = Map<dynamic, dynamic>.from(call.arguments! as Map);
            final type = _engineCommandTypeFromValue(args['type'] as int);
            commandPayloads
                .putIfAbsent(type, () => <Uint8List>[])
                .add(args['payload'] as Uint8List);
            return <String, Object>{'statusCode': 0};
          default:
            return null;
        }
      });

      final container = ProviderContainer.test();
      addTearDown(container.dispose);
      final service = container.read(engineServiceProvider.notifier);

      await service.init(640, 480);
      await service.createProject(const EngineCompositionSettings.defaults());
      await service.setLayerEffectKeyframe(
        compositionId: 1,
        layerId: 9,
        effectIndex: 2,
        parameterIndex: 1,
        frameIndex: 4,
        value: 3.5,
      );
      await service.removeLayerEffectKeyframe(
        compositionId: 1,
        layerId: 9,
        effectIndex: 2,
        parameterIndex: 1,
        timeUnits: const [4000000],
      );

      expect(
        _readSetPropertyKeyframeCommand(
          commandPayloads[EngineCommandType.setPropertyKeyframe]!.single,
        ),
        (
          1,
          9,
          EngineAnimatedPropertyDomain.layerEffectParameter.value,
          2,
          1,
          4000000,
          3.5,
        ),
      );
      final deleteCommand = _readDeletePropertyKeyframesCommand(
        commandPayloads[EngineCommandType.deletePropertyKeyframes]!.single,
      );
      expect(deleteCommand.$1, 1);
      expect(deleteCommand.$2, 9);
      expect(
        deleteCommand.$3,
        EngineAnimatedPropertyDomain.layerEffectParameter.value,
      );
      expect(deleteCommand.$4, 2);
      expect(deleteCommand.$5, 1);
      expect(deleteCommand.$6, [4000000]);
    },
  );

  test('mask animation commands target layer mask domain', () async {
    final commandPayloads = <EngineCommandType, List<Uint8List>>{};
    setLifecycleHandler((call) async {
      switch (call.method) {
        case 'init':
          return 3;
        case 'createProject':
          return <String, Object>{
            'statusCode': 0,
            'projectSnapshot': _projectSnapshotMap(),
          };
        case 'engineCommand':
          final args = Map<dynamic, dynamic>.from(call.arguments! as Map);
          final type = _engineCommandTypeFromValue(args['type'] as int);
          commandPayloads
              .putIfAbsent(type, () => <Uint8List>[])
              .add(args['payload'] as Uint8List);
          return <String, Object>{'statusCode': 0};
        default:
          return null;
      }
    });

    final container = ProviderContainer.test();
    addTearDown(container.dispose);
    final service = container.read(engineServiceProvider.notifier);

    await service.init(640, 480);
    await service.createProject(const EngineCompositionSettings.defaults());
    await service.togglePropertyAnimation(
      compositionId: 1,
      layerId: 21,
      domain: EngineAnimatedPropertyDomain.layerMask,
      slotIndex: 2,
      componentIndex: 1,
    );
    await service.setPropertyKeyframe(
      compositionId: 1,
      layerId: 21,
      domain: EngineAnimatedPropertyDomain.layerMask,
      slotIndex: 2,
      componentIndex: 0,
      frameIndex: 6,
      value: 0.5,
    );

    expect(
      _readTogglePropertyAnimationCommand(
        commandPayloads[EngineCommandType.togglePropertyAnimation]!.single,
      ),
      (1, 21, EngineAnimatedPropertyDomain.layerMask.value, 2, 1),
    );
    expect(
      _readSetPropertyKeyframeCommand(
        commandPayloads[EngineCommandType.setPropertyKeyframe]!.single,
      ),
      (1, 21, EngineAnimatedPropertyDomain.layerMask.value, 2, 0, 6000000, 0.5),
    );
  });

  test(
    'createAudioLayer uses imported audio stream index for dual-capability media',
    () async {
      Map<Object?, Object?>? payload;
      setLifecycleHandler((call) async {
        switch (call.method) {
          case 'init':
            return 3;
          case 'createProject':
            return <String, Object>{
              'statusCode': 0,
              'projectSnapshot': _projectSnapshotMap(),
            };
          case 'createAudioLayer':
            payload = Map<Object?, Object?>.from(call.arguments! as Map);
            return <String, Object>{'statusCode': 0, 'layerId': 44};
          default:
            return null;
        }
      });

      final container = ProviderContainer.test();
      addTearDown(container.dispose);
      final service = container.read(engineServiceProvider.notifier);

      await service.init(640, 480);
      await service.createProject(const EngineCompositionSettings.defaults());

      final imported = EngineImportedMediaSource(
        sourceId: 77,
        sourceType: EngineMediaSourceType.video,
        timingMode: EngineMediaTimingMode.preserveSourceTiming,
        alphaMode: EngineMediaAlphaMode.straight,
        hasVideo: true,
        hasAudio: true,
        canCreateMediaLayer: true,
        canCreateAudioLayer: true,
        audioStreamIndex: 1,
        audioSampleRate: 48000,
        audioChannelCount: 2,
        streamIndex: 0,
        width: 1920,
        height: 1080,
        sourceFpsNumerator: 24,
        sourceFpsDenominator: 1,
        interpretFpsNumerator: 0,
        interpretFpsDenominator: 1,
        durationFrames: 120,
        defaultLayerDurationFrames: 120,
        sourceInFrame: 0,
        sourceOutFrameExclusive: 120,
        sourceInSeconds: 0,
        sourceOutSeconds: 5,
        audioDurationSeconds: 5,
        playbackRate: 1,
        sourceRevision: 1,
        primaryUri: 'file:///D:/media/clip.mp4',
        displayName: 'clip.mp4',
        sequencePattern: '',
        sequenceEntries: const <String>[],
      );

      final layerId = await service.createAudioLayer(
        compositionId: 1,
        importedMedia: imported,
        startFrame: 12,
        layerDurationFrames: 48,
        labelSlot: 7,
        sourceStartSample: 960,
        sourceLengthSamples: 1920,
        gain: 0.8,
        pan: -0.4,
        muted: true,
        solo: false,
        name: ' Voice ',
      );

      expect(layerId, 44);
      expect(payload?['compositionId'], 1);
      expect(payload?['labelSlot'], 7);
      expect(payload?['sourceId'], 77);
      expect(payload?['streamIndex'], 1);
      expect(payload?['startFrame'], 12);
      expect(payload?['layerDurationFrames'], 48);
      expect(payload?['sourceStartSample'], 960);
      expect(payload?['sourceLengthSamples'], 1920);
      expect(payload?['gain'], 0.8);
      expect(payload?['pan'], -0.4);
      expect(payload?['muted'], isTrue);
      expect(payload?['solo'], isFalse);
      expect(payload?['name'], 'Voice');
    },
  );

  test(
    'media and audio layer creation send zero for implicit duration',
    () async {
      final payloads = <String, Map<Object?, Object?>>{};
      setLifecycleHandler((call) async {
        switch (call.method) {
          case 'init':
            return 3;
          case 'createProject':
            return <String, Object>{
              'statusCode': 0,
              'projectSnapshot': _projectSnapshotMap(),
            };
          case 'createMediaLayer':
            payloads[call.method] = Map<Object?, Object?>.from(
              call.arguments! as Map,
            );
            return <String, Object>{'statusCode': 0, 'layerId': 43};
          case 'createAudioLayer':
            payloads[call.method] = Map<Object?, Object?>.from(
              call.arguments! as Map,
            );
            return <String, Object>{'statusCode': 0, 'layerId': 44};
          default:
            return null;
        }
      });

      final container = ProviderContainer.test();
      addTearDown(container.dispose);
      final service = container.read(engineServiceProvider.notifier);

      await service.init(640, 480);
      await service.createProject(const EngineCompositionSettings.defaults());

      final imported = EngineImportedMediaSource(
        sourceId: 77,
        sourceType: EngineMediaSourceType.video,
        timingMode: EngineMediaTimingMode.preserveSourceTiming,
        alphaMode: EngineMediaAlphaMode.straight,
        hasVideo: true,
        hasAudio: true,
        canCreateMediaLayer: true,
        canCreateAudioLayer: true,
        audioStreamIndex: 1,
        audioSampleRate: 48000,
        audioChannelCount: 2,
        streamIndex: 0,
        width: 1920,
        height: 1080,
        sourceFpsNumerator: 30000,
        sourceFpsDenominator: 1001,
        interpretFpsNumerator: 0,
        interpretFpsDenominator: 0,
        durationFrames: 8347,
        defaultLayerDurationFrames: 6685,
        sourceInFrame: 0,
        sourceOutFrameExclusive: 8347,
        sourceInSeconds: 0,
        sourceOutSeconds: 278.511567,
        audioDurationSeconds: 278.511567,
        playbackRate: 1,
        sourceRevision: 1,
        primaryUri: 'file:///D:/media/clip.mp4',
        displayName: 'clip.mp4',
        sequencePattern: '',
        sequenceEntries: const <String>[],
      );

      await service.createMediaLayer(
        compositionId: 1,
        importedMedia: imported,
        startFrame: 0,
      );
      await service.createAudioLayer(
        compositionId: 1,
        importedMedia: imported,
        startFrame: 0,
      );

      expect(payloads['createMediaLayer']?['layerDurationFrames'], 0);
      expect(payloads['createAudioLayer']?['layerDurationFrames'], 0);
    },
  );

  test('setAudioLayerProperties sends typed lifecycle payload', () async {
    Map<Object?, Object?>? payload;
    setLifecycleHandler((call) async {
      switch (call.method) {
        case 'init':
          return 3;
        case 'createProject':
          return <String, Object>{
            'statusCode': 0,
            'projectSnapshot': _projectSnapshotMap(),
          };
        case 'setAudioLayerProperties':
          payload = Map<Object?, Object?>.from(call.arguments! as Map);
          return 0;
        default:
          return null;
      }
    });

    final container = ProviderContainer.test();
    addTearDown(container.dispose);
    final service = container.read(engineServiceProvider.notifier);

    await service.init(640, 480);
    await service.createProject(const EngineCompositionSettings.defaults());
    await service.setAudioLayerProperties(
      compositionId: 1,
      layerId: 12,
      gain: 1.2,
      pan: -0.3,
      muted: true,
      solo: false,
    );

    expect(payload?['compositionId'], 1);
    expect(payload?['layerId'], 12);
    expect(payload?['gain'], 1.2);
    expect(payload?['pan'], -0.3);
    expect(payload?['muted'], isTrue);
    expect(payload?['solo'], isFalse);
  });

  test('undo snapshot commands use opaque engine payloads', () async {
    final commandPayloads = <EngineCommandType, List<Uint8List>>{};
    final snapshot = Uint8List.fromList(<int>[1, 2, 3, 4]);
    final frameSnapshotPair = Uint8List.fromList(<int>[9, 8, 7, 6]);
    final brushSnapshot = Uint8List.fromList(List<int>.generate(24, (i) => i));
    setLifecycleHandler((call) async {
      switch (call.method) {
        case 'engineCommand':
          final args = Map<dynamic, dynamic>.from(call.arguments! as Map);
          final type = _engineCommandTypeFromValue(args['type'] as int);
          commandPayloads
              .putIfAbsent(type, () => <Uint8List>[])
              .add(args['payload'] as Uint8List);
          final responsePayload = switch (type) {
            EngineCommandType.deleteLayerForUndo ||
            EngineCommandType.deleteCompositionForUndo => snapshot,
            EngineCommandType.createBlankFrameForUndo ||
            EngineCommandType.duplicateDrawingForUndo ||
            EngineCommandType.insertHoldFrameForUndo ||
            EngineCommandType.clearExposureForUndo ||
            EngineCommandType.setRasterExposureFrameRangeForUndo ||
            EngineCommandType.batchEditRasterExposuresForUndo =>
              frameSnapshotPair,
            EngineCommandType.consumeBrushStrokeUndo => brushSnapshot,
            _ => Uint8List(0),
          };
          return <String, Object>{
            'statusCode': 0,
            'payload': responsePayload,
            'payloadSize': responsePayload.length,
          };
        case 'init':
          return 3;
        case 'createProject':
          return <String, Object>{
            'statusCode': 0,
            'projectSnapshot': _projectSnapshotMap(),
          };
        default:
          return <String, Object>{'statusCode': 0};
      }
    });

    final container = ProviderContainer.test();
    addTearDown(container.dispose);
    final service = container.read(engineServiceProvider.notifier);

    await service.init(640, 480);
    await service.createProject(const EngineCompositionSettings.defaults());

    expect(
      await service.deleteLayerForUndo(compositionId: 2, layerId: 4),
      snapshot,
    );
    expect(await service.deleteCompositionForUndo(2), snapshot);
    expect(
      await service.createBlankFrameForUndo(
        compositionId: 2,
        layerId: 4,
        frameIndex: 12,
      ),
      frameSnapshotPair,
    );
    expect(
      await service.duplicateDrawingForUndo(
        compositionId: 2,
        layerId: 4,
        frameIndex: 12,
      ),
      frameSnapshotPair,
    );
    expect(
      await service.insertHoldFrameForUndo(
        compositionId: 2,
        layerId: 4,
        frameIndex: 13,
      ),
      frameSnapshotPair,
    );
    expect(
      await service.clearExposureForUndo(
        compositionId: 2,
        layerId: 4,
        frameIndex: 14,
      ),
      frameSnapshotPair,
    );
    expect(
      await service.setRasterExposureFrameRangeForUndo(
        compositionId: 2,
        layerId: 4,
        originalStartFrame: 8,
        startFrame: 10,
        endFrameExclusive: 16,
      ),
      frameSnapshotPair,
    );
    expect(
      await service.batchEditRasterExposuresForUndo(
        compositionId: 2,
        operation: EngineRasterCelEditOperation.move,
        spans: const <EngineRasterCelEditSpan>[
          EngineRasterCelEditSpan(
            sourceLayerId: 4,
            sourceStartFrame: 8,
            sourceLength: 3,
            drawingId: 17,
            targetLayerId: 5,
            targetStartFrame: 12,
            targetLength: 3,
          ),
        ],
      ),
      frameSnapshotPair,
    );
    await service.restoreLayerFromUndoSnapshot(snapshot);
    await service.restoreCompositionFromUndoSnapshot(snapshot);
    await service.undoFrameCreation(frameSnapshotPair);
    await service.redoFrameCreation(frameSnapshotPair);
    await service.releaseNativeUndoToken(frameSnapshotPair);
    expect(await service.takeCommittedBrushStrokeUndo(), brushSnapshot);
    await service.undoBrushStroke(brushSnapshot);
    await service.redoBrushStroke(brushSnapshot);
    await service.releaseBrushStrokeUndo(brushSnapshot);

    expect(
      _readLayerIdCommand(
        commandPayloads[EngineCommandType.deleteLayerForUndo]!.single,
      ),
      (2, 4),
    );
    expect(
      _readCompositionIdCommand(
        commandPayloads[EngineCommandType.deleteCompositionForUndo]!.single,
      ),
      2,
    );
    expect(
      _readFrameCommand(
        commandPayloads[EngineCommandType.createBlankFrameForUndo]!.single,
      ),
      (2, 4, 12),
    );
    expect(
      _readFrameCommand(
        commandPayloads[EngineCommandType.duplicateDrawingForUndo]!.single,
      ),
      (2, 4, 12),
    );
    expect(
      _readFrameCommand(
        commandPayloads[EngineCommandType.insertHoldFrameForUndo]!.single,
      ),
      (2, 4, 13),
    );
    expect(
      _readFrameCommand(
        commandPayloads[EngineCommandType.clearExposureForUndo]!.single,
      ),
      (2, 4, 14),
    );
    expect(
      _readExposureFrameRangeCommand(
        commandPayloads[EngineCommandType.setRasterExposureFrameRangeForUndo]!
            .single,
      ),
      (2, 4, 8, 10, 16),
    );
    expect(
      _readRasterCelEditCommand(
        commandPayloads[EngineCommandType.batchEditRasterExposuresForUndo]!
            .single,
      ),
      (EngineRasterCelEditOperation.move.value, 2, 1, 4, 8, 3, 17, 5, 12, 3),
    );
    expect(commandPayloads[EngineCommandType.restoreUndoSnapshot], <Uint8List>[
      snapshot,
      snapshot,
    ]);
    expect(
      commandPayloads[EngineCommandType.undoFrameCreation]!.single,
      frameSnapshotPair,
    );
    expect(
      commandPayloads[EngineCommandType.redoFrameCreation]!.single,
      frameSnapshotPair,
    );
    expect(
      commandPayloads[EngineCommandType.releaseNativeUndoToken]!.single,
      frameSnapshotPair,
    );
    expect(
      commandPayloads[EngineCommandType.consumeBrushStrokeUndo]!.single,
      isEmpty,
    );
    expect(
      commandPayloads[EngineCommandType.undoBrushStroke]!.single,
      brushSnapshot,
    );
    expect(
      commandPayloads[EngineCommandType.redoBrushStroke]!.single,
      brushSnapshot,
    );
    expect(
      commandPayloads[EngineCommandType.releaseBrushStrokeUndo]!.single,
      brushSnapshot,
    );
  });

  test(
    'consume brush stroke undo returns null for empty native payload',
    () async {
      setLifecycleHandler((call) async {
        switch (call.method) {
          case 'engineCommand':
            return <String, Object>{
              'statusCode': 0,
              'payload': Uint8List(0),
              'payloadSize': 0,
            };
          case 'init':
            return 3;
          case 'createProject':
            return <String, Object>{
              'statusCode': 0,
              'projectSnapshot': _projectSnapshotMap(),
            };
          default:
            return <String, Object>{'statusCode': 0};
        }
      });

      final container = ProviderContainer.test();
      addTearDown(container.dispose);
      final service = container.read(engineServiceProvider.notifier);

      await service.init(640, 480);
      await service.createProject(const EngineCompositionSettings.defaults());

      expect(await service.takeCommittedBrushStrokeUndo(), isNull);
    },
  );

  test('postPointerAwaited uses synchronous input lane', () async {
    final inputCalls = <MethodCall>[];
    setLifecycleHandler((call) async {
      switch (call.method) {
        case 'init':
          return 3;
        default:
          return <String, Object>{'statusCode': 0};
      }
    });
    messenger.setMockMethodCallHandler(inputChannel, (call) async {
      inputCalls.add(call);
      return null;
    });

    final container = ProviderContainer.test();
    addTearDown(container.dispose);
    final service = container.read(engineServiceProvider.notifier);

    await service.init(640, 480);
    await service.postPointerAwaited(
      const EnginePointerEvent(
        type: EnginePointerEventType.up,
        kind: EnginePointerKind.stylus,
        x: 12,
        y: 34,
      ),
    );

    expect(inputCalls, hasLength(1));
    expect(inputCalls.single.method, 'pointerBatchSync');
    expect(inputCalls.single.arguments, isA<Uint8List>());
    expect((inputCalls.single.arguments as Uint8List).length, greaterThan(0));
  });

  test('setActiveFrame rejects nonzero engine status', () async {
    setLifecycleHandler((call) async {
      switch (call.method) {
        case 'init':
          return 3;
        case 'createProject':
          return <String, Object>{
            'statusCode': 0,
            'projectSnapshot': _projectSnapshotMap(),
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
    await service.createProject(const EngineCompositionSettings.defaults());

    await expectLater(
      service.setActiveFrame(compositionId: 1, frameIndex: 12),
      throwsA(isA<PlatformException>()),
    );
  });

  test('setPreviewPlaybackActive sends native playback state', () async {
    final calls = <MethodCall>[];
    setLifecycleHandler((call) async {
      calls.add(call);
      switch (call.method) {
        case 'init':
          return 3;
        case 'createProject':
          return <String, Object>{
            'statusCode': 0,
            'projectSnapshot': _projectSnapshotMap(),
          };
        case 'setPreviewPlaybackActive':
          return 0;
        default:
          return null;
      }
    });

    final container = ProviderContainer.test();
    addTearDown(container.dispose);
    final service = container.read(engineServiceProvider.notifier);

    await service.init(640, 480);
    await service.createProject(const EngineCompositionSettings.defaults());

    await service.setPreviewPlaybackActive(compositionId: 1, playing: true);

    final playbackCall = calls.lastWhere(
      (call) => call.method == 'setPreviewPlaybackActive',
    );
    expect(playbackCall.arguments, <String, Object>{
      'compositionId': 1,
      'playing': true,
    });
  });

  test('requestPreviewFrame sends latest preview payload', () async {
    final calls = <MethodCall>[];
    setLifecycleHandler((call) async {
      calls.add(call);
      switch (call.method) {
        case 'init':
          return 3;
        case 'createProject':
          return <String, Object>{
            'statusCode': 0,
            'projectSnapshot': _projectSnapshotMap(),
          };
        case 'requestPreviewFrame':
          return 0;
        default:
          return null;
      }
    });

    final container = ProviderContainer.test();
    addTearDown(container.dispose);
    final service = container.read(engineServiceProvider.notifier);

    await service.init(640, 480);
    await service.createProject(const EngineCompositionSettings.defaults());
    await service.requestPreviewFrame(
      compositionId: 1,
      frameIndex: 12,
      generation: 44,
    );

    final previewCall = calls.lastWhere(
      (call) => call.method == 'requestPreviewFrame',
    );
    expect(previewCall.arguments, <String, Object>{
      'compositionId': 1,
      'frameIndex': 12,
      'generation': 44,
    });
  });

  test('setPreviewFrameDropPolicy sends native policy after init', () async {
    final calls = <MethodCall>[];
    setLifecycleHandler((call) async {
      calls.add(call);
      switch (call.method) {
        case 'init':
          return 3;
        case 'setPreviewFrameDropPolicy':
          return 0;
        default:
          return null;
      }
    });

    final container = ProviderContainer.test();
    addTearDown(container.dispose);
    final service = container.read(engineServiceProvider.notifier);

    await service.setPreviewFrameDropPolicy(allowFrameDrop: false);
    await service.init(640, 480);
    await service.setPreviewFrameDropPolicy(allowFrameDrop: false);

    expect(
      calls.where((call) => call.method == 'setPreviewFrameDropPolicy'),
      hasLength(1),
    );
    expect(calls.last.arguments, <String, Object>{'allowFrameDrop': false});
  });

  test('audio playback methods send typed lifecycle payloads', () async {
    final calls = <MethodCall>[];
    setLifecycleHandler((call) async {
      calls.add(call);
      switch (call.method) {
        case 'init':
          return 3;
        case 'initializeAudioPlayback':
        case 'playAudioFrom':
        case 'pauseAudio':
        case 'stopAudio':
        case 'seekAudio':
        case 'shutdownAudioPlayback':
          return 0;
        default:
          return null;
      }
    });

    final container = ProviderContainer.test();
    addTearDown(container.dispose);
    final service = container.read(engineServiceProvider.notifier);

    await service.init(640, 480);
    await service.initializeAudioPlayback();
    await service.playAudioFrom(timelineSeconds: 1.25);
    await service.pauseAudio();
    await service.stopAudio();
    await service.seekAudio(timelineSeconds: 2.5);
    await service.shutdownAudioPlayback();

    expect(
      calls.map((call) => call.method),
      containsAll(<String>[
        'initializeAudioPlayback',
        'playAudioFrom',
        'pauseAudio',
        'stopAudio',
        'seekAudio',
        'shutdownAudioPlayback',
      ]),
    );
    expect(
      calls.lastWhere((call) => call.method == 'playAudioFrom').arguments,
      <String, Object>{'timelineSeconds': 1.25},
    );
    expect(
      calls.lastWhere((call) => call.method == 'seekAudio').arguments,
      <String, Object>{'timelineSeconds': 2.5},
    );
  });

  test('getAudioPlaybackStatus parses typed native response', () async {
    setLifecycleHandler((call) async {
      switch (call.method) {
        case 'init':
          return 3;
        case 'getAudioPlaybackStatus':
          return <String, Object?>{
            'statusCode': 0,
            'deviceReady': true,
            'state': 1,
            'timelineSampleCursor': 108000,
            'timelineSeconds': 2.25,
            'underrunCount': 4,
          };
        default:
          return null;
      }
    });

    final container = ProviderContainer.test();
    addTearDown(container.dispose);
    final service = container.read(engineServiceProvider.notifier);

    await service.init(640, 480);
    final status = await service.getAudioPlaybackStatus();

    expect(status.deviceReady, isTrue);
    expect(status.state, EngineAudioPlaybackState.playing);
    expect(status.timelineSampleCursor, 108000);
    expect(status.timelineSeconds, 2.25);
    expect(status.underrunCount, 4);
  });

  test('engineCommand mutations surface native error messages', () async {
    setLifecycleHandler((call) async {
      switch (call.method) {
        case 'init':
          return 3;
        case 'createProject':
          return <String, Object>{
            'statusCode': 0,
            'projectSnapshot': _projectSnapshotMap(),
          };
        case 'engineCommand':
          return <String, Object>{
            'statusCode': 3,
            'payload': Uint8List(0),
            'payloadSize': 0,
            'errorMessage': 'renderer rejected label slot',
          };
        default:
          return null;
      }
    });

    final container = ProviderContainer.test();
    addTearDown(container.dispose);
    final service = container.read(engineServiceProvider.notifier);

    await service.init(640, 480);
    await service.createProject(const EngineCompositionSettings.defaults());

    await expectLater(
      service.setLayerLabelSlot(compositionId: 1, layerId: 7, labelSlot: 13),
      throwsA(
        isA<PlatformException>()
            .having((error) => error.code, 'code', 'ENGINE_COMMAND_STATUS_3')
            .having(
              (error) => error.message,
              'message',
              'renderer rejected label slot',
            ),
      ),
    );
  });

  test('thumbnail provider releases texture during auto-dispose', () async {
    final releaseCalls = <int>[];
    setLifecycleHandler((call) async {
      switch (call.method) {
        case 'init':
          return 3;
        case 'createProject':
          return <String, Object>{
            'statusCode': 0,
            'projectSnapshot': _projectSnapshotMap(),
          };
        case 'requestRasterPayloadThumbnail':
          return <String, Object>{
            'textureId': 77,
            'width': (call.arguments as Map)['outputSize'] as int,
            'height': (call.arguments as Map)['outputSize'] as int,
          };
        case 'releaseRasterPayloadThumbnail':
          releaseCalls.add((call.arguments as Map)['textureId'] as int);
          return 0;
        default:
          return null;
      }
    });

    final container = ProviderContainer.test();
    addTearDown(container.dispose);
    final service = container.read(engineServiceProvider.notifier);

    await service.init(640, 480);
    await service.createProject(const EngineCompositionSettings.defaults());

    const key = RasterPayloadThumbnailProviderKey(
      payloadId: 10,
      outputSize: 64,
      contentEpoch: 0,
    );
    final subscription = container.listen(
      rasterPayloadThumbnailProvider(key),
      (_, _) {},
    );

    final thumbnail = await container.read(
      rasterPayloadThumbnailProvider(key).future,
    );
    expect(thumbnail.textureId, 77);

    subscription.close();
    await container.pump();

    expect(releaseCalls, [77]);
  });

  test(
    'raster thumbnail content epoch advances only on content publishes',
    () async {
      setPresentationEventsHandler();
      addTearDown(
        () => messenger.setMockMessageHandler(
          presentationEventsChannelName,
          null,
        ),
      );

      final container = ProviderContainer.test();
      addTearDown(container.dispose);

      final values = <int>[];
      final subscription = container.listen(
        rasterThumbnailContentEpochProvider,
        (_, next) {
          next.whenData(values.add);
        },
        fireImmediately: true,
      );
      addTearDown(subscription.close);

      await container.pump();
      expect(values, [0]);

      await pushPresentationEvent(<String, Object?>{
        'compositionId': 1,
        'frameIndex': 12,
        'renderTimeUs': 1200,
        'readbackTimeUs': 300,
        'publishTimeUs': 40,
        'contentRendered': false,
        'reason': 'published',
      });
      await container.pump();
      expect(values, [0]);

      await pushPresentationEvent(<String, Object?>{
        'compositionId': 1,
        'frameIndex': 13,
        'renderTimeUs': 1250,
        'readbackTimeUs': 320,
        'publishTimeUs': 42,
        'contentRendered': true,
        'reason': 'published',
      });
      await container.pump();
      expect(values, [0, 1]);
    },
  );

  test('deleteComposition sends typed payload and updates snapshot', () async {
    Map<dynamic, dynamic>? deletePayload;
    setLifecycleHandler((call) async {
      switch (call.method) {
        case 'init':
          return 3;
        case 'createProject':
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
                  ...const EngineCompositionSettings.defaults()
                      .toMethodChannelPayload(),
                },
                <String, Object>{
                  'id': 2,
                  'name': 'Nested',
                  ...const EngineCompositionSettings.defaults()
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
                  ...const EngineCompositionSettings.defaults()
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
    await service.createProject(const EngineCompositionSettings.defaults());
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
      setLifecycleHandler((call) async {
        switch (call.method) {
          case 'init':
            return 3;
          case 'createProject':
            return <String, Object>{
              'statusCode': 0,
              'projectSnapshot': _projectSnapshotMap(),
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
                    'labelSlot': 15,
                    'visible': true,
                    'locked': false,
                    'fxCount': 0,
                    'sourceCompositionId': 2,
                    'startFrame': 0,
                    'endFrameExclusive': 120,
                    'anchorX': 640.0,
                    'anchorY': 360.0,
                    'positionX': 0.0,
                    'positionY': 0.0,
                    'scaleX': 1.0,
                    'scaleY': 1.0,
                    'rotationDegrees': 0.0,
                    'opacity': 1.0,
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
      await service.createProject(const EngineCompositionSettings.defaults());
      final layers = await service.getCompositionLayers(1);

      expect(layers.compositionId, 1);
      expect(layers.activeLayerId, 7);
      expect(layers.layers.single.kind, EngineLayerKind.composition);
      expect(layers.layers.single.sourceCompositionId, 2);
      expect(layers.layers.single.labelSlot, 15);

      malformed = true;
      await expectLater(
        service.getCompositionLayers(1),
        throwsA(isA<FormatException>()),
      );
    },
  );

  test(
    'getCompositionTimeline rejects malformed animated property counts',
    () async {
      var malformed = false;
      setLifecycleHandler((call) async {
        switch (call.method) {
          case 'init':
            return 3;
          case 'createProject':
            return <String, Object>{
              'statusCode': 0,
              'projectSnapshot': _projectSnapshotMap(),
            };
          case 'getCompositionTimeline':
            return <String, Object>{
              'statusCode': 0,
              'compositionTimeline': <String, Object>{
                'compositionId': 1,
                'activeLayerId': 0,
                'activeFrame': 0,
                'durationFrames': 120,
                'fpsNumerator': 24,
                'fpsDenominator': 1,
                'rasterLayerCount': 0,
                'exposureCount': 0,
                'animatedPropertyGroupCount': malformed ? 1 : 0,
                'animatedPropertyChannelCount': 0,
                'keyframeCount': 0,
                'onionEnabled': false,
                'onionPreviousCount': 0,
                'onionNextCount': 0,
                'onionColorMode': EngineOnionSkinColorMode.monochrome.value,
                'onionOpacityLevelsEnabled': false,
                'onionOpacityStart': 0.0,
                'onionOpacityStep': 0.0,
                'onionPreviousTintRgba': const <double>[0, 0, 0, 0],
                'onionNextTintRgba': const <double>[0, 0, 0, 0],
                'onionSampling': EngineOnionSkinSampling.byTimelineFrame.value,
                'rasterLayers': const <Object>[],
                'animatedPropertyGroups': const <Object>[],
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
      await service.createProject(const EngineCompositionSettings.defaults());

      final timeline = await service.getCompositionTimeline(1);
      expect(timeline.animatedPropertyGroups, isEmpty);

      malformed = true;
      await expectLater(
        service.getCompositionTimeline(1),
        throwsA(isA<FormatException>()),
      );
    },
  );

  test(
    'getLayerMaskStack parses valid stacks and rejects malformed responses',
    () async {
      var malformed = false;
      setLifecycleHandler((call) async {
        switch (call.method) {
          case 'init':
            return 3;
          case 'createProject':
            return <String, Object>{
              'statusCode': 0,
              'projectSnapshot': _projectSnapshotMap(),
            };
          case 'getLayerMaskStack':
            return <String, Object>{
              'statusCode': 0,
              'layerMaskStack': <String, Object>{
                'compositionId': 1,
                'targetLayerId': 21,
                'slotCount': malformed ? 2 : 1,
                'slots': <Object>[
                  <String, Object>{
                    'compositionId': 1,
                    'targetLayerId': 21,
                    'slotId': malformed ? 0 : 41,
                    'order': 0,
                    'sourceLayerId': 10,
                    'enabled': true,
                    'inverted': false,
                    'mode': 3,
                    'opacity': 0.65,
                    'featherRadius': 12.0,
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
      await service.createProject(const EngineCompositionSettings.defaults());

      final stack = await service.getLayerMaskStack(1, 21);
      expect(stack.compositionId, 1);
      expect(stack.targetLayerId, 21);
      expect(stack.slots, hasLength(1));
      final slot = stack.slots.single;
      expect(slot.slotId, 41);
      expect(slot.order, 0);
      expect(slot.sourceLayerId, 10);
      expect(slot.enabled, isTrue);
      expect(slot.inverted, isFalse);
      expect(slot.mode, EngineLayerMaskMode.intersect);
      expect(slot.opacity, closeTo(0.65, 0.0001));
      expect(slot.featherRadius, closeTo(12.0, 0.0001));

      malformed = true;
      await expectLater(
        service.getLayerMaskStack(1, 21),
        throwsA(isA<FormatException>()),
      );
    },
  );

  test(
    'mask mutation methods use typed lifecycle calls and refresh path',
    () async {
      final lifecycleCalls = <String>[];
      var slotId = 0;
      var sourceLayerId = 0;
      var enabled = true;
      var inverted = false;
      var mode = EngineLayerMaskMode.add;
      var opacity = 1.0;
      var featherRadius = 0.0;

      setLifecycleHandler((call) async {
        lifecycleCalls.add(call.method);
        switch (call.method) {
          case 'init':
            return 3;
          case 'createProject':
            return <String, Object>{
              'statusCode': 0,
              'projectSnapshot': _projectSnapshotMap(),
            };
          case 'assignLayerMask':
            final args = Map<dynamic, dynamic>.from(call.arguments! as Map);
            expect(args['compositionId'], 1);
            expect(args['targetLayerId'], 21);
            expect(args['sourceLayerId'], 10);
            expect(args['slotId'], 41);
            slotId = 41;
            sourceLayerId = 10;
            enabled = true;
            inverted = false;
            mode = EngineLayerMaskMode.add;
            opacity = 1.0;
            featherRadius = 0.0;
            return 0;
          case 'setLayerMaskEnabled':
            expect((call.arguments as Map)['slotId'], 41);
            enabled = (call.arguments as Map)['enabled'] as bool;
            return 0;
          case 'setLayerMaskInverted':
            expect((call.arguments as Map)['slotId'], 41);
            inverted = (call.arguments as Map)['inverted'] as bool;
            return 0;
          case 'setLayerMaskMode':
            expect((call.arguments as Map)['slotId'], 41);
            mode = EngineLayerMaskMode.fromValue(
              (call.arguments as Map)['mode'] as int,
            );
            enabled = mode != EngineLayerMaskMode.none;
            return 0;
          case 'setLayerMaskOpacity':
            expect((call.arguments as Map)['slotId'], 41);
            opacity = ((call.arguments as Map)['opacity'] as num).toDouble();
            return 0;
          case 'setLayerMaskFeather':
            expect((call.arguments as Map)['slotId'], 41);
            featherRadius = ((call.arguments as Map)['featherRadius'] as num)
                .toDouble();
            return 0;
          case 'reorderLayerMask':
            final args = Map<dynamic, dynamic>.from(call.arguments! as Map);
            expect(args['slotId'], 41);
            expect(args['beforeSlotId'], 0);
            return 0;
          case 'removeLayerMask':
            expect((call.arguments as Map)['slotId'], 41);
            slotId = 0;
            sourceLayerId = 0;
            return 0;
          case 'getLayerMaskStack':
            return <String, Object>{
              'statusCode': 0,
              'layerMaskStack': <String, Object>{
                'compositionId': 1,
                'targetLayerId': 21,
                'slotCount': slotId == 0 ? 0 : 1,
                'slots': slotId == 0
                    ? <Object>[]
                    : <Object>[
                        <String, Object>{
                          'compositionId': 1,
                          'targetLayerId': 21,
                          'slotId': slotId,
                          'order': 0,
                          'sourceLayerId': sourceLayerId,
                          'enabled': enabled,
                          'inverted': inverted,
                          'mode': mode.value,
                          'opacity': opacity,
                          'featherRadius': featherRadius,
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
      await service.createProject(const EngineCompositionSettings.defaults());

      await service.assignLayerMask(
        compositionId: 1,
        targetLayerId: 21,
        sourceLayerId: 10,
        slotId: 41,
      );
      var stack = await service.getLayerMaskStack(1, 21);
      expect(stack.slots, hasLength(1));
      var slot = stack.slots.single;
      expect(slot.slotId, 41);
      expect(slot.sourceLayerId, 10);
      expect(slot.enabled, isTrue);
      expect(slot.inverted, isFalse);
      expect(slot.mode, EngineLayerMaskMode.add);
      expect(slot.opacity, closeTo(1.0, 0.0001));

      await service.setLayerMaskEnabled(
        compositionId: 1,
        targetLayerId: 21,
        slotId: 41,
        enabled: false,
      );
      await service.setLayerMaskInverted(
        compositionId: 1,
        targetLayerId: 21,
        slotId: 41,
        inverted: true,
      );
      await service.setLayerMaskMode(
        compositionId: 1,
        targetLayerId: 21,
        slotId: 41,
        mode: EngineLayerMaskMode.subtract,
      );
      await service.setLayerMaskOpacity(
        compositionId: 1,
        targetLayerId: 21,
        slotId: 41,
        opacity: 0.35,
      );
      await service.setLayerMaskFeather(
        compositionId: 1,
        targetLayerId: 21,
        slotId: 41,
        featherRadius: 4.0,
      );
      await service.reorderLayerMask(
        compositionId: 1,
        targetLayerId: 21,
        slotId: 41,
        beforeSlotId: 0,
      );
      stack = await service.getLayerMaskStack(1, 21);
      slot = stack.slots.single;
      expect(slot.enabled, isTrue);
      expect(slot.inverted, isTrue);
      expect(slot.mode, EngineLayerMaskMode.subtract);
      expect(slot.opacity, closeTo(0.35, 0.0001));
      expect(slot.featherRadius, closeTo(4.0, 0.0001));

      await service.setLayerMaskMode(
        compositionId: 1,
        targetLayerId: 21,
        slotId: 41,
        mode: EngineLayerMaskMode.none,
      );
      stack = await service.getLayerMaskStack(1, 21);
      slot = stack.slots.single;
      expect(slot.enabled, isFalse);
      expect(slot.mode, EngineLayerMaskMode.none);

      await service.removeLayerMask(
        compositionId: 1,
        targetLayerId: 21,
        slotId: 41,
      );
      stack = await service.getLayerMaskStack(1, 21);
      expect(stack.slots, isEmpty);

      expect(
        lifecycleCalls,
        containsAllInOrder([
          'assignLayerMask',
          'getLayerMaskStack',
          'setLayerMaskEnabled',
          'setLayerMaskInverted',
          'setLayerMaskMode',
          'setLayerMaskOpacity',
          'setLayerMaskFeather',
          'reorderLayerMask',
          'getLayerMaskStack',
          'removeLayerMask',
          'getLayerMaskStack',
        ]),
      );
    },
  );

  test(
    'getLayerEffectStack parses valid stacks and rejects malformed responses',
    () async {
      var malformed = false;
      setLifecycleHandler((call) async {
        switch (call.method) {
          case 'init':
            return 3;
          case 'createProject':
            return <String, Object>{
              'statusCode': 0,
              'projectSnapshot': _projectSnapshotMap(),
            };
          case 'getLayerEffectStack':
            return <String, Object>{
              'statusCode': 0,
              'layerEffectStack': <String, Object>{
                'compositionId': 1,
                'layerId': 12,
                'effectCount': malformed ? 2 : 1,
                'effects': <Object>[
                  <String, Object>{
                    'compositionId': 1,
                    'layerId': 12,
                    'effectIndex': 0,
                    'effectType': EngineEffectType.fastBlur.value,
                    'enabled': true,
                    'param0': 8.0,
                    'param1': 4.0,
                    'param2': 1.0,
                    'param3': 0.75,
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
      await service.createProject(const EngineCompositionSettings.defaults());

      final stack = await service.getLayerEffectStack(1, 12);
      expect(stack.compositionId, 1);
      expect(stack.layerId, 12);
      expect(stack.effects.single.effectType, EngineEffectType.fastBlur.value);
      expect(stack.effects.single.param0, 8.0);
      expect(stack.effects.single.param3, 0.75);

      malformed = true;
      await expectLater(
        service.getLayerEffectStack(1, 12),
        throwsA(isA<FormatException>()),
      );
    },
  );

  test('setLayerLabelSlot sends typed payload', () async {
    Uint8List? labelPayload;
    setLifecycleHandler((call) async {
      switch (call.method) {
        case 'init':
          return 3;
        case 'createProject':
          return <String, Object>{
            'statusCode': 0,
            'projectSnapshot': _projectSnapshotMap(),
          };
        case 'engineCommand':
          final args = Map<dynamic, dynamic>.from(call.arguments! as Map);
          if (args['type'] == EngineCommandType.setLayerLabelSlot.value) {
            labelPayload = args['payload'] as Uint8List;
          }
          return <String, Object>{
            'statusCode': 0,
            'payload': Uint8List(0),
            'payloadSize': 0,
          };
        default:
          return null;
      }
    });

    final container = ProviderContainer.test();
    addTearDown(container.dispose);
    final service = container.read(engineServiceProvider.notifier);

    await service.init(640, 480);
    await service.createProject(const EngineCompositionSettings.defaults());
    await service.setLayerLabelSlot(
      compositionId: 1,
      layerId: 7,
      labelSlot: 13,
    );

    expect(_readLayerLabelSlotCommand(labelPayload!), (1, 7, 13));
  });

  test('setLayerBlendMode sends typed payload', () async {
    Uint8List? blendPayload;
    setLifecycleHandler((call) async {
      switch (call.method) {
        case 'init':
          return 3;
        case 'createProject':
          return <String, Object>{
            'statusCode': 0,
            'projectSnapshot': _projectSnapshotMap(),
          };
        case 'engineCommand':
          final args = Map<dynamic, dynamic>.from(call.arguments! as Map);
          if (args['type'] == EngineCommandType.setLayerBlendMode.value) {
            blendPayload = args['payload'] as Uint8List;
          }
          return <String, Object>{
            'statusCode': 0,
            'payload': Uint8List(0),
            'payloadSize': 0,
          };
        default:
          return null;
      }
    });

    final container = ProviderContainer.test();
    addTearDown(container.dispose);
    final service = container.read(engineServiceProvider.notifier);

    await service.init(640, 480);
    await service.createProject(const EngineCompositionSettings.defaults());
    await service.setLayerBlendMode(
      compositionId: 1,
      layerId: 7,
      blendMode: EngineLayerBlendMode.softLight,
    );

    expect(_readLayerBlendModeCommand(blendPayload!), (
      1,
      7,
      EngineLayerBlendMode.softLight,
    ));
  });

  test('createComposition rejects invalid native response', () async {
    setLifecycleHandler((call) async {
      switch (call.method) {
        case 'init':
          return 3;
        case 'createProject':
          return <String, Object>{
            'statusCode': 0,
            'projectSnapshot': _projectSnapshotMap(),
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
    await service.createProject(const EngineCompositionSettings.defaults());
    await expectLater(
      service.createComposition(
        const EngineCompositionSettings(
          width: 320,
          height: 180,
          fpsNumerator: 24,
          fpsDenominator: 1,
          durationFrames: 120,
          backgroundR: 0,
          backgroundG: 0,
          backgroundB: 0,
          backgroundA: 0,
        ),
      ),
      throwsA(isA<PlatformException>()),
    );
  });
}

Map<String, Object> _projectSnapshotMap([
  EngineCompositionSettings settings =
      const EngineCompositionSettings.defaults(),
]) {
  return <String, Object>{
    'defaultCompositionId': 1,
    'activeCompositionId': 1,
    'compositionCount': 1,
    'compositions': <Object>[
      <String, Object>{
        'id': 1,
        'name': 'Composition 1',
        ...settings.toMethodChannelPayload(),
      },
    ],
  };
}

EngineCommandType _engineCommandTypeFromValue(int value) {
  return EngineCommandType.values.singleWhere((type) => type.value == value);
}

void _expectPayloadVersion(BinaryReader reader) {
  expect(reader.readU32(), 1);
}

(int compositionId, int layerId, int frameIndex) _readFrameCommand(
  Uint8List payload,
) {
  final reader = BinaryReader(payload);
  _expectPayloadVersion(reader);
  final result = (reader.readU32(), reader.readU32(), reader.readI64());
  expect(reader.isAtEnd, isTrue);
  return result;
}

(int compositionId, int layerId, int frameIndex, int payloadId)
_readFrameReferenceCommand(Uint8List payload) {
  final reader = BinaryReader(payload);
  _expectPayloadVersion(reader);
  final result = (
    reader.readU32(),
    reader.readU32(),
    reader.readI64(),
    reader.readU64().toInt(),
  );
  expect(reader.isAtEnd, isTrue);
  return result;
}

int _readRasterPayloadCommand(Uint8List payload) {
  final reader = BinaryReader(payload);
  _expectPayloadVersion(reader);
  final result = reader.readU64().toInt();
  expect(reader.isAtEnd, isTrue);
  return result;
}

_OnionSkinCommand _readOnionSkinCommand(Uint8List payload) {
  final reader = BinaryReader(payload);
  _expectPayloadVersion(reader);
  final result = _OnionSkinCommand(
    compositionId: reader.readU32(),
    enabled: reader.readU32() != 0,
    previousCount: reader.readU32(),
    nextCount: reader.readU32(),
    colorMode: reader.readU32(),
    opacityLevelsEnabled: reader.readU32() != 0,
    opacityStart: reader.readF32(),
    opacityStep: reader.readF32(),
    previousTintRgba: List<double>.generate(4, (_) => reader.readF32()),
    nextTintRgba: List<double>.generate(4, (_) => reader.readF32()),
    sampling: reader.readU32(),
  );
  expect(reader.isAtEnd, isTrue);
  return result;
}

(
  int compositionId,
  int layerId,
  int creationMode,
  int fixedExposureLength,
  int preBehavior,
  int postBehavior,
)
_readPaintExposureOptionsCommand(Uint8List payload) {
  final reader = BinaryReader(payload);
  _expectPayloadVersion(reader);
  final result = (
    reader.readU32(),
    reader.readU32(),
    reader.readU32(),
    reader.readU32(),
    reader.readU32(),
    reader.readU32(),
  );
  expect(reader.isAtEnd, isTrue);
  return result;
}

(
  int compositionId,
  int layerId,
  int originalStartFrame,
  int startFrame,
  int endFrameExclusive,
)
_readExposureFrameRangeCommand(Uint8List payload) {
  final reader = BinaryReader(payload);
  _expectPayloadVersion(reader);
  final result = (
    reader.readU32(),
    reader.readU32(),
    reader.readI64(),
    reader.readI64(),
    reader.readI64(),
  );
  expect(reader.isAtEnd, isTrue);
  return result;
}

(
  int operation,
  int compositionId,
  int spanCount,
  int sourceLayerId,
  int sourceStartFrame,
  int sourceLength,
  int drawingId,
  int targetLayerId,
  int targetStartFrame,
  int targetLength,
)
_readRasterCelEditCommand(Uint8List payload) {
  final reader = BinaryReader(payload);
  _expectPayloadVersion(reader);
  final operation = reader.readU32();
  final compositionId = reader.readU32();
  final spanCount = reader.readU32();
  final result = (
    operation,
    compositionId,
    spanCount,
    reader.readU32(),
    reader.readI64(),
    reader.readI64(),
    reader.readU64().toInt(),
    reader.readU32(),
    reader.readI64(),
    reader.readI64(),
  );
  for (var index = 1; index < 64; index += 1) {
    reader
      ..readU32()
      ..readI64()
      ..readI64()
      ..readU64()
      ..readU32()
      ..readI64()
      ..readI64();
  }
  expect(reader.isAtEnd, isTrue);
  return result;
}

(int compositionId, int layerId, String name) _readLayerNameCommand(
  Uint8List payload,
) {
  final reader = BinaryReader(payload);
  _expectPayloadVersion(reader);
  final result = (reader.readU32(), reader.readU32(), reader.readStringUtf8());
  expect(reader.isAtEnd, isTrue);
  return result;
}

(int compositionId, int layerId, int labelSlot) _readLayerLabelSlotCommand(
  Uint8List payload,
) {
  final reader = BinaryReader(payload);
  _expectPayloadVersion(reader);
  final result = (reader.readU32(), reader.readU32(), reader.readU32());
  expect(reader.isAtEnd, isTrue);
  return result;
}

(int compositionId, int layerId, bool visible) _readLayerVisibleCommand(
  Uint8List payload,
) {
  final reader = BinaryReader(payload);
  _expectPayloadVersion(reader);
  final result = (reader.readU32(), reader.readU32(), reader.readU32() != 0);
  expect(reader.isAtEnd, isTrue);
  return result;
}

(int compositionId, int layerId, EngineLayerBlendMode blendMode)
_readLayerBlendModeCommand(Uint8List payload) {
  final reader = BinaryReader(payload);
  _expectPayloadVersion(reader);
  final result = (
    reader.readU32(),
    reader.readU32(),
    EngineLayerBlendMode.fromValue(reader.readU32()),
  );
  expect(reader.isAtEnd, isTrue);
  return result;
}

(int compositionId, int layerId, int startFrame, int endFrameExclusive)
_readLayerFrameRangeCommand(Uint8List payload) {
  final reader = BinaryReader(payload);
  _expectPayloadVersion(reader);
  final result = (
    reader.readU32(),
    reader.readU32(),
    reader.readI64(),
    reader.readI64(),
  );
  expect(reader.isAtEnd, isTrue);
  return result;
}

(
  int compositionId,
  int layerId,
  double positionX,
  double positionY,
  double scaleX,
  double scaleY,
  double rotationDegrees,
  double anchorX,
  double anchorY,
  double opacity,
)
_readLayerPropertiesCommand(Uint8List payload) {
  final reader = BinaryReader(payload);
  _expectPayloadVersion(reader);
  final result = (
    reader.readU32(),
    reader.readU32(),
    reader.readF32(),
    reader.readF32(),
    reader.readF32(),
    reader.readF32(),
    reader.readF32(),
    reader.readF32(),
    reader.readF32(),
    reader.readF32(),
  );
  expect(reader.isAtEnd, isTrue);
  return result;
}

(int compositionId, int layerId) _readLayerIdCommand(Uint8List payload) {
  final reader = BinaryReader(payload);
  _expectPayloadVersion(reader);
  final result = (reader.readU32(), reader.readU32());
  expect(reader.isAtEnd, isTrue);
  return result;
}

int _readCompositionIdCommand(Uint8List payload) {
  final reader = BinaryReader(payload);
  _expectPayloadVersion(reader);
  final result = reader.readU32();
  expect(reader.isAtEnd, isTrue);
  return result;
}

(
  int compositionId,
  int layerId,
  int domain,
  int slotIndex,
  int componentIndex,
  int timeUnit,
  double value,
)
_readSetPropertyKeyframeCommand(Uint8List payload) {
  final reader = BinaryReader(payload);
  _expectPayloadVersion(reader);
  final result = (
    reader.readU32(),
    reader.readU32(),
    reader.readU32(),
    reader.readU32(),
    reader.readU32(),
    reader.readI64(),
    reader.readF32(),
  );
  expect(reader.isAtEnd, isTrue);
  return result;
}

(int compositionId, int layerId, int domain, int slotIndex, int componentIndex)
_readTogglePropertyAnimationCommand(Uint8List payload) {
  final reader = BinaryReader(payload);
  _expectPayloadVersion(reader);
  final result = (
    reader.readU32(),
    reader.readU32(),
    reader.readU32(),
    reader.readU32(),
    reader.readU32(),
  );
  expect(reader.isAtEnd, isTrue);
  return result;
}

(
  int compositionId,
  int layerId,
  int domain,
  int slotIndex,
  int componentIndex,
  List<int> timeUnits,
)
_readDeletePropertyKeyframesCommand(Uint8List payload) {
  final reader = BinaryReader(payload);
  _expectPayloadVersion(reader);
  final compositionId = reader.readU32();
  final layerId = reader.readU32();
  final domain = reader.readU32();
  final slotIndex = reader.readU32();
  final componentIndex = reader.readU32();
  final timeUnits = reader.readList<int>(reader.readI64);
  expect(reader.isAtEnd, isTrue);
  return (compositionId, layerId, domain, slotIndex, componentIndex, timeUnits);
}

(int compositionId, int layerId, int beforeLayerId) _readLayerMoveCommand(
  Uint8List payload,
) {
  final reader = BinaryReader(payload);
  _expectPayloadVersion(reader);
  final result = (reader.readU32(), reader.readU32(), reader.readU32());
  expect(reader.isAtEnd, isTrue);
  return result;
}

class _OnionSkinCommand {
  const _OnionSkinCommand({
    required this.compositionId,
    required this.enabled,
    required this.previousCount,
    required this.nextCount,
    required this.colorMode,
    required this.opacityLevelsEnabled,
    required this.opacityStart,
    required this.opacityStep,
    required this.previousTintRgba,
    required this.nextTintRgba,
    required this.sampling,
  });

  final int compositionId;
  final bool enabled;
  final int previousCount;
  final int nextCount;
  final int colorMode;
  final bool opacityLevelsEnabled;
  final double opacityStart;
  final double opacityStep;
  final List<double> previousTintRgba;
  final List<double> nextTintRgba;
  final int sampling;
}
