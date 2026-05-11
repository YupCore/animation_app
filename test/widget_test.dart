import 'dart:ui';

import 'package:animation_app/features/right_panel/presentation/right_sidebar.dart';
import 'package:animation_app/features/timeline/presentation/timeline_panel.dart';
import 'package:animation_app/features/toolbar/presentation/toolbar.dart';
import 'package:animation_app/features/viewport/presentation/viewport_panel.dart';
import 'package:flutter_test/flutter_test.dart';
import 'test_helpers/app_harness.dart';

void main() {
  testWidgets('renders editor shell', (WidgetTester tester) async {
    await tester.binding.setSurfaceSize(const Size(1920, 1080));
    addTearDown(() => tester.binding.setSurfaceSize(null));

    await pumpAnimationApp(tester);

    expect(find.text('File'), findsOneWidget);
    expect(find.text('TOOLS'), findsOneWidget);
    expect(find.text('Composition 1'), findsOneWidget);
    expect(find.byType(Toolbar), findsOneWidget);
    expect(find.byType(ViewportPanel), findsOneWidget);
    expect(find.byType(RightSidebar), findsOneWidget);
    expect(find.byType(TimelinePanel), findsOneWidget);
  });
}
