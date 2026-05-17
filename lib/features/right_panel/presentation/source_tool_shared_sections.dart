import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_control_specs.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_enum_field.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_float_field.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_section.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_section_fields.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_section_labels.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_section_updates.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/masking_section.dart';
import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

List<Widget> sourceToolSharedSections({
  required WidgetRef ref,
  required String toolId,
}) {
  final settings = brushPanelSelect(
    ref,
    (s) => (
      size: s.size,
      opacity: s.opacity,
      flow: s.flow,
      hardness: s.hardness,
      spacing: s.spacing,
      smoothing: s.smoothing,
      dabShape: s.dabShape,
      ratio: s.ratio,
      softness: s.softness,
      sharpness: s.sharpness,
      hfade: s.hfade,
      vfade: s.vfade,
      density: s.density,
      randomness: s.randomness,
      sharpnessThreshold: s.sharpnessThreshold,
      dabsPerBasicRadius: s.dabsPerBasicRadius,
      dabsPerActualRadius: s.dabsPerActualRadius,
      dabsPerSecond: s.dabsPerSecond,
      angle: s.angle,
      rotationMode: s.rotationMode,
      rotationSmoothingSeconds: s.rotationSmoothingSeconds,
      rotationAmount: s.rotationAmount,
      scatter: s.scatter,
      mirror: s.mirror,
      precision: s.precision,
    ),
  );

  return [
    BrushSection(
      key: Key('$toolId-tool-section-essentials'),
      title: 'Essentials',
      child: Column(
        spacing: AppDims.gapSm,
        children: [
          brushParam(
            ref,
            fieldId: '$toolId.size',
            label: 'Size',
            value: settings.size,
            specId: 'size.baseValue',
            set: (current, next) => current.copyWith(size: next),
          ),
          brushParam(
            ref,
            fieldId: '$toolId.opacity',
            label: 'Opacity',
            value: settings.opacity,
            specId: 'opacity.baseValue',
            set: (current, next) => current.copyWith(opacity: next),
          ),
          brushParam(
            ref,
            fieldId: '$toolId.flow',
            label: 'Flow',
            value: settings.flow,
            specId: 'flow.baseValue',
            set: (current, next) => current.copyWith(flow: next),
          ),
          brushParam(
            ref,
            fieldId: '$toolId.hardness',
            label: 'Hardness',
            value: settings.hardness,
            specId: 'hardness.baseValue',
            set: (current, next) => current.copyWith(hardness: next),
          ),
          brushParam(
            ref,
            fieldId: '$toolId.spacing',
            label: 'Spacing',
            value: settings.spacing,
            specId: 'spacing.baseValue',
            set: (current, next) => current.copyWith(spacing: next),
          ),
          brushFloat(
            ref,
            fieldId: '$toolId.smoothing',
            label: 'Smoothing',
            value: settings.smoothing,
            specId: 'smoothing',
            set: (current, next) => current.copyWith(smoothing: next),
          ),
        ],
      ),
    ),
    BrushSection(
      key: Key('$toolId-tool-section-tip-shape'),
      title: 'Tip Shape',
      child: Column(
        spacing: AppDims.gapSm,
        children: [
          BrushEnumField<DabShape>(
            label: 'Dab Shape',
            value: settings.dabShape,
            values: DabShape.values,
            labelBuilder: dabShapeName,
            onChanged: (next) => brushPanelUpdate(
              ref,
              (current) => current.copyWith(dabShape: next),
            ),
          ),
          brushParam(
            ref,
            fieldId: '$toolId.ratio',
            label: 'Ratio',
            value: settings.ratio,
            specId: 'ratio.baseValue',
            set: (current, next) => current.copyWith(ratio: next),
          ),
          brushParam(
            ref,
            fieldId: '$toolId.softness',
            label: 'Softness',
            value: settings.softness,
            specId: 'softness.baseValue',
            set: (current, next) => current.copyWith(softness: next),
          ),
          brushParam(
            ref,
            fieldId: '$toolId.sharpness',
            label: 'Sharpness',
            value: settings.sharpness,
            specId: 'sharpness.baseValue',
            set: (current, next) => current.copyWith(sharpness: next),
          ),
          brushFloat(
            ref,
            fieldId: '$toolId.hfade',
            label: 'Horizontal Fade',
            value: settings.hfade,
            specId: 'hfade',
            set: (current, next) => current.copyWith(hfade: next),
          ),
          brushFloat(
            ref,
            fieldId: '$toolId.vfade',
            label: 'Vertical Fade',
            value: settings.vfade,
            specId: 'vfade',
            set: (current, next) => current.copyWith(vfade: next),
          ),
          brushFloat(
            ref,
            fieldId: '$toolId.density',
            label: 'Density',
            value: settings.density,
            specId: 'density',
            set: (current, next) => current.copyWith(density: next),
          ),
          brushFloat(
            ref,
            fieldId: '$toolId.randomness',
            label: 'Randomness',
            value: settings.randomness,
            specId: 'randomness',
            set: (current, next) => current.copyWith(randomness: next),
          ),
          BrushFloatField(
            fieldId: '$toolId.sharpnessThreshold',
            label: 'Sharpness Threshold',
            value: settings.sharpnessThreshold,
            spec: BrushControlSpecs.resolve('sharpnessThreshold'),
            onChanged: (next) => brushPanelUpdateDebounced(
              ref,
              (current) => current.copyWith(sharpnessThreshold: next),
            ),
            onChangeCommitted: (next) => brushPanelUpdate(
              ref,
              (current) => current.copyWith(sharpnessThreshold: next),
            ),
          ),
        ],
      ),
    ),
    BrushSection(
      key: Key('$toolId-tool-section-stroke-behavior'),
      title: 'Stroke Behavior',
      child: Column(
        spacing: AppDims.gapSm,
        children: [
          brushFloat(
            ref,
            fieldId: '$toolId.dabsPerBasicRadius',
            label: 'Dabs / Basic Radius',
            value: settings.dabsPerBasicRadius,
            specId: 'dabsPerBasicRadius',
            set: (current, next) => current.copyWith(dabsPerBasicRadius: next),
          ),
          brushFloat(
            ref,
            fieldId: '$toolId.dabsPerActualRadius',
            label: 'Dabs / Actual Radius',
            value: settings.dabsPerActualRadius,
            specId: 'dabsPerActualRadius',
            set: (current, next) => current.copyWith(dabsPerActualRadius: next),
          ),
          brushFloat(
            ref,
            fieldId: '$toolId.dabsPerSecond',
            label: 'Dabs / Second',
            value: settings.dabsPerSecond,
            specId: 'dabsPerSecond',
            set: (current, next) => current.copyWith(dabsPerSecond: next),
          ),
          BrushSubsection(
            title: 'Rotation',
            child: Column(
              spacing: AppDims.gapSm,
              children: [
                BrushFloatField(
                  fieldId: '$toolId.angle',
                  label: 'Angle',
                  value: settings.angle,
                  spec: BrushControlSpecs.resolve('angle'),
                  onChanged: (next) => brushPanelUpdateDebounced(
                    ref,
                    (current) => current.copyWith(angle: next),
                  ),
                  onChangeCommitted: (next) => brushPanelUpdate(
                    ref,
                    (current) => current.copyWith(angle: next),
                  ),
                ),
                BrushEnumField<RotationMode>(
                  label: 'Rotation Mode',
                  value: settings.rotationMode,
                  values: RotationMode.values,
                  labelBuilder: rotationModeName,
                  onChanged: (next) => brushPanelUpdate(
                    ref,
                    (current) => current.copyWith(rotationMode: next),
                  ),
                ),
                BrushFloatField(
                  fieldId: '$toolId.rotationSmoothingSeconds',
                  label: 'Rotation Smoothing (s)',
                  value: settings.rotationSmoothingSeconds,
                  spec: BrushControlSpecs.resolve('rotationSmoothingSeconds'),
                  onChanged: (next) => brushPanelUpdateDebounced(
                    ref,
                    (current) =>
                        current.copyWith(rotationSmoothingSeconds: next),
                  ),
                  onChangeCommitted: (next) => brushPanelUpdate(
                    ref,
                    (current) =>
                        current.copyWith(rotationSmoothingSeconds: next),
                  ),
                ),
                brushParam(
                  ref,
                  fieldId: '$toolId.rotationAmount',
                  label: 'Rotation Amount',
                  value: settings.rotationAmount,
                  specId: 'rotationAmount.baseValue',
                  set: (current, next) =>
                      current.copyWith(rotationAmount: next),
                ),
              ],
            ),
          ),
          BrushSubsection(
            title: 'Scatter',
            child: Column(
              spacing: AppDims.gapSm,
              children: [
                brushBool(
                  ref,
                  fieldId: '$toolId.scatter-axisX',
                  label: 'Scatter X Axis',
                  value: settings.scatter.axisX,
                  set: (current, next) => current.copyWith(
                    scatter: current.scatter.copyWith(axisX: next),
                  ),
                ),
                brushBool(
                  ref,
                  fieldId: '$toolId.scatter-axisY',
                  label: 'Scatter Y Axis',
                  value: settings.scatter.axisY,
                  set: (current, next) => current.copyWith(
                    scatter: current.scatter.copyWith(axisY: next),
                  ),
                ),
                brushParam(
                  ref,
                  fieldId: '$toolId.scatter.amount',
                  label: 'Scatter Amount',
                  value: settings.scatter.amount,
                  specId: 'scatter.amount.baseValue',
                  set: (current, next) => current.copyWith(
                    scatter: current.scatter.copyWith(amount: next),
                  ),
                ),
              ],
            ),
          ),
          BrushSubsection(
            title: 'Mirror',
            child: Column(
              spacing: AppDims.gapSm,
              children: [
                brushBool(
                  ref,
                  fieldId: '$toolId.mirror-horizontal',
                  label: 'Mirror Horizontal',
                  value: settings.mirror.horizontalEnabled,
                  set: (current, next) => current.copyWith(
                    mirror: current.mirror.copyWith(horizontalEnabled: next),
                  ),
                ),
                brushBool(
                  ref,
                  fieldId: '$toolId.mirror-vertical',
                  label: 'Mirror Vertical',
                  value: settings.mirror.verticalEnabled,
                  set: (current, next) => current.copyWith(
                    mirror: current.mirror.copyWith(verticalEnabled: next),
                  ),
                ),
                brushParam(
                  ref,
                  fieldId: '$toolId.mirror.sensor',
                  label: 'Mirror Sensor',
                  value: settings.mirror.sensor,
                  specId: 'mirror.sensor.baseValue',
                  set: (current, next) => current.copyWith(
                    mirror: current.mirror.copyWith(sensor: next),
                  ),
                ),
              ],
            ),
          ),
        ],
      ),
    ),
    BrushSection(
      key: Key('$toolId-tool-section-precision'),
      title: 'Precision',
      child: Column(
        spacing: AppDims.gapSm,
        children: [
          brushFloat(
            ref,
            fieldId: '$toolId.precision-maxPressureDelta',
            label: 'Max Pressure Delta',
            value: settings.precision.maxPressureDelta,
            specId: 'precision.maxPressureDelta',
            set: (current, next) => current.copyWith(
              precision: current.precision.copyWith(maxPressureDelta: next),
            ),
          ),
          brushFloat(
            ref,
            fieldId: '$toolId.precision-antiAliasing',
            label: 'Anti Aliasing',
            value: settings.precision.antiAliasing,
            specId: 'precision.antiAliasing',
            set: (current, next) => current.copyWith(
              precision: current.precision.copyWith(antiAliasing: next),
            ),
          ),
          brushBool(
            ref,
            fieldId: '$toolId.precision-autoSmoothing',
            label: 'Auto Smoothing',
            value: settings.precision.autoSmoothing,
            set: (current, next) => current.copyWith(
              precision: current.precision.copyWith(autoSmoothing: next),
            ),
          ),
          brushBool(
            ref,
            fieldId: '$toolId.precision-weightedSmoothing',
            label: 'Weighted Smoothing',
            value: settings.precision.useWeightedSmoothing,
            set: (current, next) => current.copyWith(
              precision: current.precision.copyWith(useWeightedSmoothing: next),
            ),
          ),
        ],
      ),
    ),
    KeyedSubtree(
      key: Key('$toolId-tool-section-masking'),
      child: maskingBrushSection.widget,
    ),
  ];
}
