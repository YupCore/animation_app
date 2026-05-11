import 'package:animation_app/features/viewport/presentation/viewport_panel.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_test/flutter_test.dart';
import '../../../test_helpers/app_harness.dart';

void main() {
  testWidgets('viewport panel renders texture host region', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(tester);

    expect(find.byType(ViewportPanel), findsOneWidget);
    expect(
      find.descendant(
        of: find.byType(ViewportPanel),
        matching: find.byType(Listener),
      ),
      findsOneWidget,
    );
  });

  testWidgets('viewport panel consumes empty-surface pointer hits', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(tester);

    final listener = tester.widget<Listener>(
      find.descendant(
        of: find.byType(ViewportPanel),
        matching: find.byType(Listener),
      ),
    );

    expect(listener.behavior, HitTestBehavior.opaque);
  });
}
