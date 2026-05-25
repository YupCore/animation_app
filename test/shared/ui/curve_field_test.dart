import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:animation_app/shared/ui/curve_field.dart';
import 'package:flutter/services.dart';
import 'package:flutter/widgets.dart' as widgets;
import 'package:flutter_test/flutter_test.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

void main() {
  testWidgets('Delete removes the selected non-endpoint curve point', (
    tester,
  ) async {
    var value = const <CurvePoint>[
      CurvePoint(x: 0.0, y: 0.0),
      CurvePoint(x: 1.0, y: 1.0),
    ];
    List<CurvePoint>? committed;

    await tester.pumpWidget(
      ShadcnApp(
        home: Center(
          child: SizedBox(
            width: 360,
            child: StatefulBuilder(
              builder: (context, setState) {
                return CurveField(
                  fieldId: 'test',
                  value: value,
                  interpolation: CurveInterpolation.smooth,
                  onInterpolationChanged: (_) {},
                  onChangeCommitted: (next) {
                    committed = next;
                    setState(() => value = next);
                  },
                );
              },
            ),
          ),
        ),
      ),
    );

    await tester.tap(find.byIcon(Icons.add));
    await tester.pump();

    expect(find.text('P2'), findsOneWidget);
    committed = null;

    await tester.sendKeyEvent(LogicalKeyboardKey.delete);
    await tester.pump();

    expect(committed, isNotNull);
    expect(committed, hasLength(2));
    expect(committed!.map((point) => point.x), [0.0, 1.0]);
  });

  testWidgets('Add inserts a midpoint in the widest segment', (tester) async {
    var value = const <CurvePoint>[
      CurvePoint(x: 0.0, y: 0.0),
      CurvePoint(x: 0.25, y: 0.25),
      CurvePoint(x: 1.0, y: 1.0),
    ];
    List<CurvePoint>? committed;

    await _pumpCurveField(
      tester,
      value: value,
      onChangeCommitted: (next) {
        value = next;
        committed = next;
      },
    );

    await tester.tap(find.byIcon(Icons.add));
    await tester.pump();

    expect(committed, isNotNull);
    expect(committed, hasLength(4));
    expect(
      committed!.map((point) => point.x),
      contains(moreOrLessEquals(0.625)),
    );
    expect(
      committed!.map((point) => point.y),
      contains(moreOrLessEquals(0.625)),
    );
  });

  testWidgets('Point editor keeps a stable height when selection changes', (
    tester,
  ) async {
    var value = const <CurvePoint>[
      CurvePoint(x: 0.0, y: 0.0),
      CurvePoint(x: 0.5, y: 0.5),
      CurvePoint(x: 1.0, y: 1.0),
    ];

    await _pumpCurveField(
      tester,
      value: value,
      onChangeCommitted: (next) => value = next,
    );

    final sizeBefore = tester.getSize(find.byType(CurveField));
    expect(find.text('No point selected'), findsOneWidget);

    await tester.tap(find.byIcon(Icons.add));
    await tester.pump();

    expect(find.text('No point selected'), findsNothing);
    expect(tester.getSize(find.byType(CurveField)), sizeBefore);
  });

  testWidgets('Coordinate editor displays and commits bounds units', (
    tester,
  ) async {
    var value = const <CurvePoint>[
      CurvePoint(x: 0.0, y: 0.0),
      CurvePoint(x: 0.5, y: 0.5),
      CurvePoint(x: 1.0, y: 1.0),
    ];
    List<CurvePoint>? committed;

    await _pumpCurveField(
      tester,
      value: value,
      bounds: const CurveFieldBounds(
        xMin: 10.0,
        xMax: 20.0,
        yMax: 100.0,
        decimals: 1,
      ),
      onChangeCommitted: (next) {
        value = next;
        committed = next;
      },
    );

    final curve = find.byKey(const Key('curve-test'));
    await tester.tapAt(tester.getCenter(curve));
    await tester.pump(const Duration(milliseconds: 400));

    final fieldTexts = tester
        .widgetList<widgets.EditableText>(find.byType(widgets.EditableText))
        .map((widget) => widget.controller.text);
    expect(fieldTexts, containsAll(['15.0', '50.0']));

    await tester.enterText(find.byType(TextField).first, '18.0');
    await tester.testTextInput.receiveAction(TextInputAction.done);
    await tester.pump();

    expect(committed, isNotNull);
    expect(committed![1].x, closeTo(0.8, 0.0001));
    expect(committed![1].y, closeTo(0.5, 0.0001));
  });

  test('segment hit testing follows eased curve shape', () {
    const size = Size(240, 112);
    const points = [
      CurvePoint(x: 0.0, y: 0.0, interpolation: CurveInterpolation.easeIn),
      CurvePoint(x: 1.0, y: 1.0),
    ];

    expect(
      curveFieldNearestSegmentIndexForTesting(
        points: points,
        local: const Offset(120, 75),
        size: size,
      ),
      0,
    );
    expect(
      curveFieldNearestSegmentIndexForTesting(
        points: points,
        local: const Offset(120, 55),
        size: size,
      ),
      isNull,
    );
  });
}

Future<void> _pumpCurveField(
  WidgetTester tester, {
  required List<CurvePoint> value,
  CurveFieldBounds bounds = const CurveFieldBounds(),
  required ValueChanged<List<CurvePoint>> onChangeCommitted,
}) {
  return tester.pumpWidget(
    ShadcnApp(
      home: Center(
        child: SizedBox(
          width: 360,
          child: StatefulBuilder(
            builder: (context, setState) {
              return CurveField(
                fieldId: 'test',
                value: value,
                interpolation: CurveInterpolation.smooth,
                bounds: bounds,
                onInterpolationChanged: (_) {},
                onChangeCommitted: (next) {
                  onChangeCommitted(next);
                  setState(() {});
                },
              );
            },
          ),
        ),
      ),
    ),
  );
}
