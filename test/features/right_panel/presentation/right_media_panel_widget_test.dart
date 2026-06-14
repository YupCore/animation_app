import 'package:animation_app/features/right_panel/presentation/right_media_panel.dart';
import 'package:animation_app/features/editor_shell/application/project_startup_controller.dart';
import 'package:animation_app/features/editor_shell/domain/project_startup_state.dart';
import 'package:animation_app/features/right_panel/application/media_panel_controller.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/presentation/track_names_panel.dart';
import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/shared/engine/engine_frame_library.dart';
import 'package:animation_app/shared/engine/engine_frame_library_provider.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/theme/editor_component_themes.dart';
import 'package:animation_app/shared/ui/color_picker/color_picker_panel.dart';
import 'package:flutter/gestures.dart';
import 'package:flutter/material.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' as shadcn;

import '../../../test_helpers/app_harness.dart';
import '../../../test_helpers/rebuild_log.dart';

void main() {
  testWidgets('empty media panel uses an honest no-project state', (
    WidgetTester tester,
  ) async {
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(initialized: true, projectReady: false),
      ],
    );
    addTearDown(container.dispose);
    await _pumpMediaPanelWithContainer(tester, container);

    expect(find.text('No open project'), findsOneWidget);
    expect(find.text('No project media'), findsNothing);
  });

  testWidgets('media panel shows root composition from snapshot', (
    WidgetTester tester,
  ) async {
    await _pumpMediaPanel(tester, snapshot: _twoCompositionSnapshot());

    expect(find.text('Root Comp'), findsOneWidget);
    expect(find.text('Nested Comp'), findsOneWidget);
    expect(
      find.byKey(const ValueKey('media-composition-root-1')),
      findsOneWidget,
    );
  });

  testWidgets(
    'composition rows use static icons and do not request raster thumbnails',
    (WidgetTester tester) async {
      final thumbnailRequests = <EngineRasterPayloadThumbnailRequest>[];
      final container = ProviderContainer.test(
        overrides: [
          readyEngineServiceOverride(
            initialized: true,
            projectSnapshot: _twoCompositionSnapshot(),
            rasterThumbnailRequests: thumbnailRequests,
          ),
        ],
      );
      addTearDown(container.dispose);
      await _pumpMediaPanelWithContainer(tester, container);

      expect(
        find.descendant(
          of: find.byKey(const ValueKey('media-composition-row-1')),
          matching: find.byIcon(Icons.layers_rounded),
        ),
        findsOneWidget,
      );
      expect(
        find.descendant(
          of: find.byKey(const ValueKey('media-composition-row-2')),
          matching: find.byIcon(Icons.layers_rounded),
        ),
        findsOneWidget,
      );
      expect(thumbnailRequests, isEmpty);
    },
  );

  testWidgets('root remains visible for a one-composition project', (
    WidgetTester tester,
  ) async {
    await _pumpMediaPanel(tester, snapshot: defaultHarnessProjectSnapshot());

    expect(
      find.byKey(const ValueKey('media-composition-row-1')),
      findsOneWidget,
    );
    expect(find.text('Composition 1'), findsOneWidget);
    expect(find.byType(Draggable<int>), findsNothing);
  });

  testWidgets('non-root composition is draggable from media panel', (
    WidgetTester tester,
  ) async {
    await _pumpMediaPanel(tester, snapshot: _twoCompositionSnapshot());

    expect(
      find.byKey(const ValueKey('media-composition-drag-1')),
      findsNothing,
    );
    expect(
      find.byKey(const ValueKey('media-composition-drag-2')),
      findsOneWidget,
    );
  });

  testWidgets('paint layer frames browse as numeric virtual frame tiles', (
    WidgetTester tester,
  ) async {
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          projectSnapshot: _twoCompositionSnapshot(),
          timelineLayers: [
            _mediaLayer(compositionId: 1, id: 10, name: 'Layer1'),
          ],
          rasterTimelines: {10: _mediaTimeline(compositionId: 1, layerId: 10)},
        ),
      ],
    );
    addTearDown(container.dispose);
    await _pumpMediaPanelWithContainer(tester, container);

    await tester.tap(
      find.byKey(const ValueKey('media-frame-folder-paint-layer-frames')),
    );
    await tester.pump(const Duration(milliseconds: 60));
    await tester.tap(
      find.byKey(const ValueKey('media-frame-folder-paint-layer-frames')),
    );
    await tester.pumpAndSettle();

    expect(
      find.byKey(const ValueKey('media-frame-folder-shared')),
      findsOneWidget,
    );
    expect(
      find.byKey(const ValueKey('media-frame-folder-layer-10')),
      findsOneWidget,
    );

    await tester.tap(find.byKey(const ValueKey('media-frame-folder-layer-10')));
    await tester.pump(const Duration(milliseconds: 60));
    await tester.tap(find.byKey(const ValueKey('media-frame-folder-layer-10')));
    await tester.pumpAndSettle();

    expect(find.text('0000'), findsOneWidget);
    expect(find.textContaining('frame_'), findsNothing);
    expect(find.textContaining('.png'), findsNothing);
  });

  testWidgets('empty paint layer folder exists without a default frame', (
    WidgetTester tester,
  ) async {
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          projectSnapshot: _twoCompositionSnapshot(),
          timelineLayers: [
            _mediaLayer(compositionId: 1, id: 10, name: 'Layer1'),
          ],
        ),
      ],
    );
    addTearDown(container.dispose);
    await _pumpMediaPanelWithContainer(tester, container);

    await tester.tap(
      find.byKey(const ValueKey('media-frame-folder-paint-layer-frames')),
    );
    await tester.pump(const Duration(milliseconds: 60));
    await tester.tap(
      find.byKey(const ValueKey('media-frame-folder-paint-layer-frames')),
    );
    await tester.pumpAndSettle();

    expect(
      find.byKey(const ValueKey('media-frame-folder-layer-10')),
      findsOneWidget,
    );

    await tester.tap(find.byKey(const ValueKey('media-frame-folder-layer-10')));
    await tester.pump(const Duration(milliseconds: 60));
    await tester.tap(find.byKey(const ValueKey('media-frame-folder-layer-10')));
    await tester.pumpAndSettle();

    expect(find.byKey(const ValueKey('media-frame-tile-10')), findsNothing);
    expect(find.text('0000'), findsNothing);
  });

  testWidgets('frame library header supports up and breadcrumb navigation', (
    WidgetTester tester,
  ) async {
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          projectSnapshot: _twoCompositionSnapshot(),
          timelineLayers: [
            _mediaLayer(compositionId: 1, id: 10, name: 'Layer1'),
          ],
          rasterTimelines: {10: _mediaTimeline(compositionId: 1, layerId: 10)},
        ),
      ],
    );
    addTearDown(container.dispose);
    await _pumpMediaPanelWithContainer(tester, container);

    await tester.tap(
      find.byKey(const ValueKey('media-frame-folder-paint-layer-frames')),
    );
    await tester.pump(const Duration(milliseconds: 60));
    await tester.tap(
      find.byKey(const ValueKey('media-frame-folder-paint-layer-frames')),
    );
    await tester.pumpAndSettle();
    await tester.tap(find.byKey(const ValueKey('media-frame-folder-layer-10')));
    await tester.pump(const Duration(milliseconds: 60));
    await tester.tap(find.byKey(const ValueKey('media-frame-folder-layer-10')));
    await tester.pumpAndSettle();

    expect(find.text('0000'), findsOneWidget);
    expect(find.text('Layer1'), findsOneWidget);

    await tester.tap(
      find.byKey(const ValueKey('media-breadcrumb-paint-layer-frames')),
    );
    await tester.pumpAndSettle();

    expect(find.text('0000'), findsNothing);
    expect(
      find.byKey(const ValueKey('media-frame-folder-shared')),
      findsOneWidget,
    );

    await tester.tap(find.byKey(const ValueKey('media-browser-up')));
    await tester.pumpAndSettle();

    expect(find.text('Root Comp'), findsOneWidget);
    expect(
      find.byKey(const ValueKey('media-frame-folder-paint-layer-frames')),
      findsOneWidget,
    );

    await tester.tap(
      find.byKey(const ValueKey('media-frame-folder-paint-layer-frames')),
    );
    await tester.pump(const Duration(milliseconds: 60));
    await tester.tap(
      find.byKey(const ValueKey('media-frame-folder-paint-layer-frames')),
    );
    await tester.pumpAndSettle();
    await tester.tap(find.byKey(const ValueKey('media-breadcrumb-root')));
    await tester.pumpAndSettle();

    expect(find.text('Root Comp'), findsOneWidget);
    expect(
      find.byKey(const ValueKey('media-frame-folder-shared')),
      findsNothing,
    );
  });

  testWidgets('media item size slider resizes grid width and height together', (
    WidgetTester tester,
  ) async {
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          projectSnapshot: _twoCompositionSnapshot(),
          timelineLayers: [
            _mediaLayer(compositionId: 1, id: 10, name: 'Layer1'),
          ],
          rasterTimelines: {10: _mediaTimeline(compositionId: 1, layerId: 10)},
        ),
      ],
    );
    addTearDown(container.dispose);
    await _pumpMediaPanelWithContainer(tester, container);

    await tester.tap(
      find.byKey(const ValueKey('media-frame-folder-paint-layer-frames')),
    );
    await tester.pump(const Duration(milliseconds: 60));
    await tester.tap(
      find.byKey(const ValueKey('media-frame-folder-paint-layer-frames')),
    );
    await tester.pumpAndSettle();
    await tester.tap(find.byKey(const ValueKey('media-frame-folder-layer-10')));
    await tester.pump(const Duration(milliseconds: 60));
    await tester.tap(find.byKey(const ValueKey('media-frame-folder-layer-10')));
    await tester.pumpAndSettle();

    final tile = find.byKey(const ValueKey('media-frame-tile-10'));
    final preview = find.byKey(const ValueKey('media-frame-preview-10'));
    expect(tester.getSize(tile), const Size(104, 148));
    expect(tester.getSize(preview), const Size.square(104));

    container.read(mediaBrowserControllerProvider.notifier).setItemSize(140);
    await tester.pumpAndSettle();

    expect(tester.getSize(tile), const Size(140, 184));
    expect(tester.getSize(preview), const Size.square(140));
  });

  testWidgets(
    'clear unused frames is a header action before item size slider',
    (WidgetTester tester) async {
      final container = ProviderContainer.test(
        overrides: [
          readyEngineServiceOverride(
            initialized: true,
            projectSnapshot: _twoCompositionSnapshot(),
          ),
          projectFrameLibraryProvider.overrideWith(
            (ref) async => _libraryWithUnusedFrame(),
          ),
        ],
      );
      addTearDown(container.dispose);
      await _pumpMediaPanelWithContainer(tester, container);

      await tester.tap(
        find.byKey(const ValueKey('media-frame-folder-paint-layer-frames')),
      );
      await tester.pump(const Duration(milliseconds: 60));
      await tester.tap(
        find.byKey(const ValueKey('media-frame-folder-paint-layer-frames')),
      );
      await tester.pumpAndSettle();

      final clearButton = find.byKey(
        const ValueKey('media-clear-unused-frames'),
      );
      expect(clearButton, findsOneWidget);
      expect(find.text('Clear Unused'), findsOneWidget);
      expect(find.text('1 frame'), findsNothing);

      final clearRight = tester.getTopRight(clearButton).dx;
      final sliderThumbLeft = tester
          .getTopLeft(
            find.byKey(const ValueKey('media-item-size-slider-thumb')),
          )
          .dx;
      expect(clearRight, lessThan(sliderThumbLeft));

      await tester.tap(clearButton);
      await tester.pumpAndSettle();

      expect(find.text('Clear unused frames'), findsOneWidget);
      expect(
        find.text('Delete 1 unused frame from the frame library?'),
        findsOneWidget,
      );
    },
  );

  testWidgets('frame tile delete warns and dispatches payload deletion', (
    WidgetTester tester,
  ) async {
    final deleteCalls = <EngineDeleteRasterPayloadReferencesCall>[];
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          projectSnapshot: _twoCompositionSnapshot(),
          timelineLayers: [
            _mediaLayer(compositionId: 1, id: 10, name: 'Layer1'),
          ],
          rasterTimelines: {10: _mediaTimeline(compositionId: 1, layerId: 10)},
          deleteRasterPayloadCalls: deleteCalls,
        ),
      ],
    );
    addTearDown(container.dispose);
    await _pumpMediaPanelWithContainer(tester, container);

    await tester.tap(
      find.byKey(const ValueKey('media-frame-folder-paint-layer-frames')),
    );
    await tester.pump(const Duration(milliseconds: 60));
    await tester.tap(
      find.byKey(const ValueKey('media-frame-folder-paint-layer-frames')),
    );
    await tester.pumpAndSettle();
    await tester.tap(find.byKey(const ValueKey('media-frame-folder-layer-10')));
    await tester.pump(const Duration(milliseconds: 60));
    await tester.tap(find.byKey(const ValueKey('media-frame-folder-layer-10')));
    await tester.pumpAndSettle();

    await tester.tap(
      find.byKey(const ValueKey('media-frame-tile-10')),
      buttons: kSecondaryMouseButton,
      warnIfMissed: false,
    );
    await tester.pumpAndSettle();
    await tester.tap(find.text('Delete...'));
    await tester.pumpAndSettle();

    expect(find.textContaining('Delete frame 0000?'), findsOneWidget);
    expect(find.textContaining('used 1 time'), findsOneWidget);
    await tester.tap(find.text('OK'));
    await tester.pumpAndSettle();

    expect(deleteCalls, hasLength(1));
    expect(deleteCalls.single.payloadId, 10);
  });

  testWidgets('current default is not draggable after default changes', (
    WidgetTester tester,
  ) async {
    await _pumpMediaPanel(
      tester,
      snapshot: const EngineProjectSnapshot(
        defaultCompositionId: 2,
        activeCompositionId: 2,
        compositions: [
          EngineCompositionSnapshot(
            id: 1,
            name: 'Original Root',
            width: 1920,
            height: 1080,
            fpsNumerator: 60,
            fpsDenominator: 1,
            durationFrames: 600,
            backgroundR: 1.0,
            backgroundG: 1.0,
            backgroundB: 1.0,
            backgroundA: 1.0,
          ),
          EngineCompositionSnapshot(
            id: 2,
            name: 'Current Default',
            width: 1280,
            height: 720,
            fpsNumerator: 24,
            fpsDenominator: 1,
            durationFrames: 240,
            backgroundR: 0.0,
            backgroundG: 0.0,
            backgroundB: 0.0,
            backgroundA: 1.0,
          ),
        ],
      ),
    );

    expect(
      find.byKey(const ValueKey('media-composition-drag-1')),
      findsOneWidget,
    );
    expect(
      find.byKey(const ValueKey('media-composition-drag-2')),
      findsNothing,
    );
  });

  testWidgets(
    'root rename calls native renameComposition and updates display',
    (WidgetTester tester) async {
      final calls = <EngineRenameCompositionCall>[];
      await _pumpMediaPanel(
        tester,
        snapshot: defaultHarnessProjectSnapshot(),
        renameCompositionCalls: calls,
      );

      await tester.tap(
        find.byKey(const ValueKey('media-composition-row-1')),
        buttons: kSecondaryMouseButton,
        warnIfMissed: false,
      );
      await tester.pumpAndSettle();
      await tester.tap(find.text('Rename'));
      await tester.pumpAndSettle();

      final input = find.byKey(
        const ValueKey('media-composition-name-input-1'),
      );
      await tester.enterText(input, 'Demo Project');
      final field = tester.widget<shadcn.TextField>(
        find.descendant(of: input, matching: find.byType(shadcn.TextField)),
      );
      field.onSubmitted?.call('Demo Project');
      await tester.pumpAndSettle();

      expect(calls, hasLength(1));
      expect(calls.single.compositionId, 1);
      expect(calls.single.name, 'Demo Project');
      expect(find.text('Demo Project'), findsOneWidget);
    },
  );

  testWidgets(
    'double-click non-root composition opens it and refreshes timeline',
    (WidgetTester tester) async {
      final calls = <EngineSetActiveCompositionCall>[];
      final container = ProviderContainer.test(
        overrides: [
          readyEngineServiceOverride(
            initialized: true,
            projectSnapshot: _twoCompositionSnapshot(),
            activeCompositionCalls: calls,
          ),
        ],
      );
      await _pumpMediaPanelWithContainer(tester, container);

      await tester.tap(find.byKey(const ValueKey('media-composition-row-2')));
      await tester.pump(const Duration(milliseconds: 60));
      await tester.tap(find.byKey(const ValueKey('media-composition-row-2')));
      await tester.pumpAndSettle();

      expect(calls, hasLength(1));
      expect(calls.single.compositionId, 2);
      expect(
        container.read(timelinePanelControllerProvider).activeCompositionId,
        2,
      );
    },
  );

  testWidgets(
    'opening comp A then comp B updates viewport, media, and local timeline rows',
    (WidgetTester tester) async {
      final calls = <EngineSetActiveCompositionCall>[];
      final container = ProviderContainer.test(
        overrides: [
          readyEngineServiceOverride(
            initialized: true,
            projectSnapshot: _twoCompositionSnapshot(),
            activeCompositionCalls: calls,
            timelineLayers: [
              _mediaLayer(compositionId: 1, id: 10, name: 'Root Paint'),
              _mediaLayer(compositionId: 2, id: 20, name: 'Nested Paint'),
            ],
          ),
        ],
      );
      addTearDown(container.dispose);
      await _pumpMediaAndTimeline(tester, container);

      await tester.tap(find.byKey(const ValueKey('media-composition-row-1')));
      await tester.pump(const Duration(milliseconds: 60));
      await tester.tap(find.byKey(const ValueKey('media-composition-row-1')));
      await tester.pumpAndSettle();

      expect(find.text('Root Paint'), findsOneWidget);
      expect(find.text('Nested Paint'), findsNothing);

      await tester.tap(find.byKey(const ValueKey('media-composition-row-2')));
      await tester.pump(const Duration(milliseconds: 60));
      await tester.tap(find.byKey(const ValueKey('media-composition-row-2')));
      await tester.pumpAndSettle();

      final viewport = container.read(viewportPanelControllerProvider);
      final timeline = container.read(timelinePanelControllerProvider);
      final snapshot = container.read(engineServiceProvider).projectSnapshot;

      expect(calls.map((call) => call.compositionId), [1, 2]);
      expect(snapshot?.defaultCompositionId, 1);
      expect(snapshot?.activeCompositionId, 2);
      expect(viewport.activeCompositionId, 2);
      expect(viewport.activeCompositionTitle, 'Nested Comp');
      expect(viewport.compositionWidth, 1280);
      expect(viewport.compositionHeight, 720);
      expect(timeline.activeCompositionId, 2);
      expect(timeline.layers.map((layer) => layer.name), ['Nested Paint']);
      expect(find.text('Root Paint'), findsNothing);
      expect(find.text('Nested Paint'), findsOneWidget);
      expect(
        find.byKey(const ValueKey('media-composition-active-2')),
        findsOneWidget,
      );
      expect(
        find.byKey(const ValueKey('media-composition-active-1')),
        findsNothing,
      );
    },
  );

  testWidgets('context menu can set non-root composition as root', (
    WidgetTester tester,
  ) async {
    final calls = <EngineSetDefaultCompositionCall>[];
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          projectSnapshot: _twoCompositionSnapshot(),
          defaultCompositionCalls: calls,
          timelineLayers: [
            _mediaLayer(compositionId: 1, id: 10, name: 'Root Paint'),
          ],
        ),
      ],
    );
    await _pumpMediaAndTimeline(tester, container);
    await container
        .read(timelinePanelControllerProvider.notifier)
        .refreshActiveCompositionLayers();
    await tester.pumpAndSettle();

    await tester.tap(
      find.byKey(const ValueKey('media-composition-row-2')),
      buttons: kSecondaryMouseButton,
      warnIfMissed: false,
    );
    await tester.pumpAndSettle();
    await tester.tap(find.text('Set As Render Root'));
    await tester.pumpAndSettle();

    expect(calls, hasLength(1));
    expect(calls.single.compositionId, 2);
    final snapshot = container.read(engineServiceProvider).projectSnapshot;
    expect(snapshot?.defaultCompositionId, 2);
    expect(snapshot?.activeCompositionId, 1);
    expect(
      find.byKey(const ValueKey('media-composition-active-1')),
      findsOneWidget,
    );
    expect(
      find.byKey(const ValueKey('media-composition-active-2')),
      findsNothing,
    );
    expect(
      container.read(timelinePanelControllerProvider).activeCompositionId,
      1,
    );
    expect(find.text('Root Paint'), findsOneWidget);
  });

  testWidgets('context menu deletes non-root composition only', (
    WidgetTester tester,
  ) async {
    final deleteCalls = <EngineDeleteCompositionCall>[];
    await _pumpMediaPanel(
      tester,
      snapshot: _twoCompositionSnapshot(),
      deleteCompositionCalls: deleteCalls,
    );

    await tester.tap(
      find.byKey(const ValueKey('media-composition-row-1')),
      buttons: kSecondaryMouseButton,
      warnIfMissed: false,
    );
    await tester.pumpAndSettle();

    final rootDelete = tester.widget<shadcn.MenuButton>(
      find.ancestor(
        of: find.text('Delete'),
        matching: find.byType(shadcn.MenuButton),
      ),
    );
    expect(rootDelete.enabled, isFalse);
    await tester.tapAt(const Offset(2, 2));
    await tester.pumpAndSettle();

    await tester.tap(
      find.byKey(const ValueKey('media-composition-row-2')),
      buttons: kSecondaryMouseButton,
      warnIfMissed: false,
    );
    await tester.pumpAndSettle();
    final nestedDelete = tester.widget<shadcn.MenuButton>(
      find.ancestor(
        of: find.text('Delete'),
        matching: find.byType(shadcn.MenuButton),
      ),
    );
    expect(nestedDelete.enabled, isTrue);

    await tester.tap(find.text('Delete'));
    await tester.pumpAndSettle();

    expect(deleteCalls, hasLength(1));
    expect(deleteCalls.single.compositionId, 2);
    expect(find.text('Nested Comp'), findsNothing);
    expect(find.text('Root Comp'), findsOneWidget);
  });

  testWidgets('row context menu opens composition settings', (
    WidgetTester tester,
  ) async {
    final updateCalls = <EngineUpdateCompositionSettingsCall>[];
    await _pumpMediaPanel(
      tester,
      snapshot: _twoCompositionSnapshot(),
      updateCompositionSettingsCalls: updateCalls,
    );

    await tester.tap(
      find.byKey(const ValueKey('media-composition-row-2')),
      buttons: kSecondaryMouseButton,
      warnIfMissed: false,
    );
    await tester.pumpAndSettle();

    expect(find.text('New Composition'), findsNothing);
    await tester.tap(find.text('Composition Settings...'));
    await tester.pumpAndSettle();

    expect(
      find.byKey(const ValueKey('media-composition-settings-2')),
      findsOneWidget,
    );
    await tester.enterText(
      find.descendant(
        of: find.byKey(const ValueKey('project-width-field')),
        matching: find.byType(EditableText),
      ),
      '1281',
    );
    await tester.pump();

    await tester.tap(find.byKey(const ValueKey('project-settings-submit')));
    await tester.pumpAndSettle();

    expect(updateCalls, hasLength(1));
    expect(updateCalls.single.compositionId, 2);
    expect(updateCalls.single.settings.width, 1281);
    expect(updateCalls.single.settings.durationFrames, 240);
  });

  testWidgets(
    'composition settings stays open while editing background color',
    (WidgetTester tester) async {
      await tester.binding.setSurfaceSize(const Size(900, 900));
      addTearDown(() => tester.binding.setSurfaceSize(null));

      final updateCalls = <EngineUpdateCompositionSettingsCall>[];
      await _pumpMediaPanel(
        tester,
        snapshot: _twoCompositionSnapshot(),
        updateCompositionSettingsCalls: updateCalls,
      );

      await tester.tap(
        find.byKey(const ValueKey('media-composition-row-2')),
        buttons: kSecondaryMouseButton,
        warnIfMissed: false,
      );
      await tester.pumpAndSettle();
      await tester.tap(find.text('Composition Settings...'));
      await tester.pumpAndSettle();

      await tester.tap(
        find.byKey(const ValueKey('project-background-color-swatch')),
      );
      await tester.pump();
      await tester.pump(const Duration(milliseconds: 200));

      expect(
        find.byKey(const ValueKey('media-composition-settings-2')),
        findsOneWidget,
      );
      expect(find.byType(ColorPickerPanel), findsOneWidget);

      final alphaInput = find.descendant(
        of: find.byKey(const Key('color-input-a')),
        matching: find.byType(shadcn.TextField),
      );
      await tester.tap(alphaInput);
      await tester.pump();
      await tester.enterText(alphaInput, '128');
      await tester.pump();

      expect(
        find.byKey(const ValueKey('media-composition-settings-2')),
        findsOneWidget,
      );
      expect(find.byType(ColorPickerPanel), findsOneWidget);
      expect(tester.takeException(), isNull);

      await tester.tap(find.byKey(const ValueKey('project-width-field')));
      await tester.pump();
      await tester.pump(const Duration(milliseconds: 200));

      expect(
        find.byKey(const ValueKey('media-composition-settings-2')),
        findsOneWidget,
      );
      expect(find.byType(ColorPickerPanel), findsNothing);

      await tester.tap(find.byKey(const ValueKey('project-settings-submit')));
      await tester.pumpAndSettle();

      expect(updateCalls, hasLength(1));
      expect(
        updateCalls.single.settings.backgroundA,
        closeTo(128 / 255.0, 0.001),
      );
    },
  );

  testWidgets(
    'empty media area context menu opens the create composition window',
    (WidgetTester tester) async {
      final createCalls = <EngineCreateCompositionCall>[];
      final updateCalls = <EngineUpdateCompositionSettingsCall>[];
      final activeCalls = <EngineSetActiveCompositionCall>[];
      final defaultCalls = <EngineSetDefaultCompositionCall>[];
      final container = ProviderContainer.test(
        overrides: [
          readyEngineServiceOverride(
            initialized: true,
            projectSnapshot: _twoCompositionSnapshot(),
            createCompositionCalls: createCalls,
            updateCompositionSettingsCalls: updateCalls,
            activeCompositionCalls: activeCalls,
            defaultCompositionCalls: defaultCalls,
          ),
        ],
      );
      await _pumpMediaPanelWithContainer(tester, container);

      await tester.tap(
        find.byKey(const ValueKey('media-composition-empty-area')),
        buttons: kSecondaryMouseButton,
        warnIfMissed: false,
      );
      await tester.pumpAndSettle();
      await tester.tap(find.text('New Composition'));
      await tester.pumpAndSettle();

      expect(
        container.read(projectStartupControllerProvider).activeWindow,
        ProjectWindowKind.createComposition,
      );
      expect(createCalls, isEmpty);
      expect(updateCalls, isEmpty);
      expect(activeCalls, isEmpty);
      expect(defaultCalls, isEmpty);

      final snapshot = container.read(engineServiceProvider).projectSnapshot;
      expect(snapshot?.defaultCompositionId, 1);
      expect(snapshot?.activeCompositionId, 1);
    },
  );

  testWidgets(
    'dropping non-root composition into timeline creates composition layer',
    (WidgetTester tester) async {
      final createLayerCalls = <EngineCreateCompositionLayerCall>[];
      final activeLayerCalls = <EngineSetActiveLayerCall>[];
      final container = ProviderContainer.test(
        overrides: [
          readyEngineServiceOverride(
            initialized: true,
            projectSnapshot: _twoCompositionSnapshot(),
            createCompositionLayerCalls: createLayerCalls,
            activeLayerCalls: activeLayerCalls,
          ),
        ],
      );
      await _pumpMediaAndTimeline(tester, container);

      final source = find.byKey(const ValueKey('media-composition-drag-2'));
      final target = find.byKey(const ValueKey('timeline-empty-layer-area'));
      await tester.drag(
        source,
        tester.getCenter(target) - tester.getCenter(source),
      );
      await tester.pumpAndSettle();

      expect(createLayerCalls, hasLength(1));
      expect(createLayerCalls.single.compositionId, 1);
      expect(createLayerCalls.single.sourceCompositionId, 2);
      expect(activeLayerCalls, hasLength(1));
      expect(activeLayerCalls.single.layerId, 100);
      expect(find.text('Composition Layer 100'), findsOneWidget);
    },
  );

  testWidgets(
    'dropping non-root composition onto an existing timeline row creates composition layer',
    (WidgetTester tester) async {
      final createLayerCalls = <EngineCreateCompositionLayerCall>[];
      final activeLayerCalls = <EngineSetActiveLayerCall>[];
      final container = ProviderContainer.test(
        overrides: [
          readyEngineServiceOverride(
            initialized: true,
            projectSnapshot: _twoCompositionSnapshot(),
            createCompositionLayerCalls: createLayerCalls,
            activeLayerCalls: activeLayerCalls,
            timelineLayers: [
              _mediaLayer(compositionId: 1, id: 10, name: 'Paint 1'),
              _mediaLayer(compositionId: 1, id: 11, name: 'Paint 2'),
            ],
          ),
        ],
      );
      await _pumpMediaAndTimeline(tester, container);

      final source = find.byKey(const ValueKey('media-composition-drag-2'));
      final target = find.byKey(const ValueKey('timeline-empty-layer-area'));
      await tester.drag(
        source,
        tester.getCenter(target) - tester.getCenter(source),
      );
      await tester.pumpAndSettle();

      expect(createLayerCalls, hasLength(1));
      expect(createLayerCalls.single.compositionId, 1);
      expect(createLayerCalls.single.sourceCompositionId, 2);
      expect(activeLayerCalls, hasLength(1));
      expect(activeLayerCalls.single.layerId, isNot(anyOf(10, 11)));
      final timeline = container.read(timelinePanelControllerProvider);
      expect(timeline.layers, hasLength(3));
      expect(
        timeline.layers.any((layer) => layer.sourceCompositionId == 2),
        isTrue,
      );
    },
  );

  testWidgets('media row hover does not rebuild media root or timeline rows', (
    WidgetTester tester,
  ) async {
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          projectSnapshot: _twoCompositionSnapshot(),
          timelineLayers: [
            _mediaLayer(compositionId: 1, id: 10, name: 'Root Paint'),
          ],
        ),
      ],
    );
    await _pumpMediaAndTimeline(tester, container);

    final row = find.byKey(const ValueKey('media-composition-row-2'));
    final gesture = await tester.createGesture(kind: PointerDeviceKind.mouse);
    final logs = await captureRebuildLogs(tester, () async {
      await gesture.addPointer(location: tester.getCenter(row));
      await tester.pump();
      await gesture.moveTo(
        tester.getCenter(find.byKey(const ValueKey('media-composition-row-1'))),
      );
    });
    await gesture.removePointer();

    expectNoRebuilds(logs, ['RightMediaPanel', 'TrackNamesPanel']);
  });

  testWidgets('composition drag hover does not shift timeline drop target', (
    WidgetTester tester,
  ) async {
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          projectSnapshot: _twoCompositionSnapshot(),
        ),
      ],
    );
    await _pumpMediaAndTimeline(tester, container);

    final source = find.byKey(const ValueKey('media-composition-drag-2'));
    final target = find.byKey(const ValueKey('timeline-empty-layer-area'));
    final before = tester.getRect(target);

    final gesture = await tester.startGesture(tester.getCenter(source));
    await tester.pump();
    await gesture.moveTo(tester.getCenter(target));
    await tester.pump();

    expect(tester.getRect(target), before);

    await gesture.up();
    await tester.pumpAndSettle();
  });
}

Future<void> _pumpMediaPanel(
  WidgetTester tester, {
  required EngineProjectSnapshot snapshot,
  List<EngineRenameCompositionCall>? renameCompositionCalls,
  List<EngineSetActiveCompositionCall>? activeCompositionCalls,
  List<EngineSetDefaultCompositionCall>? defaultCompositionCalls,
  List<EngineDeleteCompositionCall>? deleteCompositionCalls,
  List<EngineCreateCompositionCall>? createCompositionCalls,
  List<EngineUpdateCompositionSettingsCall>? updateCompositionSettingsCalls,
}) async {
  final container = ProviderContainer.test(
    overrides: [
      readyEngineServiceOverride(
        initialized: true,
        projectSnapshot: snapshot,
        renameCompositionCalls: renameCompositionCalls,
        activeCompositionCalls: activeCompositionCalls,
        defaultCompositionCalls: defaultCompositionCalls,
        deleteCompositionCalls: deleteCompositionCalls,
        createCompositionCalls: createCompositionCalls,
        updateCompositionSettingsCalls: updateCompositionSettingsCalls,
      ),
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
            width: 760,
            height: 420,
            child: Row(
              children: [
                SizedBox(width: 316, child: RightMediaPanel()),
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

EngineProjectSnapshot _twoCompositionSnapshot() {
  return const EngineProjectSnapshot(
    defaultCompositionId: 1,
    activeCompositionId: 1,
    compositions: [
      EngineCompositionSnapshot(
        id: 1,
        name: 'Root Comp',
        width: 1920,
        height: 1080,
        fpsNumerator: 60,
        fpsDenominator: 1,
        durationFrames: 600,
        backgroundR: 1.0,
        backgroundG: 1.0,
        backgroundB: 1.0,
        backgroundA: 1.0,
      ),
      EngineCompositionSnapshot(
        id: 2,
        name: 'Nested Comp',
        width: 1280,
        height: 720,
        fpsNumerator: 24,
        fpsDenominator: 1,
        durationFrames: 240,
        backgroundR: 0.0,
        backgroundG: 0.0,
        backgroundB: 0.0,
        backgroundA: 1.0,
      ),
    ],
  );
}

EngineFrameLibrarySnapshot _libraryWithUnusedFrame() {
  const frame = EngineFrameLibraryFrame(
    payloadId: 77,
    ordinal: 0,
    displayName: '0000',
    references: [],
  );
  return const EngineFrameLibrarySnapshot(
    frames: [frame],
    framesByPayloadId: {77: frame},
    sharedFrames: [],
    unusedFrames: [frame],
    layerFolders: [],
  );
}

EngineLayerSnapshot _mediaLayer({
  required int compositionId,
  required int id,
  required String name,
}) {
  return EngineLayerSnapshot(
    compositionId: compositionId,
    id: id,
    order: 0,
    kind: EngineLayerKind.raster,
    name: name,
    visible: true,
    locked: false,
    fxCount: 0,
    sourceCompositionId: 0,
  );
}

EngineRasterLayerTimelineSnapshot _mediaTimeline({
  required int compositionId,
  required int layerId,
  int payloadId = 10,
}) {
  return EngineRasterLayerTimelineSnapshot(
    compositionId: compositionId,
    layerId: layerId,
    creationMode: EngineExposureCreationMode.holdUntilNext,
    fixedExposureLength: 2,
    preBehavior: EnginePrePostBehavior.none,
    postBehavior: EnginePrePostBehavior.none,
    exposures: [
      EngineExposureSpanSnapshot(
        compositionId: compositionId,
        layerId: layerId,
        start: 0,
        length: 24,
        drawingId: payloadId,
        isBlank: false,
      ),
    ],
  );
}
