import 'dart:ui';

import 'package:animation_app/features/editor_shell/application/editor_dock_controller.dart';
import 'package:animation_app/features/editor_shell/domain/editor_dock_models.dart';
import 'package:animation_app/features/editor_shell/presentation/docked_editor_layout.dart';
import 'package:animation_app/features/right_panel/presentation/right_fx_panel.dart';
import 'package:animation_app/features/right_panel/presentation/right_layer_properties_panel.dart';
import 'package:animation_app/features/right_panel/presentation/right_media_panel.dart';
import 'package:animation_app/features/right_panel/presentation/right_sidebar.dart';
import 'package:animation_app/features/timeline/presentation/timeline_panel.dart';
import 'package:animation_app/features/toolbar/presentation/toolbar.dart';
import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/features/viewport/domain/viewport_panel_state.dart';
import 'package:animation_app/features/viewport/presentation/viewport_panel.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:docking/docking.dart';
import 'package:flutter/widgets.dart' show HitTestBehavior, Listener, ValueKey;
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';

import '../../../test_helpers/app_harness.dart';

void main() {
  test('reset layout increments revision even when all panels visible', () {
    final container = ProviderContainer(
      overrides: [readyEngineServiceOverride()],
    );
    addTearDown(container.dispose);

    final controller = container.read(editorDockControllerProvider.notifier);
    final before = container.read(editorDockControllerProvider);

    controller.resetLayout();

    final after = container.read(editorDockControllerProvider);
    expect(after.toolsVisible, isTrue);
    expect(after.propertiesVisible, isTrue);
    expect(after.layoutRevision, before.layoutRevision + 1);
  });

  test('redocking preserves editor split sizes', () {
    final layout = buildDockingLayout(
      const EditorDockState.initial(),
      ViewportPanelState.initial(),
    );

    _expectDefaultSplitSizes(layout);

    final properties = layout.findDockingItem(EditorDockPanelId.properties)!;
    final rightTabs = layout.findDockingArea('right-panel-tabs') as DockingTabs;
    layout.moveItem(
      draggedItem: properties,
      targetArea: rightTabs,
      dropIndex: 0,
    );

    _expectDefaultSplitSizes(layout);
  });

  testWidgets('docked editor shell shows all panels by default', (
    tester,
  ) async {
    await tester.binding.setSurfaceSize(const Size(1920, 1080));
    addTearDown(() => tester.binding.setSurfaceSize(null));

    await pumpAnimationApp(tester);

    expect(find.byType(Toolbar), findsOneWidget);
    expect(find.byType(ViewportPanel), findsOneWidget);
    expect(find.byType(RightSidebar), findsOneWidget);
    expect(find.byType(RightLayerPropertiesPanel), findsOneWidget);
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

  testWidgets('docked editor shell consumes empty-surface pointer hits', (
    tester,
  ) async {
    await pumpAnimationApp(tester);

    final hitSurface = tester.widget<Listener>(
      find.byKey(const ValueKey('docked-editor-hit-surface')),
    );

    expect(hitSurface.behavior, HitTestBehavior.opaque);
  });

  testWidgets('docked editor shell hides panels when toggled', (tester) async {
    final container = ProviderContainer(
      overrides: [readyEngineServiceOverride()],
    );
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
    container
        .read(editorDockControllerProvider.notifier)
        .setPanelVisible(EditorDockPanelId.layerProperties, false);
    await tester.pumpAndSettle();

    expect(find.byType(Toolbar), findsNothing);
    expect(find.byType(TimelinePanel), findsNothing);
    expect(find.byType(ViewportPanel), findsOneWidget);
    expect(find.byType(RightSidebar), findsOneWidget);
    expect(find.byType(RightLayerPropertiesPanel), findsNothing);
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
    expect(find.byType(RightLayerPropertiesPanel), findsOneWidget);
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

  testWidgets('viewport dock shows active snapshot composition only', (
    tester,
  ) async {
    await tester.binding.setSurfaceSize(const Size(1920, 1080));
    addTearDown(() => tester.binding.setSurfaceSize(null));

    final container = ProviderContainer(
      overrides: [readyEngineServiceOverride()],
    );
    addTearDown(container.dispose);

    await pumpAnimationApp(tester, container: container);

    container
        .read(viewportPanelControllerProvider.notifier)
        .applyProjectSnapshot(
          const EngineProjectSnapshot(
            defaultCompositionId: 1,
            activeCompositionId: 2,
            compositions: [
              EngineCompositionSnapshot(
                id: 1,
                name: 'Composition 1',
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
                name: 'Precomp A',
                width: 640,
                height: 360,
                fpsNumerator: 24,
                fpsDenominator: 1,
                durationFrames: 120,
                backgroundR: 0.0,
                backgroundG: 0.0,
                backgroundB: 0.0,
                backgroundA: 1.0,
              ),
            ],
          ),
        );
    await tester.pumpAndSettle();

    expect(find.text('Precomp A'), findsOneWidget);
    expect(find.text('Composition 1'), findsNothing);
    expect(find.byType(ViewportPanel), findsOneWidget);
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

void _expectDefaultSplitSizes(DockingLayout layout) {
  final root = layout.root! as DockingColumn;
  expect(root.childAt(1).size, AppDims.timelinePanelHeight);
  expect(root.controller.getArea(1).size, AppDims.timelinePanelHeight);

  final topRow = root.childAt(0) as DockingRow;
  expect(topRow.childAt(0).size, AppDims.toolbarWidth);
  expect(topRow.controller.getArea(0).size, AppDims.toolbarWidth);
  expect(topRow.childAt(1).size, isNull);
  expect(topRow.controller.getArea(1).size, isNull);
  expect(topRow.childAt(2).size, AppDims.rightPanelSidebarWidth);
  expect(topRow.controller.getArea(2).size, AppDims.rightPanelSidebarWidth);

  final rightColumn = topRow.childAt(2) as DockingColumn;
  expect(rightColumn.childAt(1).size, 260);
  expect(rightColumn.controller.getArea(1).size, 260);
}
