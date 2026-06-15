import 'package:animation_app/features/editor_shell/application/editor_tool_coordinator.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/right_panel/presentation/right_sidebar.dart';
import 'package:animation_app/features/toolbar/domain/toolbar_models.dart';
import 'package:animation_app/features/toolbar/presentation/toolbar.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_media_models.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:animation_app/shared/ui/app_icon_button.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';
import '../../../test_helpers/app_harness.dart';

void main() {
  testWidgets('properties panel switches by selected tool', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(tester);

    expect(find.byType(RightSidebar), findsOneWidget);
    expect(find.byKey(const Key('transform-tool-section-frame')), findsNothing);

    final toolButtons = find.descendant(
      of: find.byType(Toolbar),
      matching: find.byType(AppIconButton),
    );
    final rightPanelScroll = find
        .descendant(
          of: find.byType(RightSidebar),
          matching: find.byType(Scrollable),
        )
        .first;

    await tester.tap(toolButtons.at(3)); // brush
    await tester.pumpAndSettle();

    expect(find.text('Preset & Identity'), findsOneWidget);
    await tester.scrollUntilVisible(
      find.byKey(const Key('brush-section-masking')),
      220,
      scrollable: rightPanelScroll,
    );
    await tester.pumpAndSettle();
    expect(find.text('Masking Brush'), findsOneWidget);

    await tester.ensureVisible(toolButtons.at(16)); // smudge
    await tester.pumpAndSettle();
    await tester.tap(toolButtons.at(16));
    await tester.pumpAndSettle();

    expect(find.byKey(const Key('smudge-tool-section-smudge')), findsOneWidget);
    expect(find.text('Preset & Identity'), findsNothing);
    expect(find.text('Select preset'), findsNothing);
    expect(find.text('Pickup'), findsOneWidget);
    expect(find.text('Color Blend'), findsOneWidget);
    expect(find.text('Input Source'), findsWidgets);
    expect(
      find.byKey(const Key('brush-smudgeTool.pickup-curve')),
      findsOneWidget,
    );
    await tester.scrollUntilVisible(
      find.byKey(const Key('smudgeTool-tool-section-essentials')),
      220,
      scrollable: rightPanelScroll,
    );
    await tester.pumpAndSettle();
    expect(
      find.byKey(const Key('smudgeTool-tool-section-essentials')),
      findsOneWidget,
    );

    await tester.ensureVisible(toolButtons.at(14)); // blur
    await tester.pumpAndSettle();
    await tester.tap(toolButtons.at(14));
    await tester.pumpAndSettle();

    expect(find.byKey(const Key('blur-tool-section-blur')), findsOneWidget);
    expect(find.text('Radius'), findsOneWidget);
    expect(
      find.byKey(const Key('brush-blurTool.strength-curve')),
      findsOneWidget,
    );
    await tester.scrollUntilVisible(
      find.byKey(const Key('blurTool-tool-section-essentials')),
      220,
      scrollable: rightPanelScroll,
    );
    await tester.pumpAndSettle();
    expect(
      find.byKey(const Key('blurTool-tool-section-essentials')),
      findsOneWidget,
    );
    expect(find.text('Blend Mode'), findsNothing);
    expect(find.text('Accumulation'), findsNothing);

    await tester.ensureVisible(toolButtons.at(15)); // liquify
    await tester.pumpAndSettle();
    await tester.tap(toolButtons.at(15));
    await tester.pumpAndSettle();

    expect(
      find.byKey(const Key('liquify-tool-section-liquify')),
      findsOneWidget,
    );
    expect(find.text('Mode'), findsWidgets);
    expect(find.text('Strength'), findsOneWidget);
    expect(find.text('Radius'), findsOneWidget);
    expect(
      find.byKey(const Key('brush-liquifyTool.strength-curve')),
      findsOneWidget,
    );
    await tester.scrollUntilVisible(
      find.byKey(const Key('liquifyTool-tool-section-essentials')),
      220,
      scrollable: rightPanelScroll,
    );
    await tester.pumpAndSettle();
    expect(
      find.byKey(const Key('liquifyTool-tool-section-essentials')),
      findsOneWidget,
    );
    expect(find.text('Blend Mode'), findsNothing);
    expect(find.text('Accumulation'), findsNothing);

    await tester.ensureVisible(toolButtons.at(5)); // eraser
    await tester.pumpAndSettle();
    await tester.tap(toolButtons.at(5));
    await tester.pumpAndSettle();

    expect(find.text('Preset & Identity'), findsOneWidget);
    expect(find.text('Select preset'), findsOneWidget);
    expect(find.byKey(const Key('brush-section-general')), findsOneWidget);
    await tester.scrollUntilVisible(
      find.byKey(const Key('brush-section-tip-shape')),
      220,
      scrollable: rightPanelScroll,
    );
    await tester.pumpAndSettle();
    expect(find.byKey(const Key('brush-section-tip-shape')), findsOneWidget);
  });

  testWidgets('transform tool maps to dedicated raster transform panel', (
    WidgetTester tester,
  ) async {
    final layer = _layer(id: 10, kind: EngineLayerKind.raster);
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [layer],
          projectSnapshot: _projectSnapshot(),
        ),
      ],
    );
    addTearDown(container.dispose);

    await pumpAnimationApp(tester, container: container);
    container
        .read(timelinePanelControllerProvider.notifier)
        .applyActiveCompositionLayers(
          EngineCompositionLayerList(
            compositionId: 1,
            activeLayerId: 10,
            layers: [layer],
          ),
          timeline: _rasterTimelineWithDrawing(layer, drawingId: 42),
        );

    await container
        .read(editorToolCoordinatorProvider)
        .selectTool(ToolId.transform);
    await tester.pumpAndSettle();

    expect(find.text('No properties mapped for transform yet'), findsNothing);
    expect(
      find.byKey(const Key('transform-tool-section-frame')),
      findsOneWidget,
    );
    expect(
      find.byKey(const Key('transform-tool-section-artwork')),
      findsOneWidget,
    );
  });

  testWidgets('transform tool shows only frame section for non-raster layers', (
    WidgetTester tester,
  ) async {
    final layer = _layer(id: 10, kind: EngineLayerKind.media);
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [layer],
          projectSnapshot: _projectSnapshot(),
        ),
      ],
    );
    addTearDown(container.dispose);

    await pumpAnimationApp(tester, container: container);
    container
        .read(timelinePanelControllerProvider.notifier)
        .applyActiveCompositionLayers(
          EngineCompositionLayerList(
            compositionId: 1,
            activeLayerId: 10,
            layers: [layer],
          ),
        );

    await container
        .read(editorToolCoordinatorProvider)
        .selectTool(ToolId.transform);
    await tester.pumpAndSettle();

    expect(
      find.byKey(const Key('transform-tool-section-frame')),
      findsOneWidget,
    );
    expect(
      find.byKey(const Key('transform-tool-section-artwork')),
      findsNothing,
    );
  });

  testWidgets('active audio layer shows audio properties and commits edits', (
    WidgetTester tester,
  ) async {
    final audioCalls = <EngineSetAudioLayerPropertiesCall>[];
    final layer = _layer(
      id: 10,
      kind: EngineLayerKind.audio,
      audioSourceId: 77,
      audioGain: 0.8,
      audioPan: -0.25,
      audioMuted: false,
      audioSolo: false,
    );
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [layer],
          projectSnapshot: _projectSnapshotWithAudioSource(),
          setAudioLayerPropertiesCalls: audioCalls,
        ),
      ],
    );
    addTearDown(container.dispose);

    await pumpAnimationApp(tester, container: container);
    container
        .read(timelinePanelControllerProvider.notifier)
        .applyActiveCompositionLayers(
          EngineCompositionLayerList(
            compositionId: 1,
            activeLayerId: 10,
            layers: [layer],
          ),
          timeline: EngineCompositionTimelineSnapshot(
            compositionId: 1,
            activeLayerId: 10,
            activeFrame: 0,
            durationFrames: 600,
            fpsNumerator: 24,
            fpsDenominator: 1,
            rasterLayers: const [],
          ),
        );
    await tester.pumpAndSettle();

    expect(find.byKey(const Key('audio-layer-summary-card')), findsOneWidget);
    expect(find.text('voice.wav'), findsOneWidget);
    expect(find.byKey(const ValueKey('audio-layer-gain')), findsOneWidget);

    await tester.tap(find.byKey(const ValueKey('audio-layer-gain')));
    await tester.pump();
    await tester.enterText(find.byType(EditableText).last, '1.5');
    await tester.testTextInput.receiveAction(TextInputAction.done);
    await tester.pumpAndSettle();

    expect(audioCalls, hasLength(1));
    expect(audioCalls.single.gain, 1.5);
    expect(audioCalls.single.pan, -0.25);

    await tester.tap(
      find.byKey(const ValueKey('audio-layer-gain-toggle-animation')),
    );
    await tester.pumpAndSettle();

    expect(
      find.byKey(const ValueKey('audio-layer-gain-toggle-keyframe')),
      findsOneWidget,
    );

    await container
        .read(editorToolCoordinatorProvider)
        .selectTool(ToolId.transform);
    await tester.pumpAndSettle();

    expect(find.byKey(const Key('audio-layer-summary-card')), findsOneWidget);
    expect(find.byKey(const Key('transform-tool-section-frame')), findsNothing);
  });
}

EngineLayerSnapshot _layer({
  required int id,
  required EngineLayerKind kind,
  int audioSourceId = 0,
  double audioGain = 1.0,
  double audioPan = 0.0,
  bool audioMuted = false,
  bool audioSolo = false,
}) {
  return EngineLayerSnapshot(
    compositionId: 1,
    id: id,
    order: 0,
    kind: kind,
    name: 'Layer $id',
    visible: true,
    locked: false,
    fxCount: 0,
    sourceCompositionId: 0,
    startFrame: 0,
    endFrameExclusive: 600,
    mediaSourceType: kind == EngineLayerKind.media
        ? EngineMediaSourceType.video
        : EngineMediaSourceType.video,
    mediaWidth: kind == EngineLayerKind.media ? 1920 : 0,
    mediaHeight: kind == EngineLayerKind.media ? 1080 : 0,
    mediaDurationFrames: kind == EngineLayerKind.media ? 600 : 0,
    mediaFpsNumerator: kind == EngineLayerKind.media ? 24 : 0,
    mediaFpsDenominator: kind == EngineLayerKind.media ? 1 : 1,
    mediaResolved: kind == EngineLayerKind.media,
    audioSourceId: audioSourceId,
    audioGain: audioGain,
    audioPan: audioPan,
    audioMuted: audioMuted,
    audioSolo: audioSolo,
  );
}

EngineCompositionTimelineSnapshot _rasterTimelineWithDrawing(
  EngineLayerSnapshot layer, {
  required int drawingId,
}) {
  return EngineCompositionTimelineSnapshot(
    compositionId: layer.compositionId,
    activeLayerId: layer.id,
    activeFrame: 0,
    durationFrames: 600,
    fpsNumerator: 24,
    fpsDenominator: 1,
    rasterLayers: [
      EngineRasterLayerTimelineSnapshot(
        compositionId: layer.compositionId,
        layerId: layer.id,
        creationMode: EngineExposureCreationMode.holdUntilNext,
        fixedExposureLength: 1,
        preBehavior: EnginePrePostBehavior.none,
        postBehavior: EnginePrePostBehavior.none,
        exposures: [
          EngineExposureSpanSnapshot(
            compositionId: layer.compositionId,
            layerId: layer.id,
            start: 0,
            length: 600,
            drawingId: drawingId,
            isBlank: false,
          ),
        ],
      ),
    ],
  );
}

EngineProjectSnapshot _projectSnapshot() {
  return const EngineProjectSnapshot(
    defaultCompositionId: 1,
    activeCompositionId: 1,
    compositions: [
      EngineCompositionSnapshot(
        id: 1,
        name: 'Root',
        width: 1920,
        height: 1080,
        fpsNumerator: 24,
        fpsDenominator: 1,
        durationFrames: 600,
        backgroundR: 1,
        backgroundG: 1,
        backgroundB: 1,
        backgroundA: 1,
      ),
    ],
  );
}

EngineProjectSnapshot _projectSnapshotWithAudioSource() {
  return EngineProjectSnapshot(
    defaultCompositionId: 1,
    activeCompositionId: 1,
    compositions: const [
      EngineCompositionSnapshot(
        id: 1,
        name: 'Root',
        width: 1920,
        height: 1080,
        fpsNumerator: 24,
        fpsDenominator: 1,
        durationFrames: 600,
        backgroundR: 1,
        backgroundG: 1,
        backgroundB: 1,
        backgroundA: 1,
      ),
    ],
    importedMedia: const [
      EngineImportedMediaSource(
        sourceId: 77,
        sourceType: EngineMediaSourceType.audio,
        timingMode: EngineMediaTimingMode.preserveSourceTiming,
        alphaMode: EngineMediaAlphaMode.straight,
        hasVideo: false,
        hasAudio: true,
        canCreateMediaLayer: false,
        canCreateAudioLayer: true,
        audioSampleRate: 48000,
        audioChannelCount: 2,
        streamIndex: 1,
        width: 0,
        height: 0,
        sourceFpsNumerator: 0,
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
        primaryUri: 'file:///D:/media/voice.wav',
        displayName: 'voice.wav',
        sequencePattern: '',
        sequenceEntries: <String>[],
      ),
    ],
  );
}
