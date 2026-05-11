import 'dart:async';

import 'package:animation_app/features/editor_shell/application/editor_color_coordinator.dart';
import 'package:animation_app/features/right_panel/application/right_panel_brush_controller.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_control_specs.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_float_field.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_section.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_panel_section_descriptor.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_section_fields.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_section_updates.dart';
import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

const BrushPanelSectionDescriptor colorDynamicsMixingBrushSection =
    BrushPanelSectionDescriptor(
      id: 'color_dynamics_mixing',
      widget: _ColorDynamicsMixingSection(),
    );

class _ColorDynamicsMixingSection extends StatelessWidget {
  const _ColorDynamicsMixingSection();

  @override
  Widget build(BuildContext context) {
    return const BrushSection(
      key: Key('brush-section-color-mix'),
      title: 'Color Dynamics & Mixing',
      child: Column(
        spacing: AppDims.gapSm,
        children: [
          _BaseColorControls(),
          _ColorDynamicsControls(),
          _ColorMixControls(),
        ],
      ),
    );
  }
}

class _BaseColorControls extends ConsumerWidget {
  const _BaseColorControls();

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final color = brushPanelSelect(ref, (s) => s.color);

    BrushSettings updateColor(
      BrushSettings current,
      BrushColor Function(BrushColor color) set,
    ) {
      return current.copyWith(color: set(current.color));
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
          ref,
          (current) => updateColor(current, (color) => set(color, next)),
        ),
        onChangeCommitted: (next) {
          final currentColor = ref
              .read(rightPanelBrushControllerProvider)
              .settings
              .color;
          unawaited(
            ref
                .read(editorColorCoordinatorProvider)
                .commitBrushColor(set(currentColor, next)),
          );
        },
      );
    }

    return BrushSubsection(
      title: 'Base Color',
      child: Column(
        spacing: AppDims.gapSm,
        children: [
          colorChannel(
            fieldId: 'color-r',
            label: 'Red',
            value: color.r,
            specId: 'color.r',
            set: (color, next) => color.copyWith(r: next),
          ),
          colorChannel(
            fieldId: 'color-g',
            label: 'Green',
            value: color.g,
            specId: 'color.g',
            set: (color, next) => color.copyWith(g: next),
          ),
          colorChannel(
            fieldId: 'color-b',
            label: 'Blue',
            value: color.b,
            specId: 'color.b',
            set: (color, next) => color.copyWith(b: next),
          ),
          colorChannel(
            fieldId: 'color-a',
            label: 'Alpha',
            value: color.a,
            specId: 'color.a',
            set: (color, next) => color.copyWith(a: next),
          ),
        ],
      ),
    );
  }
}

class _ColorDynamicsControls extends ConsumerWidget {
  const _ColorDynamicsControls();

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final dynamics = brushPanelSelect(ref, (s) => s.colorDynamics);

    BrushSettings updateColorDynamics(
      BrushSettings current,
      ColorDynamics Function(ColorDynamics dynamics) set,
    ) {
      return current.copyWith(colorDynamics: set(current.colorDynamics));
    }

    return BrushSubsection(
      title: 'Color Dynamics',
      child: Column(
        spacing: AppDims.gapSm,
        children: [
          brushParam(
            ref,
            fieldId: 'colorDynamics.hue',
            label: 'Hue Shift',
            value: dynamics.hue,
            specId: 'colorDynamics.hue.baseValue',
            set: (current, next) => updateColorDynamics(
              current,
              (dynamics) => dynamics.copyWith(hue: next),
            ),
          ),
          brushParam(
            ref,
            fieldId: 'colorDynamics.saturation',
            label: 'Saturation Shift',
            value: dynamics.saturation,
            specId: 'colorDynamics.saturation.baseValue',
            set: (current, next) => updateColorDynamics(
              current,
              (dynamics) => dynamics.copyWith(saturation: next),
            ),
          ),
          brushParam(
            ref,
            fieldId: 'colorDynamics.value',
            label: 'Value Shift',
            value: dynamics.value,
            specId: 'colorDynamics.value.baseValue',
            set: (current, next) => updateColorDynamics(
              current,
              (dynamics) => dynamics.copyWith(value: next),
            ),
          ),
          brushBool(
            ref,
            fieldId: 'colorDynamics-pressureHue',
            label: 'Pressure Hue',
            value: dynamics.pressureHue,
            set: (current, next) => updateColorDynamics(
              current,
              (dynamics) => dynamics.copyWith(pressureHue: next),
            ),
          ),
          brushBool(
            ref,
            fieldId: 'colorDynamics-pressureSaturation',
            label: 'Pressure Saturation',
            value: dynamics.pressureSaturation,
            set: (current, next) => updateColorDynamics(
              current,
              (dynamics) => dynamics.copyWith(pressureSaturation: next),
            ),
          ),
          brushBool(
            ref,
            fieldId: 'colorDynamics-pressureValue',
            label: 'Pressure Value',
            value: dynamics.pressureValue,
            set: (current, next) => updateColorDynamics(
              current,
              (dynamics) => dynamics.copyWith(pressureValue: next),
            ),
          ),
        ],
      ),
    );
  }
}

class _ColorMixControls extends ConsumerWidget {
  const _ColorMixControls();

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final mix = brushPanelSelect(ref, (s) => s.colorMix);

    BrushSettings updateColorMix(
      BrushSettings current,
      ColorMixSettings Function(ColorMixSettings mix) set,
    ) {
      return current.copyWith(colorMix: set(current.colorMix));
    }

    return BrushSubsection(
      title: 'Color Mix',
      child: Column(
        spacing: AppDims.gapSm,
        children: [
          brushParam(
            ref,
            fieldId: 'colorMix.darken',
            label: 'Darken',
            value: mix.darken,
            specId: 'colorMix.darken.baseValue',
            set: (current, next) =>
                updateColorMix(current, (mix) => mix.copyWith(darken: next)),
          ),
          brushParam(
            ref,
            fieldId: 'colorMix.mix',
            label: 'Mix',
            value: mix.mix,
            specId: 'colorMix.mix.baseValue',
            set: (current, next) =>
                updateColorMix(current, (mix) => mix.copyWith(mix: next)),
          ),
          brushBool(
            ref,
            fieldId: 'colorMix-pressureDarken',
            label: 'Pressure Darken',
            value: mix.pressureDarken,
            set: (current, next) => updateColorMix(
              current,
              (mix) => mix.copyWith(pressureDarken: next),
            ),
          ),
          brushBool(
            ref,
            fieldId: 'colorMix-pressureMix',
            label: 'Pressure Mix',
            value: mix.pressureMix,
            set: (current, next) => updateColorMix(
              current,
              (mix) => mix.copyWith(pressureMix: next),
            ),
          ),
        ],
      ),
    );
  }
}
