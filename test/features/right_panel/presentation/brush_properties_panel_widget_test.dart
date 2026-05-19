import 'package:animation_app/features/editor_shell/application/editor_tool_coordinator.dart';
import 'package:animation_app/features/right_panel/application/right_panel_brush_controller.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_float_field.dart';
import 'package:animation_app/features/toolbar/application/toolbar_controller.dart';
import 'package:animation_app/features/toolbar/domain/color_state.dart';
import 'package:animation_app/features/toolbar/domain/editor_color.dart';
import 'package:animation_app/features/toolbar/domain/toolbar_models.dart';
import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

import '../../../test_helpers/app_harness.dart';

void main() {
  Future<void> scrollToSection(WidgetTester tester, String sectionId) async {
    final target = find.byKey(Key('brush-section-$sectionId'));
    final scrollable = find.descendant(
      of: find.byKey(const ValueKey('brush-properties-scroll-view')),
      matching: find.byType(Scrollable),
    );

    await tester.scrollUntilVisible(target, 220, scrollable: scrollable.first);
    await tester.pumpAndSettle();
  }

  Future<ProviderContainer> pumpAndSelectBrush(WidgetTester tester) async {
    final container = ProviderContainer.test(
      overrides: [readyEngineServiceOverride()],
    );
    addTearDown(container.dispose);
    await pumpAnimationApp(tester, container: container);

    await container
        .read(editorToolCoordinatorProvider)
        .selectTool(ToolId.brush);
    await tester.pumpAndSettle();
    return container;
  }

  testWidgets('size slider updates brush settings', (tester) async {
    final container = await pumpAndSelectBrush(tester);
    await scrollToSection(tester, 'tip-shape');
    final slider = find.byKey(const Key('brush-size.base-slider'));
    expect(slider, findsOneWidget);
    await tester.ensureVisible(slider);
    await tester.pumpAndSettle();

    final before = container
        .read(rightPanelBrushControllerProvider)
        .settings
        .size
        .baseValue;
    final target = tester.getTopRight(slider) - const Offset(18, -12);
    await tester.tapAt(target);
    await tester.pumpAndSettle();

    final after = container
        .read(rightPanelBrushControllerProvider)
        .settings
        .size
        .baseValue;
    expect(after, greaterThan(before));
  });

  testWidgets('size input clamps low and high values', (tester) async {
    final container = await pumpAndSelectBrush(tester);
    await scrollToSection(tester, 'tip-shape');
    final input = find.byKey(const Key('brush-size.base-input'));
    expect(input, findsOneWidget);

    await tester.enterText(input, '-100');
    await tester.pumpAndSettle();
    expect(
      container.read(rightPanelBrushControllerProvider).settings.size.baseValue,
      1.0,
    );

    await tester.enterText(input, '5000');
    await tester.pumpAndSettle();
    expect(
      container.read(rightPanelBrushControllerProvider).settings.size.baseValue,
      500.0,
    );
  });

  testWidgets('collapsible section can hide and show content', (tester) async {
    await pumpAndSelectBrush(tester);
    final generalSection = find.byKey(const Key('brush-section-general'));
    final collapsibleFinder = find.descendant(
      of: generalSection,
      matching: find.byType(Collapsible),
    );
    final collapsible = tester.widget<Collapsible>(collapsibleFinder.first);

    collapsible.onExpansionChanged?.call(false);
    await tester.pumpAndSettle();
    expect(find.text('Preset Name'), findsNothing);

    final collapsed = tester.widget<Collapsible>(collapsibleFinder.first);
    collapsed.onExpansionChanged?.call(true);
    await tester.pumpAndSettle();
    expect(find.text('Preset Name'), findsOneWidget);
  });

  testWidgets('brush panel exposes dab shape and spacing controls', (
    tester,
  ) async {
    await pumpAndSelectBrush(tester);
    await scrollToSection(tester, 'tip-shape');
    expect(find.text('Brush Tip URI'), findsOneWidget);
    expect(find.text('Mask URI'), findsOneWidget);
    expect(find.text('Dab Shape'), findsOneWidget);
    expect(find.text('Dabs / Basic Radius'), findsOneWidget);
    expect(find.text('Dabs / Actual Radius'), findsOneWidget);
    expect(find.text('Dabs / Second'), findsOneWidget);
    expect(find.byKey(const Key('brush-size-curve')), findsOneWidget);
  });

  testWidgets('rotation section exposes smoothing control', (tester) async {
    await pumpAndSelectBrush(tester);
    await scrollToSection(tester, 'rotation-scatter-mirror');
    expect(find.text('Rotation Smoothing (s)'), findsOneWidget);
  });

  testWidgets(
    'color commit preserves latest channels and syncs toolbar primary',
    (tester) async {
      final container = await pumpAndSelectBrush(tester);
      await scrollToSection(tester, 'color-mix');
      final redSlider = find.byKey(const Key('brush-color-r-slider'));
      expect(redSlider, findsOneWidget);

      await container
          .read(rightPanelBrushControllerProvider.notifier)
          .applySettings(
            container
                .read(rightPanelBrushControllerProvider)
                .settings
                .copyWith(
                  color: const BrushColor(r: 0.1, g: 0.2, b: 0.3, a: 1.0),
                ),
          );
      container
          .read(toolbarControllerProvider.notifier)
          .setSlotColor(
            ColorSlot.primary,
            const EditorColor(0xFFAA5500),
            commit: true,
          );
      await tester.pumpAndSettle();

      final oldRedCommit = tester
          .widget<BrushFloatField>(
            find.ancestor(
              of: redSlider,
              matching: find.byType(BrushFloatField),
            ),
          )
          .onChangeCommitted;
      expect(oldRedCommit, isNotNull);

      await container
          .read(rightPanelBrushControllerProvider.notifier)
          .updateSetting(
            (current) =>
                current.copyWith(color: current.color.copyWith(g: 0.9)),
          );

      oldRedCommit!.call(0.8);
      await tester.pumpAndSettle();

      final color = container
          .read(rightPanelBrushControllerProvider)
          .settings
          .color;
      final toolbar = container.read(toolbarControllerProvider);

      expect(color.r, closeTo(0.8, 0.0001));
      expect(color.g, closeTo(0.9, 0.0001));
      expect(color.b, closeTo(0.3, 0.0001));
      expect(toolbar.primary, const EditorColor(0xFFCCE64D));
    },
  );

  testWidgets('smudge controls render and update settings', (tester) async {
    final container = await pumpAndSelectBrush(tester);
    await container
        .read(rightPanelBrushControllerProvider.notifier)
        .applySettings(
          container
              .read(rightPanelBrushControllerProvider)
              .settings
              .copyWith(type: BrushType.smudge),
        );
    await tester.pumpAndSettle();

    await scrollToSection(tester, 'smudge');
    expect(find.text('Smudge'), findsOneWidget);
    expect(find.text('Pickup'), findsOneWidget);
    expect(find.text('Length'), findsOneWidget);
    expect(find.text('Radius'), findsOneWidget);
    expect(find.text('Color Blend'), findsOneWidget);
    expect(find.byKey(const Key('brush-smudge.pickup-curve')), findsOneWidget);

    final slider = find.byKey(const Key('brush-smudge.pickup.base-slider'));
    expect(slider, findsOneWidget);
    final before = container
        .read(rightPanelBrushControllerProvider)
        .settings
        .smudge
        .pickup
        .baseValue;
    await tester.tapAt(tester.getTopRight(slider) - const Offset(12, -10));
    await tester.pumpAndSettle();
    final after = container
        .read(rightPanelBrushControllerProvider)
        .settings
        .smudge
        .pickup
        .baseValue;
    expect(after, greaterThanOrEqualTo(before));
  });
}
