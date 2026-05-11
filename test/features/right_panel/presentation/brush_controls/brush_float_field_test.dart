import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_control_specs.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_float_field.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

void main() {
  group('brush float input format', () {
    test('allows one leading minus and one decimal separator', () {
      const oldValue = TextEditingValue(text: '1.2');
      const validNext = TextEditingValue(text: '-12.34');
      const invalidMinus = TextEditingValue(text: '--12.34');
      const invalidDecimal = TextEditingValue(text: '-12.3.4');
      const invalidMiddleMinus = TextEditingValue(text: '1-2.34');

      expect(
        formatBrushFloatInputEdit(oldValue, validNext).text,
        validNext.text,
      );
      expect(
        formatBrushFloatInputEdit(oldValue, invalidMinus).text,
        oldValue.text,
      );
      expect(
        formatBrushFloatInputEdit(oldValue, invalidDecimal).text,
        oldValue.text,
      );
      expect(
        formatBrushFloatInputEdit(oldValue, invalidMiddleMinus).text,
        oldValue.text,
      );
    });

    test('skips meaningless drafts while typing', () {
      expect(parseBrushFloatLiveInput(''), isNull);
      expect(parseBrushFloatLiveInput('-'), isNull);
      expect(parseBrushFloatLiveInput('.'), isNull);
      expect(parseBrushFloatLiveInput('-.'), isNull);
      expect(parseBrushFloatLiveInput('.5'), 0.5);
      expect(parseBrushFloatLiveInput('-2.75'), -2.75);
    });
  });

  testWidgets('does not emit changes for meaningless text edits', (
    tester,
  ) async {
    final changedValues = <double>[];

    await tester.pumpWidget(
      ShadcnApp(
        home: Center(
          child: SizedBox(
            width: 420,
            child: BrushFloatField(
              fieldId: 'test',
              label: 'Test',
              value: 42,
              spec: const NumericFieldSpec(min: 0, max: 100),
              onChanged: changedValues.add,
            ),
          ),
        ),
      ),
    );
    await tester.pumpAndSettle();

    final input = find.byKey(const Key('brush-test-input'));
    expect(input, findsOneWidget);

    await tester.enterText(input, '-');
    await tester.pump();
    await tester.enterText(input, '.');
    await tester.pump();
    await tester.enterText(input, '-.');
    await tester.pump();
    expect(changedValues, isEmpty);

    await tester.enterText(input, '5.5');
    await tester.pump();
    expect(changedValues, [5.5]);
  });

  testWidgets('submit emits one live change and one commit only', (tester) async {
    final changedValues = <double>[];
    final committedValues = <double>[];

    await tester.pumpWidget(
      ShadcnApp(
        home: Center(
          child: SizedBox(
            width: 420,
            child: BrushFloatField(
              fieldId: 'test',
              label: 'Test',
              value: 42,
              spec: const NumericFieldSpec(min: 0, max: 100),
              onChanged: changedValues.add,
              onChangeCommitted: committedValues.add,
            ),
          ),
        ),
      ),
    );
    await tester.pumpAndSettle();

    final input = find.byKey(const Key('brush-test-input'));
    expect(input, findsOneWidget);

    await tester.enterText(input, '5.5');
    await tester.pump();
    await tester.testTextInput.receiveAction(TextInputAction.done);
    await tester.pump();

    expect(changedValues, [5.5]);
    expect(committedValues, [5.5]);
  });
}
