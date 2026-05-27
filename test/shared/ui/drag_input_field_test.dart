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

  testWidgets('single click opens visible editor field', (tester) async {
    final controller = TextEditingController(text: '720');
    addTearDown(controller.dispose);

    await tester.pumpWidget(
      ShadcnApp(
        home: Center(
          child: SizedBox(
            width: 120,
            child: DragInputField(
              controller: controller,
              onChanged: (_) {},
              inlineEditing: true,
            ),
          ),
        ),
      ),
    );

    expect(find.byType(TextField), findsNothing);

    await tester.tap(find.byType(DragInputField));
    await tester.pump();

    expect(find.byType(TextField), findsOneWidget);
  });

  testWidgets('inline drag submits once on pointer up', (tester) async {
    final controller = TextEditingController(text: '10');
    addTearDown(controller.dispose);
    final changes = <String>[];
    final submits = <String>[];

    await tester.pumpWidget(
      ShadcnApp(
        home: Center(
          child: SizedBox(
            width: 120,
            child: DragInputField(
              controller: controller,
              step: 1,
              onChanged: changes.add,
              onSubmitted: submits.add,
              inlineEditing: true,
            ),
          ),
        ),
      ),
    );

    final gesture = await tester.startGesture(
      tester.getCenter(find.byType(DragInputField)),
    );
    await gesture.moveBy(const Offset(4, 0));
    await tester.pump();
    await gesture.moveBy(const Offset(6, 0));
    await tester.pump();
    await gesture.up();
    await tester.pump();

    expect(controller.text, '20');
    expect(changes.length, 2);
    expect(submits, ['20']);
  });
}
