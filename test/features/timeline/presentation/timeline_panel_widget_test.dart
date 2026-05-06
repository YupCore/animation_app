import 'package:animation_app/features/timeline/application/timeline_models.dart';
import 'package:animation_app/features/timeline/presentation/track_names_panel.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';
import '../../../test_helpers/app_harness.dart';

void main() {
  testWidgets('timeline blend mode select updates value', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(tester);

    final blendSelectFinder = find.descendant(
      of: find.byType(TrackNamesPanel),
      matching: find.byWidgetPredicate(
        (widget) => widget is Select<BlendModeId>,
      ),
    );

    expect(blendSelectFinder, findsWidgets);

    final before = tester.widget<Select<BlendModeId>>(blendSelectFinder.first);
    expect(before.value, BlendModeId.normal);

    before.onChanged?.call(BlendModeId.overlay);
    await tester.pumpAndSettle();

    final after = tester.widget<Select<BlendModeId>>(blendSelectFinder.first);
    expect(after.value, BlendModeId.overlay);
  });
}
