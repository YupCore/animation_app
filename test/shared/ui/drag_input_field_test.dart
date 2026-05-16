import 'package:animation_app/shared/ui/drag_input_field.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

void main() {
  testWidgets('drag input increments whole values horizontally', (
    tester,
  ) async {
    final controller = TextEditingController(text: '10');
    addTearDown(controller.dispose);
    String? changed;

    await tester.pumpWidget(
      ShadcnApp(
        home: Center(
          child: SizedBox(
            width: 120,
            child: DragInputField(
              controller: controller,
              min: 0,
              max: 100,
              step: 1,
              onChanged: (value) => changed = value,
            ),
          ),
        ),
      ),
    );

    await tester.drag(find.byType(DragInputField), const Offset(12, 0));
    await tester.pump();

    expect(controller.text, '22');
    expect(changed, '22');
  });
}
