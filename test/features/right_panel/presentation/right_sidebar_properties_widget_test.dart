import 'package:animation_app/features/right_panel/presentation/right_sidebar.dart';
import 'package:animation_app/features/toolbar/presentation/toolbar.dart';
import 'package:animation_app/shared/ui/app_icon_button.dart';
import 'package:flutter_test/flutter_test.dart';
import '../../../test_helpers/app_harness.dart';

void main() {
  testWidgets('properties panel switches by selected tool', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(tester);

    expect(find.byType(RightSidebar), findsOneWidget);
    expect(find.text('No properties mapped for cursor yet'), findsOneWidget);

    final toolButtons = find.descendant(
      of: find.byType(Toolbar),
      matching: find.byType(AppIconButton),
    );

    await tester.tap(toolButtons.at(3)); // brush
    await tester.pumpAndSettle();

    expect(find.text('General'), findsOneWidget);
    expect(find.text('Future Sections'), findsOneWidget);

    await tester.tap(toolButtons.at(5)); // eraser
    await tester.pumpAndSettle();

    expect(find.text('Eraser properties scaffold'), findsOneWidget);
  });
}
