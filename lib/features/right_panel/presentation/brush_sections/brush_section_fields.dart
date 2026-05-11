import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_control_specs.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_bool_field.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_enum_field.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_float_field.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_parameter_field.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_panel_section_descriptor.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_section_updates.dart';
import 'package:animation_app/shared/engine/brush_settings.dart';

BrushParameterField brushPanelParam({
  required BrushPanelContext ctx,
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
    onChanged: (next) => brushPanelUpdateDebounced(ctx, onChanged(next)),
    onChangeCommitted: (next) => brushPanelUpdate(ctx, onChanged(next)),
  );
}

BrushFloatField brushFloat(
  BrushPanelContext ctx, {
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
        brushPanelUpdateDebounced(ctx, (current) => set(current, next)),
    onChangeCommitted: (next) =>
        brushPanelUpdate(ctx, (current) => set(current, next)),
  );
}

BrushBoolField brushBool(
  BrushPanelContext ctx, {
  required String fieldId,
  required String label,
  required bool value,
  required BrushSettings Function(BrushSettings current, bool next) set,
}) {
  return BrushBoolField(
    fieldId: fieldId,
    label: label,
    value: value,
    onChanged: (next) => brushPanelUpdate(ctx, (current) => set(current, next)),
  );
}

BrushEnumField<T> brushEnum<T extends Enum>(
  BrushPanelContext ctx, {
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
    onChanged: (next) => brushPanelUpdate(ctx, (current) => set(current, next)),
  );
}

BrushParameterField brushParam(
  BrushPanelContext ctx, {
  required String fieldId,
  required String label,
  required ParameterSettings value,
  required String specId,
  required BrushSettings Function(BrushSettings current, ParameterSettings next)
  set,
}) {
  return brushPanelParam(
    ctx: ctx,
    fieldId: fieldId,
    label: label,
    value: value,
    baseSpec: BrushControlSpecs.resolve(specId),
    onChanged: (next) =>
        (current) => set(current, next),
  );
}
