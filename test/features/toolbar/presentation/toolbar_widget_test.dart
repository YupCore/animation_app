import 'package:animation_app/features/toolbar/presentation/toolbar.dart';
import 'package:animation_app/shared/theme/icons.dart';
import 'package:animation_app/shared/ui/app_icon_button.dart';
import 'package:flutter_test/flutter_test.dart';
import '../../../test_helpers/app_harness.dart';

void main() {
  testWidgets('toolbar tool selection updates selected button state', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(tester);

    final toolButtons = find.descendant(
      of: find.byType(Toolbar),
      matching: find.byType(AppIconButton),
    );

    expect(toolButtons, findsWidgets);
    expect(
      tester
          .widgetList<AppIconButton>(toolButtons)
          .where((button) => button.asset == CustomIcon.liquify),
      hasLength(1),
    );

    final beforeFirst = tester.widget<AppIconButton>(toolButtons.at(0));
    final beforeSecond = tester.widget<AppIconButton>(toolButtons.at(1));
    expect(beforeFirst.selected, isTrue);
    expect(beforeSecond.selected, isFalse);

    await tester.tap(toolButtons.at(1));
    await tester.pumpAndSettle();

    final afterFirst = tester.widget<AppIconButton>(toolButtons.at(0));
    final afterSecond = tester.widget<AppIconButton>(toolButtons.at(1));
    expect(afterFirst.selected, isFalse);
    expect(afterSecond.selected, isTrue);
  });
}
