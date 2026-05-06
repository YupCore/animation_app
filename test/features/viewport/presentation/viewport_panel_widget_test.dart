import 'package:animation_app/features/viewport/presentation/viewport_panel.dart';
import 'package:animation_app/shared/ui/editor_tab_button.dart';
import 'package:flutter_test/flutter_test.dart';
import '../../../test_helpers/app_harness.dart';

void main() {
  testWidgets('viewport composition tab renders as selected', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(tester);

    final viewportTabs = find.descendant(
      of: find.byType(ViewportPanel),
      matching: find.byType(EditorTabButton),
    );

    expect(viewportTabs, findsOneWidget);

    final tab = tester.widget<EditorTabButton>(viewportTabs.first);
    expect(tab.selected, isTrue);
  });
}
