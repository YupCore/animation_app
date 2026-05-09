import 'package:animation_app/features/right_panel/presentation/right_sidebar.dart';
import 'package:animation_app/shared/ui/editor_tab_button.dart';
import 'package:flutter_test/flutter_test.dart';
import '../../../test_helpers/app_harness.dart';

void main() {
  testWidgets('right panel header tab selected state toggles on click', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(tester);

    final rightPanelTabs = find.descendant(
      of: find.byType(RightSidebar),
      matching: find.byType(EditorTabButton),
    );

    expect(rightPanelTabs, findsNWidgets(3));

    final firstBefore = tester.widget<EditorTabButton>(rightPanelTabs.at(0));
    final secondBefore = tester.widget<EditorTabButton>(rightPanelTabs.at(1));
    expect(firstBefore.selected, isTrue);
    expect(secondBefore.selected, isFalse);

    await tester.tap(rightPanelTabs.at(1));
    await tester.pumpAndSettle();

    final firstAfter = tester.widget<EditorTabButton>(rightPanelTabs.at(0));
    final secondAfter = tester.widget<EditorTabButton>(rightPanelTabs.at(1));
    expect(firstAfter.selected, isFalse);
    expect(secondAfter.selected, isTrue);
  });
}
