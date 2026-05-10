import 'package:animation_app/features/right_panel/presentation/right_sidebar.dart';
import 'package:flutter_test/flutter_test.dart';
import '../../../test_helpers/app_harness.dart';

void main() {
  testWidgets('right sidebar renders properties-only content area', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(tester);

    expect(find.byType(RightSidebar), findsOneWidget);
    expect(find.text('Media panel content scaffold'), findsNothing);
    expect(find.text('Effects properties scaffold'), findsNothing);
  });
}
