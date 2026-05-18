import 'package:animation_app/features/right_panel/presentation/right_media_panel.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/theme/editor_component_themes.dart';
import 'package:flutter/gestures.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' as shadcn;

import '../../../test_helpers/app_harness.dart';

void main() {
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

  testWidgets('context menu can set non-root composition as root', (
    WidgetTester tester,
  ) async {
    final calls = <EngineSetDefaultCompositionCall>[];
    await _pumpMediaPanel(
      tester,
      snapshot: _twoCompositionSnapshot(),
      defaultCompositionCalls: calls,
    );

    await tester.tap(
      find.byKey(const ValueKey('media-composition-row-2')),
      buttons: kSecondaryMouseButton,
      warnIfMissed: false,
    );
    await tester.pumpAndSettle();
    await tester.tap(find.text('Set As Root'));
    await tester.pumpAndSettle();

    expect(calls, hasLength(1));
    expect(calls.single.compositionId, 2);
  });

  testWidgets(
    'context menu creates new composition without opening or rooting it',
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
        find.byKey(const ValueKey('media-composition-row-1')),
        buttons: kSecondaryMouseButton,
        warnIfMissed: false,
      );
      await tester.pumpAndSettle();
      await tester.tap(find.text('New Composition'));
      await tester.pumpAndSettle();

      expect(createCalls, hasLength(1));
      expect(createCalls.single.width, 1920);
      expect(createCalls.single.height, 1080);
      expect(updateCalls, hasLength(1));
      expect(updateCalls.single.compositionId, 3);
      expect(activeCalls, isEmpty);
      expect(defaultCalls, isEmpty);
      expect(find.text('Composition 3'), findsOneWidget);

      final snapshot = container.read(engineServiceProvider).projectSnapshot;
      expect(snapshot?.defaultCompositionId, 1);
      expect(snapshot?.activeCompositionId, 1);
    },
  );
}

Future<void> _pumpMediaPanel(
  WidgetTester tester, {
  required EngineProjectSnapshot snapshot,
  List<EngineRenameCompositionCall>? renameCompositionCalls,
  List<EngineSetActiveCompositionCall>? activeCompositionCalls,
  List<EngineSetDefaultCompositionCall>? defaultCompositionCalls,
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
