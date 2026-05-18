import 'package:animation_app/features/right_panel/presentation/right_media_panel.dart';
import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/features/viewport/presentation/viewport_panel.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/theme/editor_component_themes.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' as shadcn;
import '../../../test_helpers/app_harness.dart';

void main() {
  testWidgets('viewport panel renders texture host region', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(tester);

    expect(find.byType(ViewportPanel), findsOneWidget);
    expect(
      find.byKey(const ValueKey('viewport-input-listener-1')),
      findsOneWidget,
    );
  });

  testWidgets('viewport panel consumes empty-surface pointer hits', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(tester);

    final listener = tester.widget<Listener>(
      find.byKey(const ValueKey('viewport-input-listener-1')),
    );

    expect(listener.behavior, HitTestBehavior.opaque);
  });

  testWidgets(
    'no-project viewport shows startup actions without overlay card',
    (WidgetTester tester) async {
      await pumpAnimationApp(tester, projectReady: false, initialized: true);

      expect(
        find.byKey(const ValueKey('viewport-empty-project-actions')),
        findsOneWidget,
      );
      expect(find.text('Open Project'), findsOneWidget);
      expect(find.text('New Project'), findsOneWidget);
      expect(find.text('New Project from footage'), findsOneWidget);
      expect(
        find.byKey(const ValueKey('project-startup-overlay')),
        findsNothing,
      );
    },
  );

  testWidgets('new project viewport action opens floating project window', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(tester, projectReady: false, initialized: true);

    await tester.tap(find.byKey(const ValueKey('viewport-new-project')));
    await tester.pumpAndSettle();

    expect(
      find.byKey(const ValueKey('project-floating-window')),
      findsOneWidget,
    );
    expect(find.text('New Project'), findsWidgets);
    expect(find.text('Create Project'), findsOneWidget);
  });

  testWidgets('project window can be dragged as floating window', (
    WidgetTester tester,
  ) async {
    await tester.binding.setSurfaceSize(const Size(1200, 800));
    addTearDown(() => tester.binding.setSurfaceSize(null));

    await pumpAnimationApp(tester, projectReady: false, initialized: true);

    await tester.tap(find.byKey(const ValueKey('viewport-new-project')));
    await tester.pumpAndSettle();

    final surface = find.byKey(
      const ValueKey('project-floating-window-surface'),
    );
    final surfaceBefore = tester.getTopLeft(surface);
    final titleBar = find.byKey(
      const ValueKey('project-floating-window-titlebar'),
    );

    await tester.drag(titleBar, const Offset(-30, -20));
    await tester.pump();

    final surfaceAfter = tester.getTopLeft(surface);
    expect(surfaceAfter.dx, lessThan(surfaceBefore.dx));
    expect(surfaceAfter.dy, lessThan(surfaceBefore.dy));
  });

  testWidgets('disabled footage action does not open project window', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(tester, projectReady: false, initialized: true);

    await tester.tap(
      find.byKey(const ValueKey('viewport-new-project-from-footage')),
      warnIfMissed: false,
    );
    await tester.pumpAndSettle();

    expect(find.byKey(const ValueKey('project-floating-window')), findsNothing);
  });

  testWidgets('zoomed-in viewport does not request oversized native texture', (
    WidgetTester tester,
  ) async {
    await tester.binding.setSurfaceSize(const Size(1400, 900));
    addTearDown(() => tester.binding.setSurfaceSize(null));

    final resizeCalls = <EngineResizeCall>[];
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(initialized: true, resizeCalls: resizeCalls),
      ],
    );
    addTearDown(container.dispose);

    await pumpAnimationApp(tester, container: container);
    resizeCalls.clear();

    final viewportSize = tester.getSize(find.byType(ViewportPanel));
    container
        .read(viewportPanelControllerProvider.notifier)
        .zoomAt(
          anchor: Offset(viewportSize.width * 0.5, viewportSize.height * 0.5),
          viewportSize: viewportSize,
          zoomFactor: 1000.0,
        );
    await tester.pump();
    await tester.pump();

    expect(resizeCalls, isNotEmpty);
    expect(
      resizeCalls.any((call) => call.width > 1920 || call.height > 1080),
      isFalse,
    );
    expect(resizeCalls.last.width, 1920);
    expect(resizeCalls.last.height, 1080);
  });

  testWidgets('dropping non-root composition into viewport creates layer', (
    WidgetTester tester,
  ) async {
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
    addTearDown(container.dispose);
    await _pumpMediaAndViewport(tester, container);

    final source = find.byKey(const ValueKey('media-composition-drag-2'));
    final target = find.byKey(const ValueKey('viewport-input-listener-1'));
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
  });
}

Future<void> _pumpMediaAndViewport(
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
            width: 920,
            height: 420,
            child: Row(
              children: [
                SizedBox(width: 340, child: RightMediaPanel()),
                Expanded(child: ViewportPanel()),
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
