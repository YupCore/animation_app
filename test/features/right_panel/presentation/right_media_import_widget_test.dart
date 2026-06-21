import 'package:animation_app/features/right_panel/application/media_panel_controller.dart';
import 'package:animation_app/features/right_panel/presentation/right_media_panel.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/presentation/track_names_panel.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/theme/editor_component_themes.dart';
import 'package:flutter/gestures.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' as shadcn;

import '../../../test_helpers/app_harness.dart';
import '../../../test_helpers/rebuild_log.dart';

class _StubMediaFilePicker implements MediaFilePickerClient {
  _StubMediaFilePicker({
    this.filePath,
    this.folderPath,
    this.filePaths = const <String>[],
    List<MediaFilePickerCall> calls = const [],
  }) : _calls = List<MediaFilePickerCall>.from(calls);

  final String? filePath;
  final String? folderPath;
  final List<String> filePaths;
  final List<MediaFilePickerCall> _calls;

  List<MediaFilePickerCall> get calls => List.unmodifiable(_calls);

  @override
  Future<String?> pickMediaFile() async {
    _calls.add(const MediaFilePickerCall.file());
    return filePath;
  }

  @override
  Future<String?> pickMediaFolder() async {
    _calls.add(const MediaFilePickerCall.folder());
    return folderPath;
  }

  @override
  Future<List<String>> pickMediaFiles() async {
    _calls.add(const MediaFilePickerCall.files());
    return List<String>.unmodifiable(filePaths);
  }
}

class MediaFilePickerCall {
  const MediaFilePickerCall.file() : kind = MediaFilePickerCallKind.file;
  const MediaFilePickerCall.folder() : kind = MediaFilePickerCallKind.folder;
  const MediaFilePickerCall.files() : kind = MediaFilePickerCallKind.files;

  final MediaFilePickerCallKind kind;
}

enum MediaFilePickerCallKind { file, folder, files }

void main() {
  testWidgets('media header no longer exposes import file and folder actions', (
    WidgetTester tester,
  ) async {
    await _pumpMediaPanel(
      tester,
      snapshot: defaultHarnessProjectSnapshot(),
      picker: _StubMediaFilePicker(),
    );

    expect(
      find.byKey(const ValueKey('media-import-button-File')),
      findsNothing,
    );
    expect(
      find.byKey(const ValueKey('media-import-button-Folder')),
      findsNothing,
    );
  });

  testWidgets('file import action posts explicit path', (
    WidgetTester tester,
  ) async {
    final importCalls = <EngineImportMediaFileCall>[];
    final picker = _StubMediaFilePicker(filePath: 'D:/media/still.png');
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          projectSnapshot: defaultHarnessProjectSnapshot(),
          importMediaFileCalls: importCalls,
        ),
        mediaFilePickerClientProvider.overrideWithValue(picker),
      ],
    );
    addTearDown(container.dispose);
    await _pumpMediaPanelWithContainer(tester, container);

    await _importFileThroughController(tester, container);

    expect(picker.calls, hasLength(1));
    expect(picker.calls.single.kind, MediaFilePickerCallKind.file);
    expect(importCalls, hasLength(1));
    expect(importCalls.single.path, 'D:/media/still.png');
    expect(importCalls.single.compositionId, 0);
  });

  testWidgets('folder import action posts explicit folder path', (
    WidgetTester tester,
  ) async {
    final importCalls = <EngineImportMediaFolderCall>[];
    final picker = _StubMediaFilePicker(folderPath: 'D:/media/shot');
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          projectSnapshot: defaultHarnessProjectSnapshot(),
          importMediaFolderCalls: importCalls,
        ),
        mediaFilePickerClientProvider.overrideWithValue(picker),
      ],
    );
    addTearDown(container.dispose);
    await _pumpMediaPanelWithContainer(tester, container);

    await _importFolderThroughController(tester, container);

    expect(picker.calls, hasLength(1));
    expect(picker.calls.single.kind, MediaFilePickerCallKind.folder);
    expect(importCalls, hasLength(1));
    expect(importCalls.single.folderPath, 'D:/media/shot');
  });

  testWidgets('audio file import skips image placement chooser', (
    WidgetTester tester,
  ) async {
    final importCalls = <EngineImportMediaFileCall>[];
    var choosePlacementCalls = 0;
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          projectSnapshot: defaultHarnessProjectSnapshot(),
          importMediaFileCalls: importCalls,
        ),
      ],
    );
    addTearDown(container.dispose);

    await container
        .read(mediaImportControllerProvider.notifier)
        .importMediaFileWithProbe(
          explicitPath: 'D:/media/song.ogg',
          choosePlacement: (_) async {
            choosePlacementCalls += 1;
            return MediaImportPlacement.mediaLayer;
          },
        );

    expect(choosePlacementCalls, 0);
    expect(importCalls, hasLength(1));
    expect(importCalls.single.path, 'D:/media/song.ogg');
  });

  testWidgets('imported media tiles render after file import with kind label', (
    WidgetTester tester,
  ) async {
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          projectSnapshot: defaultHarnessProjectSnapshot(),
          importMediaFileCalls: <EngineImportMediaFileCall>[],
        ),
        mediaFilePickerClientProvider.overrideWithValue(
          _StubMediaFilePicker(filePath: 'D:/media/still.png'),
        ),
      ],
    );
    addTearDown(container.dispose);
    await _pumpMediaPanelWithContainer(tester, container);

    await _importFileThroughController(tester, container);

    await _doubleTap(
      tester,
      find.byKey(const ValueKey('media-folder-imported')),
    );

    expect(find.text('still.png'), findsOneWidget);
    expect(find.text('Image'), findsOneWidget);
  });

  testWidgets('imported media context menu removes source from project', (
    WidgetTester tester,
  ) async {
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          projectSnapshot: defaultHarnessProjectSnapshot(),
          importMediaFileCalls: <EngineImportMediaFileCall>[],
        ),
        mediaFilePickerClientProvider.overrideWithValue(
          _StubMediaFilePicker(filePath: 'D:/media/still.png'),
        ),
      ],
    );
    addTearDown(container.dispose);
    await _pumpMediaPanelWithContainer(tester, container);

    await _importFileThroughController(tester, container);
    await _doubleTap(
      tester,
      find.byKey(const ValueKey('media-folder-imported')),
    );

    final tile = find.byKey(const ValueKey('media-import-tile-1'));
    expect(tile, findsOneWidget);

    await tester.tap(tile, buttons: kSecondaryMouseButton, warnIfMissed: false);
    await tester.pumpAndSettle();
    await tester.tap(find.text('Remove From Project...'));
    await tester.pumpAndSettle();
    await tester.tap(find.text('Remove'));
    await tester.pumpAndSettle();

    expect(tile, findsNothing);
    expect(
      container.read(engineServiceProvider).projectSnapshot?.importedMedia,
      isEmpty,
    );
  });

  testWidgets(
    'import error surfaces as a dismissable error indicator in the breadcrumb',
    (WidgetTester tester) async {
      final container = ProviderContainer.test(
        overrides: [
          readyEngineServiceOverride(
            initialized: true,
            projectSnapshot: defaultHarnessProjectSnapshot(),
            importMediaFileCalls: <EngineImportMediaFileCall>[],
          ),
          mediaFilePickerClientProvider.overrideWithValue(
            _StubMediaFilePicker(filePath: 'D:/media/unknown.unsupported'),
          ),
        ],
      );
      addTearDown(container.dispose);
      await _pumpMediaPanelWithContainer(tester, container);

      await _importFileThroughController(tester, container);

      expect(
        find.byKey(const ValueKey('media-import-error-dismiss')),
        findsOneWidget,
      );

      await tester.tap(
        find.byKey(const ValueKey('media-import-error-dismiss')),
      );
      await tester.pumpAndSettle();

      expect(
        find.byKey(const ValueKey('media-import-error-dismiss')),
        findsNothing,
      );
    },
  );

  testWidgets(
    'placing imported media creates a media layer on the active composition',
    (WidgetTester tester) async {
      final createCalls = <EngineCreateMediaLayerCall>[];
      final importCalls = <EngineImportMediaFileCall>[];
      final container = ProviderContainer.test(
        overrides: [
          readyEngineServiceOverride(
            initialized: true,
            projectSnapshot: defaultHarnessProjectSnapshot(),
            importMediaFileCalls: importCalls,
            createMediaLayerCalls: createCalls,
          ),
          mediaFilePickerClientProvider.overrideWithValue(
            _StubMediaFilePicker(filePath: 'D:/media/still.png'),
          ),
        ],
      );
      addTearDown(container.dispose);
      await _pumpMediaPanelWithContainer(tester, container);

      await _importFileThroughController(tester, container);

      await _doubleTap(
        tester,
        find.byKey(const ValueKey('media-folder-imported')),
      );

      await tester.tap(
        find.byKey(const ValueKey('media-import-tile-1')),
        buttons: kSecondaryMouseButton,
        warnIfMissed: false,
      );
      await tester.pumpAndSettle();
      await tester.tap(find.text('Place Visual At Active Frame'));
      await tester.pumpAndSettle();

      expect(createCalls, hasLength(1));
      expect(createCalls.single.compositionId, 1);
      expect(createCalls.single.startFrame, 0);
      expect(createCalls.single.sourceType, EngineMediaSourceType.staticImage);
      expect(createCalls.single.primaryUri, 'file:///D:/media/still.png');
    },
  );

  testWidgets(
    'imported audio places an audio layer from the media panel context menu',
    (WidgetTester tester) async {
      final createMediaCalls = <EngineCreateMediaLayerCall>[];
      final createAudioCalls = <EngineCreateAudioLayerCall>[];
      final importCalls = <EngineImportMediaFileCall>[];
      final container = ProviderContainer.test(
        overrides: [
          readyEngineServiceOverride(
            initialized: true,
            projectSnapshot: defaultHarnessProjectSnapshot(),
            importMediaFileCalls: importCalls,
            createMediaLayerCalls: createMediaCalls,
            createAudioLayerCalls: createAudioCalls,
          ),
          mediaFilePickerClientProvider.overrideWithValue(
            _StubMediaFilePicker(filePath: 'D:/media/voice.wav'),
          ),
        ],
      );
      addTearDown(container.dispose);
      await _pumpMediaPanelWithContainer(tester, container);

      await _importFileThroughController(tester, container);
      await _doubleTap(
        tester,
        find.byKey(const ValueKey('media-folder-imported')),
      );

      final tile = find.byKey(const ValueKey('media-import-tile-1'));
      expect(tile, findsOneWidget);
      expect(find.text('Audio'), findsOneWidget);
      expect(find.byKey(const ValueKey('media-import-drag-1')), findsOneWidget);

      await tester.tap(
        tile,
        buttons: kSecondaryMouseButton,
        warnIfMissed: false,
      );
      await tester.pumpAndSettle();

      expect(find.text('Place Audio At Active Frame'), findsOneWidget);
      await tester.tap(find.text('Place Audio At Active Frame'));
      await tester.pumpAndSettle();

      expect(createMediaCalls, isEmpty);
      expect(createAudioCalls, hasLength(1));
      expect(createAudioCalls.single.compositionId, 1);
      expect(createAudioCalls.single.startFrame, 0);
      expect(createAudioCalls.single.sourceId, 1);
      final timeline = container.read(timelinePanelControllerProvider);
      expect(timeline.layers, hasLength(1));
      expect(timeline.layers.single.kind, EngineLayerKind.audio);
      expect(timeline.layers.single.name, 'voice.wav');
    },
  );

  testWidgets(
    'video import exposes one dual-capability tile with visual and audio actions',
    (WidgetTester tester) async {
      final createMediaCalls = <EngineCreateMediaLayerCall>[];
      final createAudioCalls = <EngineCreateAudioLayerCall>[];
      final container = ProviderContainer.test(
        overrides: [
          readyEngineServiceOverride(
            initialized: true,
            projectSnapshot: defaultHarnessProjectSnapshot(),
            importMediaFileCalls: <EngineImportMediaFileCall>[],
            createMediaLayerCalls: createMediaCalls,
            createAudioLayerCalls: createAudioCalls,
          ),
          mediaFilePickerClientProvider.overrideWithValue(
            _StubMediaFilePicker(filePath: 'D:/media/clip.mp4'),
          ),
        ],
      );
      addTearDown(container.dispose);
      await _pumpMediaPanelWithContainer(tester, container);

      await _importFileThroughController(tester, container);
      await _doubleTap(
        tester,
        find.byKey(const ValueKey('media-folder-imported')),
      );

      final tile = find.byKey(const ValueKey('media-import-tile-1'));
      expect(tile, findsOneWidget);
      expect(find.text('Video + Audio'), findsOneWidget);
      expect(find.byKey(const ValueKey('media-import-drag-1')), findsOneWidget);
      expect(
        container.read(engineServiceProvider).projectSnapshot?.importedMedia,
        hasLength(1),
      );

      await tester.tap(
        tile,
        buttons: kSecondaryMouseButton,
        warnIfMissed: false,
      );
      await tester.pumpAndSettle();

      expect(find.text('Place Video + Audio At Active Frame'), findsOneWidget);
      expect(find.text('Place Visual Only At Active Frame'), findsOneWidget);
      expect(find.text('Place Audio Only At Active Frame'), findsOneWidget);

      await tester.tap(find.text('Place Video + Audio At Active Frame'));
      await tester.pumpAndSettle();

      expect(createMediaCalls, hasLength(1));
      expect(createMediaCalls.single.sourceType, EngineMediaSourceType.video);
      expect(createAudioCalls, hasLength(1));
      expect(createAudioCalls.single.sourceId, 1);
      expect(createAudioCalls.single.streamIndex, 1);
      final layers = container.read(timelinePanelControllerProvider).layers;
      expect(layers.map((layer) => layer.kind), [
        EngineLayerKind.media,
        EngineLayerKind.audio,
      ]);
    },
  );

  testWidgets(
    'dragging imported media onto the timeline creates a media layer',
    (WidgetTester tester) async {
      final createCalls = <EngineCreateMediaLayerCall>[];
      final importCalls = <EngineImportMediaFileCall>[];
      final container = ProviderContainer.test(
        overrides: [
          readyEngineServiceOverride(
            initialized: true,
            projectSnapshot: defaultHarnessProjectSnapshot(),
            importMediaFileCalls: importCalls,
            createMediaLayerCalls: createCalls,
          ),
          mediaFilePickerClientProvider.overrideWithValue(
            _StubMediaFilePicker(filePath: 'D:/media/still.png'),
          ),
        ],
      );
      addTearDown(container.dispose);
      await _pumpMediaAndTimeline(tester, container);

      await _importFileThroughController(tester, container);

      await _doubleTap(
        tester,
        find.byKey(const ValueKey('media-folder-imported')),
      );

      final source = find.byKey(const ValueKey('media-import-tile-1'));
      final target = find.byKey(const ValueKey('timeline-empty-layer-area'));
      expect(source, findsOneWidget);
      expect(target, findsOneWidget);

      await tester.drag(
        source,
        tester.getCenter(target) - tester.getCenter(source),
      );
      await tester.pumpAndSettle();

      expect(createCalls, hasLength(1));
      expect(createCalls.single.compositionId, 1);
      expect(createCalls.single.sourceType, EngineMediaSourceType.staticImage);
      final timeline = container.read(timelinePanelControllerProvider);
      expect(timeline.activeCompositionId, 1);
      expect(timeline.layers, hasLength(1));
      expect(timeline.layers.single.kind, EngineLayerKind.media);
      expect(timeline.layers.single.name, 'still.png');
    },
  );

  testWidgets(
    'dragging imported video with audio onto the timeline creates both layers',
    (WidgetTester tester) async {
      final createMediaCalls = <EngineCreateMediaLayerCall>[];
      final createAudioCalls = <EngineCreateAudioLayerCall>[];
      final importCalls = <EngineImportMediaFileCall>[];
      final container = ProviderContainer.test(
        overrides: [
          readyEngineServiceOverride(
            initialized: true,
            projectSnapshot: defaultHarnessProjectSnapshot(),
            importMediaFileCalls: importCalls,
            createMediaLayerCalls: createMediaCalls,
            createAudioLayerCalls: createAudioCalls,
          ),
          mediaFilePickerClientProvider.overrideWithValue(
            _StubMediaFilePicker(filePath: 'D:/media/clip.mp4'),
          ),
        ],
      );
      addTearDown(container.dispose);
      await _pumpMediaAndTimeline(tester, container);

      await _importFileThroughController(tester, container);
      await _doubleTap(
        tester,
        find.byKey(const ValueKey('media-folder-imported')),
      );

      final source = find.byKey(const ValueKey('media-import-tile-1'));
      final target = find.byKey(const ValueKey('timeline-empty-layer-area'));
      await tester.drag(
        source,
        tester.getCenter(target) - tester.getCenter(source),
      );
      await tester.pumpAndSettle();

      expect(createMediaCalls, hasLength(1));
      expect(createAudioCalls, hasLength(1));
      expect(createMediaCalls.single.compositionId, 1);
      expect(createAudioCalls.single.compositionId, 1);
      expect(createAudioCalls.single.streamIndex, 1);
      final layers = container.read(timelinePanelControllerProvider).layers;
      expect(layers.map((layer) => layer.kind), [
        EngineLayerKind.media,
        EngineLayerKind.audio,
      ]);
    },
  );

  testWidgets(
    'dragging imported media onto an existing timeline row creates a media layer',
    (WidgetTester tester) async {
      final createCalls = <EngineCreateMediaLayerCall>[];
      final importCalls = <EngineImportMediaFileCall>[];
      final container = ProviderContainer.test(
        overrides: [
          readyEngineServiceOverride(
            initialized: true,
            projectSnapshot: defaultHarnessProjectSnapshot(),
            importMediaFileCalls: importCalls,
            createMediaLayerCalls: createCalls,
            timelineLayers: [
              _mediaLayer(compositionId: 1, id: 10, name: 'Paint'),
              _mediaLayer(compositionId: 1, id: 11, name: 'Video'),
            ],
          ),
          mediaFilePickerClientProvider.overrideWithValue(
            _StubMediaFilePicker(filePath: 'D:/media/still.png'),
          ),
        ],
      );
      addTearDown(container.dispose);
      await _pumpMediaAndTimeline(tester, container);

      await _importFileThroughController(tester, container);

      await _doubleTap(
        tester,
        find.byKey(const ValueKey('media-folder-imported')),
      );

      final source = find.byKey(const ValueKey('media-import-tile-1'));
      final target = find.byKey(const ValueKey('timeline-empty-layer-area'));
      expect(source, findsOneWidget);
      expect(target, findsOneWidget);

      await tester.drag(
        source,
        tester.getCenter(target) - tester.getCenter(source),
      );
      await tester.pumpAndSettle();

      expect(createCalls, hasLength(1));
      expect(createCalls.single.compositionId, 1);
      expect(createCalls.single.sourceType, EngineMediaSourceType.staticImage);
      final timeline = container.read(timelinePanelControllerProvider);
      expect(timeline.activeCompositionId, 1);
      expect(timeline.layers, hasLength(3));
      final createdLayer = timeline.layers.firstWhere(
        (layer) => layer.name == 'still.png',
      );
      expect(createdLayer.kind, EngineLayerKind.media);
      expect(createdLayer.id, isNot(anyOf(10, 11)));
    },
  );

  testWidgets(
    'missing media folder shows count when a media layer is unresolved',
    (WidgetTester tester) async {
      final missingLayer = _mediaLayer(
        compositionId: 1,
        id: 30,
        name: 'Footage',
        missing: true,
      );
      final snapshot = _snapshotWithMissingMedia(
        EngineMissingMediaLayer(
          compositionId: 1,
          layerId: 30,
          layerName: 'Footage',
          sourceUri: 'file:///D:/media/missing.mov',
        ),
      );
      final container = ProviderContainer.test(
        overrides: [
          readyEngineServiceOverride(
            initialized: true,
            projectSnapshot: snapshot,
            timelineLayers: [
              _mediaLayer(compositionId: 1, id: 10, name: 'Paint'),
              missingLayer,
            ],
          ),
        ],
      );
      addTearDown(container.dispose);
      await _pumpMediaPanelWithContainer(tester, container);

      expect(
        find.byKey(const ValueKey('media-folder-missing')),
        findsOneWidget,
      );

      await _doubleTap(
        tester,
        find.byKey(const ValueKey('media-folder-missing')),
      );

      expect(
        find.byKey(const ValueKey('media-missing-tile-1-30')),
        findsOneWidget,
      );
      expect(find.text('Footage'), findsOneWidget);
      expect(find.text('file:///D:/media/missing.mov'), findsOneWidget);
    },
  );

  testWidgets('media row hover does not rebuild the right media panel', (
    WidgetTester tester,
  ) async {
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          projectSnapshot: defaultHarnessProjectSnapshot(),
          importMediaFileCalls: <EngineImportMediaFileCall>[],
        ),
        mediaFilePickerClientProvider.overrideWithValue(
          _StubMediaFilePicker(filePath: 'D:/media/still.png'),
        ),
      ],
    );
    await _pumpMediaAndTimeline(tester, container);

    await _importFileThroughController(tester, container);
    await _doubleTap(
      tester,
      find.byKey(const ValueKey('media-folder-imported')),
    );

    final tile = find.byKey(const ValueKey('media-import-tile-1'));
    final gesture = await tester.createGesture(kind: PointerDeviceKind.mouse);
    final logs = await captureRebuildLogs(tester, () async {
      await gesture.addPointer(location: tester.getCenter(tile));
      await tester.pump();
      await gesture.moveTo(tester.getCenter(tile) + const Offset(4, 0));
    });
    await gesture.removePointer();

    expectNoRebuilds(logs, ['RightMediaPanel', 'TrackNamesPanel']);
  });
}

Future<void> _doubleTap(WidgetTester tester, Finder finder) async {
  await tester.tap(finder);
  await tester.pump(const Duration(milliseconds: 60));
  await tester.tap(finder);
  await tester.pumpAndSettle();
}

Future<void> _importFileThroughController(
  WidgetTester tester,
  ProviderContainer container,
) async {
  await container
      .read(mediaImportControllerProvider.notifier)
      .importMediaFileWithProbe(
        choosePlacement: (_) async => MediaImportPlacement.mediaLayer,
      );
  await tester.pumpAndSettle();
}

Future<void> _importFolderThroughController(
  WidgetTester tester,
  ProviderContainer container,
) async {
  await container
      .read(mediaImportControllerProvider.notifier)
      .importMediaFolderWithProbe(
        choosePlacement: (_) async => MediaImportPlacement.mediaLayer,
      );
  await tester.pumpAndSettle();
}

Future<void> _pumpMediaPanel(
  WidgetTester tester, {
  required EngineProjectSnapshot snapshot,
  MediaFilePickerClient? picker,
}) async {
  final container = ProviderContainer.test(
    overrides: [
      readyEngineServiceOverride(
        initialized: true,
        projectSnapshot: snapshot,
        importMediaFileCalls: <EngineImportMediaFileCall>[],
        importMediaFolderCalls: <EngineImportMediaFolderCall>[],
        createMediaLayerCalls: <EngineCreateMediaLayerCall>[],
      ),
      if (picker != null)
        mediaFilePickerClientProvider.overrideWithValue(picker),
    ],
  );
  await _pumpMediaPanelWithContainer(tester, container);
}

Future<void> _pumpMediaPanelWithContainer(
  WidgetTester tester,
  ProviderContainer container,
) async {
  await tester.pumpWidget(
    UncontrolledProviderScope(
      container: container,
      child: shadcn.ShadcnApp(
        theme: shadcn.ThemeData.dark(
          colorScheme: shadcn.ColorSchemes.darkSlate,
          platform: TargetPlatform.windows,
        ),
        home: const EditorComponentThemes(
          child: SizedBox(width: 520, height: 420, child: RightMediaPanel()),
        ),
      ),
    ),
  );
  await tester.pumpAndSettle();
}

Future<void> _pumpMediaAndTimeline(
  WidgetTester tester,
  ProviderContainer container,
) async {
  await tester.binding.setSurfaceSize(
    const Size(360 + AppDims.timelineTrackNamesWidth, 600),
  );
  addTearDown(() => tester.binding.setSurfaceSize(null));
  await tester.pumpWidget(
    UncontrolledProviderScope(
      container: container,
      child: shadcn.ShadcnApp(
        theme: shadcn.ThemeData.dark(
          colorScheme: shadcn.ColorSchemes.darkSlate,
          platform: TargetPlatform.windows,
        ),
        home: const EditorComponentThemes(
          child: SizedBox(
            width: 360 + AppDims.timelineTrackNamesWidth,
            height: 420,
            child: Row(
              children: [
                SizedBox(width: 360, child: RightMediaPanel()),
                SizedBox(
                  width: AppDims.timelineTrackNamesWidth,
                  child: TrackNamesPanel(),
                ),
              ],
            ),
          ),
        ),
      ),
    ),
  );
  await tester.pumpAndSettle();
}

EngineLayerSnapshot _mediaLayer({
  required int compositionId,
  required int id,
  required String name,
  bool missing = false,
}) {
  return EngineLayerSnapshot(
    compositionId: compositionId,
    id: id,
    order: 0,
    kind: EngineLayerKind.media,
    name: name,
    visible: true,
    fxCount: 0,
    sourceCompositionId: 0,
    mediaSourceType: EngineMediaSourceType.video,
    mediaWidth: 1920,
    mediaHeight: 1080,
    mediaDurationFrames: 60,
    mediaFpsNumerator: 24,
    mediaFpsDenominator: 1,
    mediaResolved: !missing,
    mediaMissing: missing,
  );
}

EngineProjectSnapshot _snapshotWithMissingMedia(
  EngineMissingMediaLayer missingLayer,
) {
  final snapshot = defaultHarnessProjectSnapshot();
  return EngineProjectSnapshot(
    defaultCompositionId: snapshot.defaultCompositionId,
    activeCompositionId: snapshot.activeCompositionId,
    compositions: snapshot.compositions,
    importedMedia: snapshot.importedMedia,
    missingMediaLayers: [missingLayer],
  );
}
