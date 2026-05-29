import 'dart:ui';

import 'package:animation_app/app.dart';
import 'package:animation_app/features/editor_shell/application/editor_color_coordinator.dart';
import 'package:animation_app/features/editor_shell/application/editor_tool_coordinator.dart';
import 'package:animation_app/features/editor_shell/application/top_menu_controller.dart';
import 'package:animation_app/features/editor_shell/domain/top_menu_models.dart';
import 'package:animation_app/features/toolbar/domain/color_state.dart';
import 'package:animation_app/features/toolbar/domain/editor_color.dart';
import 'package:animation_app/features/toolbar/domain/toolbar_models.dart';
import 'package:animation_app/features/toolbar/presentation/toolbar.dart';
import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/features/viewport/domain/viewport_transform_tool.dart';
import 'package:animation_app/shared/ui/app_icon_button.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

import '../../../test_helpers/app_harness.dart';
import '../../../test_helpers/rebuild_log.dart';

void main() {
  Future<ProviderContainer> pumpEditor(WidgetTester tester) async {
    tester.view.devicePixelRatio = 1.0;
    tester.view.physicalSize = const Size(1920, 1000);
    addTearDown(tester.view.resetPhysicalSize);
    addTearDown(tester.view.resetDevicePixelRatio);

    final container = ProviderContainer.test(
      overrides: [readyEngineServiceOverride()],
    );
    addTearDown(container.dispose);
    await tester.pumpWidget(
      UncontrolledProviderScope(
        container: container,
        child: const AnimationApp(),
      ),
    );
    await tester.pumpAndSettle();
    return container;
  }

  Future<void> selectBrushTool(
    WidgetTester tester,
    ProviderContainer container,
  ) async {
    await container
        .read(editorToolCoordinatorProvider)
        .selectTool(ToolId.brush);
    await tester.pumpAndSettle();
  }

  Future<void> selectTransformTool(
    WidgetTester tester,
    ProviderContainer container,
  ) async {
    await container
        .read(editorToolCoordinatorProvider)
        .selectTool(ToolId.transform);
    await tester.pumpAndSettle();
  }

  Future<void> scrollToColorSection(WidgetTester tester) async {
    await tester.scrollUntilVisible(
      find.byKey(const Key('brush-section-color-mix')),
      220,
      scrollable: find
          .descendant(
            of: find.byKey(const ValueKey('brush-properties-scroll-view')),
            matching: find.byType(Scrollable),
          )
          .first,
    );
    await tester.pumpAndSettle();
  }

  Future<void> scrollToTipShapeSection(WidgetTester tester) async {
    await tester.scrollUntilVisible(
      find.byKey(const Key('brush-section-tip-shape')),
      220,
      scrollable: find
          .descendant(
            of: find.byKey(const ValueKey('brush-properties-scroll-view')),
            matching: find.byType(Scrollable),
          )
          .first,
    );
    await tester.pumpAndSettle();
  }

  testWidgets('toolbar hover does not rebuild properties panel', (
    tester,
  ) async {
    final container = await pumpEditor(tester);
    await selectBrushTool(tester, container);

    final toolButtons = find.descendant(
      of: find.byType(Toolbar),
      matching: find.byType(AppIconButton),
    );
    final gesture = await tester.createGesture(kind: PointerDeviceKind.mouse);

    final logs = await captureRebuildLogs(tester, () async {
      await gesture.addPointer(location: tester.getCenter(toolButtons.first));
      await tester.pump();
      await gesture.moveTo(tester.getCenter(toolButtons.at(1)));
      await tester.pump();
      await gesture.moveTo(tester.getCenter(toolButtons.at(2)));
    });
    await gesture.removePointer();

    expectNoRebuilds(logs, ['RightSidebar', 'BrushPropertiesPanel']);
  });

  testWidgets('color picker drag keeps editor chrome out of provider churn', (
    tester,
  ) async {
    final container = await pumpEditor(tester);
    await selectBrushTool(tester, container);
    await tester.ensureVisible(
      find.byKey(const Key('toolbar-primary-color-swatch')),
    );
    await tester.pumpAndSettle();
    await tester.tap(find.byKey(const Key('toolbar-primary-color-swatch')));
    await tester.pump(const Duration(milliseconds: 300));

    final slider = find.byType(HSVColorSlider).first;
    final sliderWidget = tester.widget<HSVColorSlider>(slider);

    final logs = await captureRebuildLogs(tester, () async {
      sliderWidget.onChanging?.call(
        sliderWidget.value.withSaturation(0.5).withValue(0.5),
      );
    });
    await tester.pump(const Duration(milliseconds: 300));

    expect(rebuildCount(logs, 'ColorPickerPanel'), greaterThan(0));
    expectNoRebuilds(logs, [
      'Toolbar',
      'ToolbarToolGrid',
      'ToolbarColorSection',
      'ToolbarLastUsedGrid',
      'RightSidebar',
      'BrushPropertiesPanel',
    ]);
  });

  testWidgets('primary color commit does not rebuild whole properties panel', (
    tester,
  ) async {
    final container = await pumpEditor(tester);
    await selectBrushTool(tester, container);
    await scrollToColorSection(tester);

    final logs = await captureRebuildLogs(tester, () async {
      await container
          .read(editorColorCoordinatorProvider)
          .commitToolbarSlotColor(
            ColorSlot.primary,
            const EditorColor(0xFF445566),
            commit: true,
          );
    });

    expectNoRebuilds(logs, [
      'Toolbar',
      'ToolbarToolGrid',
      'RightSidebar',
      'BrushPropertiesPanel',
      'BrushSection-[<\'brush-section-color-mix\'>]',
    ]);
    expect(rebuildCount(logs, 'ToolbarColorSection'), 1);
    expect(rebuildCount(logs, 'ToolbarLastUsedGrid'), 1);
  });

  testWidgets('curve point drag keeps brush section out of provider churn', (
    tester,
  ) async {
    final container = await pumpEditor(tester);
    await selectBrushTool(tester, container);
    await scrollToTipShapeSection(tester);

    final curve = find.byKey(const Key('brush-size-curve'));
    expect(curve, findsOneWidget);
    await tester.tapAt(tester.getCenter(curve));
    await tester.pumpAndSettle();

    final gesture = await tester.startGesture(tester.getCenter(curve));

    final logs = await captureRebuildLogs(tester, () async {
      await gesture.moveBy(const Offset(32, -16));
    });
    await gesture.up();
    await tester.pumpAndSettle();

    expectNoRebuilds(logs, [
      'RightSidebar',
      'BrushPropertiesPanel',
      'BrushSection-[<\'brush-section-tip-shape\'>]',
      '_TipShapeBrushSection',
      'BrushParameterField',
    ]);
  });

  testWidgets('top menu new layer action leaves unrelated chrome clean', (
    tester,
  ) async {
    final container = await pumpEditor(tester);

    final logs = await captureRebuildLogs(tester, () async {
      await container
          .read(topMenuControllerProvider)
          .run(TopMenuActionId.newLayer);
    });

    expectNoRebuilds(logs, [
      'TopPanel',
      'Toolbar',
      'RightSidebar',
      'ViewportPanel',
    ]);
  });

  testWidgets(
    'transform mode updates keep non-viewport chrome out of rebuild churn',
    (tester) async {
      final container = await pumpEditor(tester);
      await selectTransformTool(tester, container);

      final logs = await captureRebuildLogs(tester, () async {
        container
            .read(viewportPanelControllerProvider.notifier)
            .setTransformMode(ViewportTransformMode.rotate);
      });

      expectNoRebuilds(logs, ['Toolbar', 'RightSidebar', 'TopPanel']);
    },
  );

  testWidgets(
    'transform control toggles keep non-viewport chrome out of rebuild churn',
    (tester) async {
      final container = await pumpEditor(tester);
      await selectTransformTool(tester, container);

      final logs = await captureRebuildLogs(tester, () async {
        final controller = container.read(
          viewportPanelControllerProvider.notifier,
        );
        controller.setTransformBoundsPolicy(
          ViewportTransformBoundsPolicy.contentBounds,
        );
        controller.setTransformSpace(ViewportTransformSpace.world);
        controller.toggleTransformSnapEnabled();
        controller.toggleTransformPivotCompensation();
      });

      expectNoRebuilds(logs, ['Toolbar', 'RightSidebar', 'TopPanel']);
    },
  );
}
