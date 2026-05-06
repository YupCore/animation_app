import 'package:animation_app/app.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';

Future<void> pumpAnimationApp(
  WidgetTester tester, {
  ProviderContainer? container,
}) async {
  final Widget root = container == null
      ? const ProviderScope(child: AnimationApp())
      : UncontrolledProviderScope(
          container: container,
          child: const AnimationApp(),
        );

  await tester.pumpWidget(root);
  await tester.pumpAndSettle();
}
