import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_control_specs.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_bool_field.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_enum_field.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_float_field.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_parameter_field.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_section_updates.dart';
import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

BrushParameterField brushPanelParam({
  required WidgetRef ref,
  required String fieldId,
  required String label,
  required ParameterSettings value,
  required NumericFieldSpec baseSpec,
  required BrushSettings Function(BrushSettings current) Function(
    ParameterSettings next,
  )
  onChanged,
}) {
  return BrushParameterField(
    fieldId: fieldId,
    label: label,
    value: value,
    baseSpec: baseSpec,
    onChanged: (next) => brushPanelUpdateDebounced(ref, onChanged(next)),
    onChangeCommitted: (next) => brushPanelUpdate(ref, onChanged(next)),
  );
}

BrushFloatField brushFloat(
  WidgetRef ref, {
  required String fieldId,
  required String label,
  required double value,
  required String specId,
  required BrushSettings Function(BrushSettings current, double next) set,
}) {
  return BrushFloatField(
    fieldId: fieldId,
    label: label,
    value: value,
    spec: BrushControlSpecs.resolve(specId),
    onChanged: (next) =>
        brushPanelUpdateDebounced(ref, (current) => set(current, next)),
    onChangeCommitted: (next) =>
        brushPanelUpdate(ref, (current) => set(current, next)),
  );
}

BrushBoolField brushBool(
  WidgetRef ref, {
  required String fieldId,
  required String label,
  required bool value,
  required BrushSettings Function(BrushSettings current, bool next) set,
}) {
  return BrushBoolField(
    fieldId: fieldId,
    label: label,
    value: value,
    onChanged: (next) => brushPanelUpdate(ref, (current) => set(current, next)),
  );
}

BrushEnumField<T> brushEnum<T extends Enum>(
  WidgetRef ref, {
  required String label,
  required T value,
  required List<T> values,
  required String Function(T value) labelBuilder,
  required BrushSettings Function(BrushSettings current, T next) set,
}) {
  return BrushEnumField<T>(
    label: label,
    value: value,
    values: values,
    labelBuilder: labelBuilder,
    onChanged: (next) => brushPanelUpdate(ref, (current) => set(current, next)),
  );
}

BrushParameterField brushParam(
  WidgetRef ref, {
  required String fieldId,
  required String label,
  required ParameterSettings value,
  required String specId,
  required BrushSettings Function(BrushSettings current, ParameterSettings next)
  set,
}) {
  return brushPanelParam(
    ref: ref,
    fieldId: fieldId,
    label: label,
    value: value,
    baseSpec: BrushControlSpecs.resolve(specId),
    onChanged: (next) =>
        (current) => set(current, next),
  );
}
