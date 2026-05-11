import 'package:animation_app/features/right_panel/application/right_panel_brush_controller.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_control_specs.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_control_widgets.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_panel_section_descriptor.dart';
import 'package:animation_app/features/toolbar/application/toolbar_controller.dart';
import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

export 'package:animation_app/features/right_panel/presentation/brush_controls/brush_control_specs.dart';
export 'package:animation_app/features/right_panel/presentation/brush_controls/brush_control_widgets.dart';
export 'package:animation_app/shared/engine/brush_settings.dart';
export 'package:animation_app/shared/theme/app_dimensions.dart';
export 'package:shadcn_flutter/shadcn_flutter.dart';

T brushPanelSelect<T>(
  BrushPanelContext ctx,
  T Function(BrushSettings settings) selector,
) {
  return ctx.ref.watch(
    rightPanelBrushControllerProvider.select(
      (state) => selector(state.settings),
    ),
  );
}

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
  required String label,
  required bool value,
  required BrushSettings Function(BrushSettings current, bool next) set,
}) {
  return BrushBoolField(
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

void brushPanelUpdate(
  BrushPanelContext ctx,
  BrushSettings Function(BrushSettings current) updater,
) {
  ctx.ref
      .read(rightPanelBrushControllerProvider.notifier)
      .updateSetting(updater, applyMode: BrushApplyMode.immediate);
}

void brushPanelUpdateDebounced(
  BrushPanelContext ctx,
  BrushSettings Function(BrushSettings current) updater,
) {
  ctx.ref
      .read(rightPanelBrushControllerProvider.notifier)
      .updateSetting(updater, applyMode: BrushApplyMode.debounced);
}

void brushPanelUpdateColor(BrushPanelContext ctx, BrushColor color) {
  brushPanelUpdate(ctx, (current) => current.copyWith(color: color));
  final nextColor = ColorDerivative.fromColor(Colors.black)
      .changeToColorRed((color.r * 255).clamp(0.0, 255.0))
      .changeToColorGreen((color.g * 255).clamp(0.0, 255.0))
      .changeToColorBlue((color.b * 255).clamp(0.0, 255.0))
      .changeToOpacity(color.a.clamp(0.0, 1.0));
  ctx.ref
      .read(toolbarControllerProvider.notifier)
      .applyToActiveSlot(nextColor, commit: true);
}

String brushTypeName(BrushType value) {
  switch (value) {
    case BrushType.standard:
      return 'Standard';
    case BrushType.texture:
      return 'Texture';
  }
}

String accumulationName(AccumulationMode value) {
  switch (value) {
    case AccumulationMode.normal:
      return 'Normal';
    case AccumulationMode.smoothAdditive:
      return 'Smooth Additive';
  }
}

String rotationModeName(RotationMode value) {
  switch (value) {
    case RotationMode.fixed:
      return 'Fixed';
    case RotationMode.random:
      return 'Random';
    case RotationMode.strokeDirection:
      return 'Stroke Direction';
  }
}

String maskCompositeName(MaskCompositeOp value) {
  switch (value) {
    case MaskCompositeOp.multiply:
      return 'Multiply';
    case MaskCompositeOp.subtract:
      return 'Subtract';
    case MaskCompositeOp.intersect:
      return 'Intersect';
  }
}

String layerSelectionName(LayerSelectionMode value) {
  switch (value) {
    case LayerSelectionMode.random:
      return 'Random';
    case LayerSelectionMode.incremental:
      return 'Incremental';
    case LayerSelectionMode.pressure:
      return 'Pressure';
    case LayerSelectionMode.velocity:
      return 'Velocity';
    case LayerSelectionMode.angular:
      return 'Angular';
  }
}

String brushBlendName(BrushBlendMode value) {
  switch (value) {
    case BrushBlendMode.normal:
      return 'Normal';
    case BrushBlendMode.dissolve:
      return 'Dissolve';
    case BrushBlendMode.darken:
      return 'Darken';
    case BrushBlendMode.multiply:
      return 'Multiply';
    case BrushBlendMode.colorBurn:
      return 'Color Burn';
    case BrushBlendMode.linearBurn:
      return 'Linear Burn';
    case BrushBlendMode.darkerColor:
      return 'Darker Color';
    case BrushBlendMode.lighten:
      return 'Lighten';
    case BrushBlendMode.screen:
      return 'Screen';
    case BrushBlendMode.colorDodge:
      return 'Color Dodge';
    case BrushBlendMode.linearDodge:
      return 'Linear Dodge';
    case BrushBlendMode.lighterColor:
      return 'Lighter Color';
    case BrushBlendMode.overlay:
      return 'Overlay';
    case BrushBlendMode.softLight:
      return 'Soft Light';
    case BrushBlendMode.hardLight:
      return 'Hard Light';
    case BrushBlendMode.vividLight:
      return 'Vivid Light';
    case BrushBlendMode.linearLight:
      return 'Linear Light';
    case BrushBlendMode.pinLight:
      return 'Pin Light';
    case BrushBlendMode.hardMix:
      return 'Hard Mix';
    case BrushBlendMode.difference:
      return 'Difference';
    case BrushBlendMode.exclusion:
      return 'Exclusion';
    case BrushBlendMode.subtract:
      return 'Subtract';
    case BrushBlendMode.divide:
      return 'Divide';
    case BrushBlendMode.hue:
      return 'Hue';
    case BrushBlendMode.saturation:
      return 'Saturation';
    case BrushBlendMode.color:
      return 'Color';
    case BrushBlendMode.luminosity:
      return 'Luminosity';
  }
}
