import 'dart:ui';

import 'package:animation_app/features/editor_shell/application/editor_dock_controller.dart';
import 'package:animation_app/features/editor_shell/domain/editor_dock_models.dart';
import 'package:animation_app/features/right_panel/presentation/right_fx_panel.dart';
import 'package:animation_app/features/right_panel/presentation/right_media_panel.dart';
import 'package:animation_app/features/right_panel/presentation/right_sidebar.dart';
import 'package:animation_app/features/timeline/presentation/timeline_panel.dart';
import 'package:animation_app/features/toolbar/presentation/toolbar.dart';
import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/features/viewport/presentation/viewport_panel.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter/foundation.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';

import '../../../test_helpers/app_harness.dart';

void main() {
  testWidgets('docked editor shell shows all panels by default', (
    tester,
  ) async {
    await tester.binding.setSurfaceSize(const Size(1920, 1080));
    addTearDown(() => tester.binding.setSurfaceSize(null));

    await pumpAnimationApp(tester);

    expect(find.byType(Toolbar), findsOneWidget);
    expect(find.byType(ViewportPanel), findsOneWidget);
    expect(find.byType(RightSidebar), findsOneWidget);
    expect(find.byType(RightMediaPanel), findsNothing);
    expect(find.byType(RightFxPanel), findsNothing);
    expect(find.byType(TimelinePanel), findsOneWidget);
    expect(find.text('Composition 1'), findsOneWidget);
    expect(find.text('Viewport'), findsNothing);
    expect(
      find.byKey(const ValueKey('right-dock-label-properties')),
      findsOneWidget,
    );
    expect(find.byKey(const ValueKey('right-dock-label-media')), findsNothing);
    expect(
      find.byKey(const ValueKey('right-dock-label-effects')),
      findsNothing,
    );
  });

  testWidgets('docked editor shell hides panels when toggled', (tester) async {
    final container = ProviderContainer();
    addTearDown(container.dispose);

    await pumpAnimationApp(tester, container: container);

    container
        .read(editorDockControllerProvider.notifier)
        .setPanelVisible(EditorDockPanelId.tools, false);
    container
        .read(editorDockControllerProvider.notifier)
        .setPanelVisible(EditorDockPanelId.timeline, false);
    container
        .read(editorDockControllerProvider.notifier)
        .setPanelVisible(EditorDockPanelId.media, false);
    container
        .read(editorDockControllerProvider.notifier)
        .setPanelVisible(EditorDockPanelId.effects, false);
    await tester.pumpAndSettle();

    expect(find.byType(Toolbar), findsNothing);
    expect(find.byType(TimelinePanel), findsNothing);
    expect(find.byType(ViewportPanel), findsOneWidget);
    expect(find.byType(RightSidebar), findsOneWidget);
    expect(find.byType(RightMediaPanel), findsNothing);
    expect(find.byType(RightFxPanel), findsNothing);
    expect(
      find.byKey(const ValueKey('right-dock-label-properties')),
      findsOneWidget,
    );
    expect(find.byKey(const ValueKey('right-dock-label-media')), findsNothing);
    expect(
      find.byKey(const ValueKey('right-dock-label-effects')),
      findsNothing,
    );
  });

  testWidgets('docked editor shell keeps fixed panel chrome sizes', (
    tester,
  ) async {
    await tester.binding.setSurfaceSize(const Size(1800, 1000));
    addTearDown(() => tester.binding.setSurfaceSize(null));

    await pumpAnimationApp(tester);

    expect(tester.getSize(find.byType(Toolbar)).width, AppDims.toolbarWidth);
    expect(
      tester.getSize(find.byType(RightSidebar)).width,
      AppDims.rightPanelSidebarWidth,
    );
    final timelineHeight = tester.getSize(find.byType(TimelinePanel)).height;
    expect(timelineHeight, lessThanOrEqualTo(AppDims.timelinePanelHeight));
    expect(timelineHeight, greaterThan(220));
  });

  testWidgets('toolbar does not exceed 150 on maximized windows', (
    tester,
  ) async {
    await tester.binding.setSurfaceSize(const Size(3200, 1800));
    addTearDown(() => tester.binding.setSurfaceSize(null));

    await pumpAnimationApp(tester);

    expect(tester.getSize(find.byType(Toolbar)).width, AppDims.toolbarWidth);
  });

  testWidgets('viewport window title follows active composition', (
    tester,
  ) async {
    await tester.binding.setSurfaceSize(const Size(1920, 1080));
    addTearDown(() => tester.binding.setSurfaceSize(null));

    final container = ProviderContainer();
    addTearDown(container.dispose);

    await pumpAnimationApp(tester, container: container);

    final viewportController = container.read(
      viewportPanelControllerProvider.notifier,
    );
    viewportController.addComposition('Precomp A');
    await tester.pumpAndSettle();

    expect(find.text('Precomp A'), findsOneWidget);
    expect(find.text('Composition 1'), findsNothing);
  });

  testWidgets('right dock tabs show squash labels only for active tab', (
    tester,
  ) async {
    await pumpAnimationApp(tester);

    expect(
      find.byKey(const ValueKey('right-dock-label-properties')),
      findsOneWidget,
    );
    expect(find.byKey(const ValueKey('right-dock-label-media')), findsNothing);
    expect(
      find.byKey(const ValueKey('right-dock-label-effects')),
      findsNothing,
    );

    await tester.tap(
      find.byKey(const ValueKey('right-dock-tab-content-media')),
    );
    await tester.pumpAndSettle();

    expect(
      find.byKey(const ValueKey('right-dock-label-properties')),
      findsNothing,
    );
    expect(
      find.byKey(const ValueKey('right-dock-label-media')),
      findsOneWidget,
    );
    expect(find.byType(RightMediaPanel), findsOneWidget);
  });
}
