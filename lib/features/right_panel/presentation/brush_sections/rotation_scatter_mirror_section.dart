import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_panel_section_descriptor.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_control_specs.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_bool_field.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_enum_field.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_float_field.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_section.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_section_fields.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_section_labels.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_section_updates.dart';
import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

const BrushPanelSectionDescriptor rotationScatterMirrorBrushSection =
    BrushPanelSectionDescriptor(
      id: 'rotation_scatter_mirror',
      widget: Consumer(builder: _buildRotationScatterMirrorBrushSection),
    );

Widget _buildRotationScatterMirrorBrushSection(
  BuildContext context,
  WidgetRef ref,
  Widget? child,
) {
  final settings = brushPanelSelect(
    ref,
    (s) => (
      angle: s.angle,
      rotationMode: s.rotationMode,
      rotationSmoothingSeconds: s.rotationSmoothingSeconds,
      rotationAmount: s.rotationAmount,
      scatter: s.scatter,
      mirror: s.mirror,
    ),
  );
  return BrushSection(
    key: const Key('brush-section-rotation-scatter-mirror'),
    title: 'Rotation / Scatter / Mirror',
    child: Column(
      spacing: AppDims.gapSm,
      children: [
        BrushFloatField(
          fieldId: 'angle',
          label: 'Angle',
          value: settings.angle,
          spec: BrushControlSpecs.resolve('angle'),
          onChanged: (next) => brushPanelUpdateDebounced(
            ref,
            (current) => current.copyWith(angle: next),
          ),
          onChangeCommitted: (next) =>
              brushPanelUpdate(ref, (current) => current.copyWith(angle: next)),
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
          fieldId: 'rotation-smoothing-seconds',
          label: 'Rotation Smoothing (s)',
          value: settings.rotationSmoothingSeconds,
          spec: BrushControlSpecs.resolve('rotationSmoothingSeconds'),
          onChanged: (next) => brushPanelUpdateDebounced(
            ref,
            (current) => current.copyWith(rotationSmoothingSeconds: next),
          ),
          onChangeCommitted: (next) => brushPanelUpdate(
            ref,
            (current) => current.copyWith(rotationSmoothingSeconds: next),
          ),
        ),
        brushPanelParam(
          ref: ref,
          fieldId: 'rotationAmount',
          label: 'Rotation Amount',
          value: settings.rotationAmount,
          baseSpec: BrushControlSpecs.resolve('rotationAmount.baseValue'),
          onChanged: (next) =>
              (current) => current.copyWith(rotationAmount: next),
        ),
        BrushSubsection(
          title: 'Scatter',
          child: Column(
            spacing: AppDims.gapSm,
            children: [
              BrushBoolField(
                fieldId: 'scatter-axisX',
                label: 'Scatter X Axis',
                value: settings.scatter.axisX,
                onChanged: (next) => brushPanelUpdate(
                  ref,
                  (current) => current.copyWith(
                    scatter: current.scatter.copyWith(axisX: next),
                  ),
                ),
              ),
              BrushBoolField(
                fieldId: 'scatter-axisY',
                label: 'Scatter Y Axis',
                value: settings.scatter.axisY,
                onChanged: (next) => brushPanelUpdate(
                  ref,
                  (current) => current.copyWith(
                    scatter: current.scatter.copyWith(axisY: next),
                  ),
                ),
              ),
              brushPanelParam(
                ref: ref,
                fieldId: 'scatter.amount',
                label: 'Scatter Amount',
                value: settings.scatter.amount,
                baseSpec: BrushControlSpecs.resolve('scatter.amount.baseValue'),
                onChanged: (next) =>
                    (current) => current.copyWith(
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
              BrushBoolField(
                fieldId: 'mirror-horizontal',
                label: 'Mirror Horizontal',
                value: settings.mirror.horizontalEnabled,
                onChanged: (next) => brushPanelUpdate(
                  ref,
                  (current) => current.copyWith(
                    mirror: current.mirror.copyWith(horizontalEnabled: next),
                  ),
                ),
              ),
              BrushBoolField(
                fieldId: 'mirror-vertical',
                label: 'Mirror Vertical',
                value: settings.mirror.verticalEnabled,
                onChanged: (next) => brushPanelUpdate(
                  ref,
                  (current) => current.copyWith(
                    mirror: current.mirror.copyWith(verticalEnabled: next),
                  ),
                ),
              ),
              brushPanelParam(
                ref: ref,
                fieldId: 'mirror.sensor',
                label: 'Mirror Sensor',
                value: settings.mirror.sensor,
                baseSpec: BrushControlSpecs.resolve('mirror.sensor.baseValue'),
                onChanged: (next) =>
                    (current) => current.copyWith(
                      mirror: current.mirror.copyWith(sensor: next),
                    ),
              ),
            ],
          ),
        ),
      ],
    ),
  );
}
