import 'package:animation_app/features/media/presentation/media_sidebar.dart';
import 'package:animation_app/shared/ui/editor_tab_button.dart';
import 'package:flutter_test/flutter_test.dart';
import '../../../test_helpers/app_harness.dart';

void main() {
  testWidgets('media header tab selected state toggles on click', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(tester);

    final mediaTabs = find.descendant(
      of: find.byType(MediaSidebar),
      matching: find.byType(EditorTabButton),
    );

    expect(mediaTabs, findsNWidgets(2));

    final firstBefore = tester.widget<EditorTabButton>(mediaTabs.at(0));
    final secondBefore = tester.widget<EditorTabButton>(mediaTabs.at(1));
    expect(firstBefore.selected, isTrue);
    expect(secondBefore.selected, isFalse);

    await tester.tap(mediaTabs.at(1));
    await tester.pumpAndSettle();

    final firstAfter = tester.widget<EditorTabButton>(mediaTabs.at(0));
    final secondAfter = tester.widget<EditorTabButton>(mediaTabs.at(1));
    expect(firstAfter.selected, isFalse);
    expect(secondAfter.selected, isTrue);
  });
}
