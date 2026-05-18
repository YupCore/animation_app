import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/features/viewport/presentation/viewport_panel.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';
import '../../../test_helpers/app_harness.dart';

void main() {
  testWidgets('viewport panel renders texture host region', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(tester);

    expect(find.byType(ViewportPanel), findsOneWidget);
    expect(
      find.byKey(const ValueKey('viewport-input-listener-comp-1')),
      findsOneWidget,
    );
  });

  testWidgets('viewport panel consumes empty-surface pointer hits', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(tester);

    final listener = tester.widget<Listener>(
      find.byKey(const ValueKey('viewport-input-listener-comp-1')),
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

  testWidgets(
    'viewport panel keeps separate texture widgets per composition tab',
    (WidgetTester tester) async {
      final container = ProviderContainer.test(
        overrides: [readyEngineServiceOverride(initialized: true)],
      );
      addTearDown(container.dispose);

      await pumpAnimationApp(tester, container: container);
      container
          .read(viewportPanelControllerProvider.notifier)
          .addComposition('Composition 2');
      container
          .read(viewportPanelControllerProvider.notifier)
          .setViewportTexture(
            compositionId: 'comp-1',
            texture: const EngineViewportTexture(
              textureId: 21,
              nativeViewportId: 201,
              compositionId: 1,
              requestedFrame: 0,
              outputWidth: 960,
              outputHeight: 540,
            ),
          );
      container
          .read(viewportPanelControllerProvider.notifier)
          .setViewportTexture(
            compositionId: 'comp-2',
            texture: const EngineViewportTexture(
              textureId: 22,
              nativeViewportId: 202,
              compositionId: 2,
              requestedFrame: 0,
              outputWidth: 960,
              outputHeight: 540,
            ),
          );
      await tester.pump();
      await tester.pumpAndSettle();

      expect(find.byType(ViewportPanel, skipOffstage: false), findsNWidgets(2));
      final textureFinder = find.byType(Texture, skipOffstage: false);
      expect(textureFinder, findsNWidgets(2));

      final textureIds = tester
          .widgetList<Texture>(textureFinder)
          .map((texture) => texture.textureId)
          .toList();
      expect(textureIds.toSet().length, 2);

      container
          .read(viewportPanelControllerProvider.notifier)
          .setActiveComposition('comp-1');
      await tester.pump();

      final textureIdsAfterTabSwitch = tester
          .widgetList<Texture>(textureFinder)
          .map((texture) => texture.textureId)
          .toList();
      expect(textureIdsAfterTabSwitch, textureIds);
    },
  );
}
