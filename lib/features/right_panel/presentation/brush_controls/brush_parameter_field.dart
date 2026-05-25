import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_control_specs.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_enum_field.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_float_field.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_section.dart';
import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/ui/curve_field.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class BrushParameterField extends StatelessWidget {
  const BrushParameterField({
    required this.fieldId,
    required this.label,
    required this.value,
    required this.baseSpec,
    required this.onChanged,
    this.onChangeCommitted,
    super.key,
  });

  final String fieldId;
  final String label;
  final ParameterSettings value;
  final NumericFieldSpec baseSpec;
  final ValueChanged<ParameterSettings> onChanged;
  final ValueChanged<ParameterSettings>? onChangeCommitted;

  @override
  Widget build(BuildContext context) {
    return BrushSubsection(
      title: label,
      child: Column(
        spacing: AppDims.gapMd,
        children: [
          BrushFloatField(
            fieldId: '$fieldId.base',
            label: 'Base Value',
            value: value.baseValue,
            spec: baseSpec,
            onChanged: (next) => onChanged(value.copyWith(baseValue: next)),
            onChangeCommitted: onChangeCommitted != null
                ? (next) => onChangeCommitted!(value.copyWith(baseValue: next))
                : null,
          ),
          BrushEnumField<InputSource>(
            label: 'Input Source',
            value: value.source,
            values: InputSource.values,
            labelBuilder: _sourceName,
            onChanged: (next) {
              final updated = value.copyWith(source: next);
              if (onChangeCommitted != null) {
                onChangeCommitted!(updated);
                return;
              }
              onChanged(updated);
            },
          ),
          BrushFloatField(
            fieldId: '$fieldId.minFactor',
            label: 'Min Factor',
            value: value.minFactor,
            spec: BrushControlSpecs.minFactor,
            onChanged: (next) => onChanged(value.copyWith(minFactor: next)),
            onChangeCommitted: onChangeCommitted != null
                ? (next) => onChangeCommitted!(value.copyWith(minFactor: next))
                : null,
          ),
          CurveField(
            fieldId: fieldId,
            fieldKey: Key('brush-$fieldId-curve'),
            value: value.curve,
            interpolation: value.interpolation,
            onInterpolationChanged: (next) {
              final updated = value.copyWith(interpolation: next);
              if (onChangeCommitted != null) {
                onChangeCommitted!(updated);
                return;
              }
              onChanged(updated);
            },
            onInterpolationAndCurveCommitted: (interpolation, curve) {
              final updated = value.copyWith(
                interpolation: interpolation,
                curve: curve,
              );
              if (onChangeCommitted != null) {
                onChangeCommitted!(updated);
                return;
              }
              onChanged(updated);
            },
            onChanged: (next) => onChanged(value.copyWith(curve: next)),
            onChangeCommitted: (next) {
              final updated = value.copyWith(curve: next);
              if (onChangeCommitted != null) {
                onChangeCommitted!(updated);
                return;
              }
              onChanged(updated);
            },
          ),
        ],
      ),
    );
  }

  String _sourceName(InputSource source) {
    switch (source) {
      case InputSource.constant:
        return 'Constant';
      case InputSource.pressure:
        return 'Pressure';
      case InputSource.speed:
        return 'Speed';
      case InputSource.tilt:
        return 'Tilt';
      case InputSource.random:
        return 'Random';
    }
  }
}
