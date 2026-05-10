import 'package:animation_app/features/right_panel/application/right_panel_brush_controller.dart';
import 'package:animation_app/features/toolbar/presentation/toolbar.dart';
import 'package:animation_app/shared/ui/app_icon_button.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

import '../../../test_helpers/app_harness.dart';

void main() {
  Future<ProviderContainer> pumpAndSelectBrush(WidgetTester tester) async {
    final container = ProviderContainer.test();
    addTearDown(container.dispose);
    await pumpAnimationApp(tester, container: container);

    final toolButtons = find.descendant(
      of: find.byType(Toolbar),
      matching: find.byType(AppIconButton),
    );
    await tester.tap(toolButtons.at(3)); // brush
    await tester.pumpAndSettle();
    return container;
  }

  testWidgets('size slider updates brush settings', (tester) async {
    final container = await pumpAndSelectBrush(tester);
    final slider = find.byKey(const Key('brush-size.base-slider'));
    expect(slider, findsOneWidget);
    await tester.ensureVisible(slider);
    await tester.pumpAndSettle();

    final before =
        container.read(rightPanelBrushControllerProvider).settings.size.baseValue;
    final target = tester.getTopRight(slider) - const Offset(18, -12);
    await tester.tapAt(target);
    await tester.pumpAndSettle();

    final after =
        container.read(rightPanelBrushControllerProvider).settings.size.baseValue;
    expect(after, greaterThan(before));
  });

  testWidgets('size input clamps low and high values', (tester) async {
    final container = await pumpAndSelectBrush(tester);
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
    final expandedIcon = find.descendant(
      of: generalSection,
      matching: find.byIcon(Icons.expand_less),
    );
    await tester.ensureVisible(expandedIcon.first);
    await tester.pumpAndSettle();

    final collapsibleFinder = find.descendant(
      of: generalSection,
      matching: find.byType(Collapsible),
    );
    final collapsible = tester.widget<Collapsible>(collapsibleFinder.first);
    collapsible.onExpansionChanged?.call(false);
    await tester.pumpAndSettle();
    expect(
      find.descendant(of: generalSection, matching: find.byIcon(Icons.expand_more)),
      findsOneWidget,
    );

    final expandedCollapsible = tester.widget<Collapsible>(
      collapsibleFinder.first,
    );
    expandedCollapsible.onExpansionChanged?.call(true);
    await tester.pumpAndSettle();
    expect(
      find.descendant(of: generalSection, matching: find.byIcon(Icons.expand_less)),
      findsOneWidget,
    );
  });
}
