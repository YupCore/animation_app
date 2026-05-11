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
import 'package:shadcn_flutter/shadcn_flutter.dart';

const BrushPanelSectionDescriptor rotationScatterMirrorBrushSection =
    BrushPanelSectionDescriptor(
      id: 'rotation_scatter_mirror',
      build: _buildRotationScatterMirrorBrushSection,
    );

Widget _buildRotationScatterMirrorBrushSection(BrushPanelContext ctx) {
  final settings = brushPanelSelect(
    ctx,
    (s) => (
      angle: s.angle,
      rotationMode: s.rotationMode,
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
            ctx,
            (current) => current.copyWith(angle: next),
          ),
          onChangeCommitted: (next) =>
              brushPanelUpdate(ctx, (current) => current.copyWith(angle: next)),
        ),
        BrushEnumField<RotationMode>(
          label: 'Rotation Mode',
          value: settings.rotationMode,
          values: RotationMode.values,
          labelBuilder: rotationModeName,
          onChanged: (next) => brushPanelUpdate(
            ctx,
            (current) => current.copyWith(rotationMode: next),
          ),
        ),
        brushPanelParam(
          ctx: ctx,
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
                  ctx,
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
                  ctx,
                  (current) => current.copyWith(
                    scatter: current.scatter.copyWith(axisY: next),
                  ),
                ),
              ),
              brushPanelParam(
                ctx: ctx,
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
                  ctx,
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
                  ctx,
                  (current) => current.copyWith(
                    mirror: current.mirror.copyWith(verticalEnabled: next),
                  ),
                ),
              ),
              brushPanelParam(
                ctx: ctx,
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
