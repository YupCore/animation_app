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
}
