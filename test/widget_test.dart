import 'package:animation_app/app.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

void main() {
  testWidgets('renders editor shell', (WidgetTester tester) async {
    await tester.pumpWidget(const ProviderScope(child: AnimationApp()));

    expect(find.text('File'), findsOneWidget);
    expect(find.text('TOOLS'), findsOneWidget);
    expect(find.text('Composition 1'), findsOneWidget);
  });
}
