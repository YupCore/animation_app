import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_control_specs.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_parameter_field.dart';
import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

void main() {
  testWidgets('parameter field exposes source min factor and curve editor', (
    tester,
  ) async {
    final liveValues = <ParameterSettings>[];
    final committedValues = <ParameterSettings>[];

    await tester.pumpWidget(
      ShadcnApp(
        home: Center(
          child: SizedBox(
            width: 480,
            child: BrushParameterField(
              fieldId: 'testParam',
              label: 'Test Param',
              value: const ParameterSettings(baseValue: 0.5),
              baseSpec: const NumericFieldSpec(min: 0, max: 1),
              onChanged: liveValues.add,
              onChangeCommitted: committedValues.add,
            ),
          ),
        ),
      ),
    );
    await tester.pumpAndSettle();

    expect(find.text('Input Source'), findsOneWidget);
    expect(find.text('Min Factor'), findsOneWidget);
    expect(find.text('Curve'), findsOneWidget);
    expect(find.text('Smooth'), findsOneWidget);

    final curve = find.byKey(const Key('brush-testParam-curve'));
    expect(curve, findsOneWidget);

    await tester.tapAt(tester.getCenter(curve));
    await tester.pumpAndSettle();

    expect(liveValues.last.curve.length, greaterThanOrEqualTo(3));
    expect(committedValues.last.curve.length, greaterThanOrEqualTo(3));
    for (final point in committedValues.last.curve) {
      expect(point.x, inInclusiveRange(0.0, 1.0));
      expect(point.y, inInclusiveRange(0.0, 1.0));
    }
  });

  testWidgets('parameter field commits curve interpolation mode', (
    tester,
  ) async {
    final committedValues = <ParameterSettings>[];

    await tester.pumpWidget(
      ShadcnApp(
        home: Center(
          child: SizedBox(
            width: 480,
            child: BrushParameterField(
              fieldId: 'testParam',
              label: 'Test Param',
              value: const ParameterSettings(baseValue: 0.5),
              baseSpec: const NumericFieldSpec(min: 0, max: 1),
              onChanged: (_) {},
              onChangeCommitted: committedValues.add,
            ),
          ),
        ),
      ),
    );
    await tester.pumpAndSettle();

    final select = tester.widget<Select<CurveInterpolation>>(
      find.byWidgetPredicate((widget) => widget is Select<CurveInterpolation>),
    );
    select.onChanged?.call(CurveInterpolation.easeInOut);
    await tester.pumpAndSettle();

    expect(committedValues.last.interpolation, CurveInterpolation.easeInOut);
  });
}
