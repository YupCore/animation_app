import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:animation_app/shared/ui/curve_field.dart';
import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

void main() {
  testWidgets('Delete removes the selected non-endpoint curve point', (
    tester,
  ) async {
    var value = const <CurvePoint>[
      CurvePoint(x: 0.0, y: 0.0),
      CurvePoint(x: 0.5, y: 0.5),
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
                  onChanged: (next) => value = next,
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

    final curve = find.byKey(const Key('curve-test'));
    await tester.tapAt(tester.getCenter(curve));
    await tester.pump(const Duration(milliseconds: 400));

    expect(find.text('P2'), findsOneWidget);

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
      onChanged: (next) => value = next,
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
      onChanged: (next) => value = next,
      onChangeCommitted: (next) => value = next,
    );

    final sizeBefore = tester.getSize(find.byType(CurveField));
    expect(find.text('No point selected'), findsOneWidget);

    await tester.tap(find.byIcon(Icons.add));
    await tester.pump();

    expect(find.text('No point selected'), findsNothing);
    expect(tester.getSize(find.byType(CurveField)), sizeBefore);
  });
}

Future<void> _pumpCurveField(
  WidgetTester tester, {
  required List<CurvePoint> value,
  required ValueChanged<List<CurvePoint>> onChanged,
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
                onInterpolationChanged: (_) {},
                onChanged: (next) {
                  onChanged(next);
                  setState(() {});
                },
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
