import 'dart:async';

import 'package:animation_app/features/editor_shell/application/editor_color_coordinator.dart';
import 'package:animation_app/features/right_panel/application/right_panel_brush_controller.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_panel_section_descriptor.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_section_fields.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_section_updates.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_control_specs.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_float_field.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_section.dart';
import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

const BrushPanelSectionDescriptor colorDynamicsMixingBrushSection =
    BrushPanelSectionDescriptor(
      id: 'color_dynamics_mixing',
      build: _buildColorDynamicsMixingBrushSection,
    );

Widget _buildColorDynamicsMixingBrushSection(BrushPanelContext ctx) {
  final settings = brushPanelSelect(
    ctx,
    (s) =>
        (color: s.color, colorDynamics: s.colorDynamics, colorMix: s.colorMix),
  );

  BrushSettings updateColor(
    BrushSettings current,
    BrushColor Function(BrushColor color) set,
  ) {
    return current.copyWith(color: set(current.color));
  }

  BrushSettings updateColorDynamics(
    BrushSettings current,
    ColorDynamics Function(ColorDynamics dynamics) set,
  ) {
    return current.copyWith(colorDynamics: set(current.colorDynamics));
  }

  BrushSettings updateColorMix(
    BrushSettings current,
    ColorMixSettings Function(ColorMixSettings mix) set,
  ) {
    return current.copyWith(colorMix: set(current.colorMix));
  }

  BrushFloatField colorChannel({
    required String fieldId,
    required String label,
    required double value,
    required String specId,
    required BrushColor Function(BrushColor color, double next) set,
  }) {
    return BrushFloatField(
      fieldId: fieldId,
      label: label,
      value: value,
      spec: BrushControlSpecs.resolve(specId),
      onChanged: (next) => brushPanelUpdateDebounced(
        ctx,
        (current) => updateColor(current, (color) => set(color, next)),
      ),
      onChangeCommitted: (next) {
        final currentColor = ctx.ref
            .read(rightPanelBrushControllerProvider)
            .settings
            .color;
        unawaited(
          ctx.ref
              .read(editorColorCoordinatorProvider)
              .commitBrushColor(set(currentColor, next)),
        );
      },
    );
  }

  return BrushSection(
    key: const Key('brush-section-color-mix'),
    title: 'Color Dynamics & Mixing',
    child: Column(
      spacing: AppDims.gapSm,
      children: [
        BrushSubsection(
          title: 'Base Color',
          child: Column(
            spacing: AppDims.gapSm,
            children: [
              colorChannel(
                fieldId: 'color-r',
                label: 'Red',
                value: settings.color.r,
                specId: 'color.r',
                set: (color, next) => color.copyWith(r: next),
              ),
              colorChannel(
                fieldId: 'color-g',
                label: 'Green',
                value: settings.color.g,
                specId: 'color.g',
                set: (color, next) => color.copyWith(g: next),
              ),
              colorChannel(
                fieldId: 'color-b',
                label: 'Blue',
                value: settings.color.b,
                specId: 'color.b',
                set: (color, next) => color.copyWith(b: next),
              ),
              colorChannel(
                fieldId: 'color-a',
                label: 'Alpha',
                value: settings.color.a,
                specId: 'color.a',
                set: (color, next) => color.copyWith(a: next),
              ),
            ],
          ),
        ),
        BrushSubsection(
          title: 'Color Dynamics',
          child: Column(
            spacing: AppDims.gapSm,
            children: [
              brushParam(
                ctx,
                fieldId: 'colorDynamics.hue',
                label: 'Hue Shift',
                value: settings.colorDynamics.hue,
                specId: 'colorDynamics.hue.baseValue',
                set: (current, next) => updateColorDynamics(
                  current,
                  (dynamics) => dynamics.copyWith(hue: next),
                ),
              ),
              brushParam(
                ctx,
                fieldId: 'colorDynamics.saturation',
                label: 'Saturation Shift',
                value: settings.colorDynamics.saturation,
                specId: 'colorDynamics.saturation.baseValue',
                set: (current, next) => updateColorDynamics(
                  current,
                  (dynamics) => dynamics.copyWith(saturation: next),
                ),
              ),
              brushParam(
                ctx,
                fieldId: 'colorDynamics.value',
                label: 'Value Shift',
                value: settings.colorDynamics.value,
                specId: 'colorDynamics.value.baseValue',
                set: (current, next) => updateColorDynamics(
                  current,
                  (dynamics) => dynamics.copyWith(value: next),
                ),
              ),
              brushBool(
                ctx,
                fieldId: 'colorDynamics-pressureHue',
                label: 'Pressure Hue',
                value: settings.colorDynamics.pressureHue,
                set: (current, next) => updateColorDynamics(
                  current,
                  (dynamics) => dynamics.copyWith(pressureHue: next),
                ),
              ),
              brushBool(
                ctx,
                fieldId: 'colorDynamics-pressureSaturation',
                label: 'Pressure Saturation',
                value: settings.colorDynamics.pressureSaturation,
                set: (current, next) => updateColorDynamics(
                  current,
                  (dynamics) => dynamics.copyWith(pressureSaturation: next),
                ),
              ),
              brushBool(
                ctx,
                fieldId: 'colorDynamics-pressureValue',
                label: 'Pressure Value',
                value: settings.colorDynamics.pressureValue,
                set: (current, next) => updateColorDynamics(
                  current,
                  (dynamics) => dynamics.copyWith(pressureValue: next),
                ),
              ),
            ],
          ),
        ),
        BrushSubsection(
          title: 'Color Mix',
          child: Column(
            spacing: AppDims.gapSm,
            children: [
              brushParam(
                ctx,
                fieldId: 'colorMix.darken',
                label: 'Darken',
                value: settings.colorMix.darken,
                specId: 'colorMix.darken.baseValue',
                set: (current, next) => updateColorMix(
                  current,
                  (mix) => mix.copyWith(darken: next),
                ),
              ),
              brushParam(
                ctx,
                fieldId: 'colorMix.mix',
                label: 'Mix',
                value: settings.colorMix.mix,
                specId: 'colorMix.mix.baseValue',
                set: (current, next) =>
                    updateColorMix(current, (mix) => mix.copyWith(mix: next)),
              ),
              brushBool(
                ctx,
                fieldId: 'colorMix-pressureDarken',
                label: 'Pressure Darken',
                value: settings.colorMix.pressureDarken,
                set: (current, next) => updateColorMix(
                  current,
                  (mix) => mix.copyWith(pressureDarken: next),
                ),
              ),
              brushBool(
                ctx,
                fieldId: 'colorMix-pressureMix',
                label: 'Pressure Mix',
                value: settings.colorMix.pressureMix,
                set: (current, next) => updateColorMix(
                  current,
                  (mix) => mix.copyWith(pressureMix: next),
                ),
              ),
            ],
          ),
        ),
      ],
    ),
  );
}
