import 'dart:async';

import 'package:animation_app/shared/ui/color_picker/color_picker_panel.dart';
import 'package:animation_app/shared/ui/color_picker/color_text_inputs.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

void main() {
  group('color text parsers', () {
    test('parseHexColor rejects partial and invalid values', () {
      expect(parseHexColor('#12'), isNull);
      expect(parseHexColor('A1B2'), isNull);
      expect(parseHexColor('-FFFFF'), isNull);
      expect(parseHexColor('+FFFFF'), isNull);
      expect(parseHexColor('#GGGGGG'), isNull);
      expect(parseHexColor('#FFFFFF'), 0xFFFFFF);
      expect(parseHexColor('  #0f0f0f  '), 0x0F0F0F);
    });

    test('parseChannel clamps bounds and rejects invalid values', () {
      expect(parseChannel('12'), 12);
      expect(parseChannel('-10'), 0);
      expect(parseChannel('999'), 255);
      expect(parseChannel('NaN'), isNull);
      expect(parseChannel('Infinity'), isNull);
      expect(parseChannel('-Infinity'), isNull);
      expect(parseChannel('wat'), isNull);
    });
  });

  testWidgets('invalid and partial hex do not commit color', (tester) async {
    final commits = <ColorDerivative>[];

    await tester.pumpWidget(
      ShadcnApp(
        home: Center(
          child: ColorPickerPanel(
            value: ColorDerivative.fromColor(const Color(0xFFFF0000)),
            onChanged: commits.add,
          ),
        ),
      ),
    );
    await tester.pumpAndSettle();

    final hexInput = find.descendant(
      of: find.byKey(const Key('color-input-hex')),
      matching: find.byType(TextField),
    );

    await tester.enterText(hexInput, '#12');
    await tester.pump();
    await tester.enterText(hexInput, '#GGGGGG');
    await tester.pump();

    expect(commits, isEmpty);

    await tester.enterText(hexInput, '#00FF00');
    await tester.pump();

    expect(commits, hasLength(1));
    expect(commits.single.green, 255);
  });

  testWidgets('eyedropper uses injected picker and commits picked color', (
    tester,
  ) async {
    var pickCalls = 0;
    final commits = <ColorDerivative>[];
    final pickedColors = <ColorDerivative>[];

    await tester.pumpWidget(
      ShadcnApp(
        home: Center(
          child: ColorPickerPanel(
            value: ColorDerivative.fromColor(const Color(0xFFFF0000)),
            pickColor: () async {
              pickCalls += 1;
              return const Color(0xFF336699);
            },
            onPicked: pickedColors.add,
            onChanged: commits.add,
          ),
        ),
      ),
    );
    await tester.pumpAndSettle();

    await tester.tap(find.byIcon(Icons.colorize));
    await tester.pump();

    expect(pickCalls, 1);
    expect(commits, hasLength(1));
    expect(pickedColors, hasLength(1));
    expect(commits.single.red, 0x33);
    expect(commits.single.green, 0x66);
    expect(commits.single.blue, 0x99);
    expect(pickedColors.single.toColor().toARGB32(), 0xFF336699);
  });

  testWidgets('eyedropper disables while pending and reports picker errors', (
    tester,
  ) async {
    final pending = Completer<Color?>();
    var pickCalls = 0;
    final errors = <FlutterErrorDetails>[];
    final previousOnError = FlutterError.onError;
    FlutterError.onError = errors.add;
    addTearDown(() => FlutterError.onError = previousOnError);

    await tester.pumpWidget(
      ShadcnApp(
        home: Center(
          child: ColorPickerPanel(
            value: ColorDerivative.fromColor(const Color(0xFFFF0000)),
            pickColor: () {
              pickCalls += 1;
              return pending.future;
            },
            onChanged: (_) {},
          ),
        ),
      ),
    );
    await tester.pumpAndSettle();

    await tester.tap(find.byIcon(Icons.colorize));
    await tester.pump();
    expect(find.byIcon(Icons.hourglass_empty), findsOneWidget);
    await tester.tap(find.byIcon(Icons.hourglass_empty));
    await tester.pump();

    expect(pickCalls, 1);

    pending.completeError(StateError('picker failed'));
    await tester.pumpAndSettle();

    FlutterError.onError = previousOnError;
    expect(errors, hasLength(1));
    expect(errors.single.exception, isA<StateError>());
  });

  testWidgets('input keeps focused draft and refreshes once unfocused', (
    tester,
  ) async {
    String value = '10';
    late void Function(String) setValue;

    await tester.pumpWidget(
      ShadcnApp(
        home: StatefulBuilder(
          builder: (context, setState) {
            setValue = (next) => setState(() => value = next);
            return Center(
              child: SizedBox(
                width: 120,
                child: LabeledColorInput(
                  label: 'R',
                  value: value,
                  onChanged: (_) {},
                ),
              ),
            );
          },
        ),
      ),
    );
    await tester.pumpAndSettle();

    final input = find.byType(TextField);

    await tester.tap(input);
    await tester.pump();
    await tester.enterText(input, '77');
    await tester.pump();

    setValue('35');
    await tester.pump();
    expect(find.text('77'), findsOneWidget);

    FocusManager.instance.primaryFocus?.unfocus();
    await tester.pump();

    setValue('35');
    await tester.pump();
    expect(find.text('35'), findsOneWidget);
  });
}
