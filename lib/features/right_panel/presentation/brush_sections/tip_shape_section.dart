import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_panel_section_descriptor.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_control_specs.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_float_field.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_section.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_section_fields.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_section_updates.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

const BrushPanelSectionDescriptor tipShapeBrushSection =
    BrushPanelSectionDescriptor(
      id: 'tip_shape',
      widget: _TipShapeBrushSection(),
    );

class _TipShapeBrushSection extends ConsumerWidget {
  const _TipShapeBrushSection();

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final settings = brushPanelSelect(
      ref,
      (s) => (
        size: s.size,
        opacity: s.opacity,
        flow: s.flow,
        hardness: s.hardness,
        sharpness: s.sharpness,
        spacing: s.spacing,
        ratio: s.ratio,
        softness: s.softness,
        sharpnessThreshold: s.sharpnessThreshold,
      ),
    );
    return BrushSection(
      key: const Key('brush-section-tip-shape'),
      title: 'Tip & Shape',
      child: Column(
        spacing: AppDims.gapSm,
        children: [
          brushPanelParam(
            ref: ref,
            fieldId: 'size',
            label: 'Size',
            value: settings.size,
            baseSpec: BrushControlSpecs.resolve('size.baseValue'),
            onChanged: (next) =>
                (current) => current.copyWith(size: next),
          ),
          brushPanelParam(
            ref: ref,
            fieldId: 'opacity',
            label: 'Opacity',
            value: settings.opacity,
            baseSpec: BrushControlSpecs.resolve('opacity.baseValue'),
            onChanged: (next) =>
                (current) => current.copyWith(opacity: next),
          ),
          brushPanelParam(
            ref: ref,
            fieldId: 'flow',
            label: 'Flow',
            value: settings.flow,
            baseSpec: BrushControlSpecs.resolve('flow.baseValue'),
            onChanged: (next) =>
                (current) => current.copyWith(flow: next),
          ),
          brushPanelParam(
            ref: ref,
            fieldId: 'hardness',
            label: 'Hardness',
            value: settings.hardness,
            baseSpec: BrushControlSpecs.resolve('hardness.baseValue'),
            onChanged: (next) =>
                (current) => current.copyWith(hardness: next),
          ),
          brushPanelParam(
            ref: ref,
            fieldId: 'sharpness',
            label: 'Sharpness',
            value: settings.sharpness,
            baseSpec: BrushControlSpecs.resolve('sharpness.baseValue'),
            onChanged: (next) =>
                (current) => current.copyWith(sharpness: next),
          ),
          brushPanelParam(
            ref: ref,
            fieldId: 'spacing',
            label: 'Spacing',
            value: settings.spacing,
            baseSpec: BrushControlSpecs.resolve('spacing.baseValue'),
            onChanged: (next) =>
                (current) => current.copyWith(spacing: next),
          ),
          brushPanelParam(
            ref: ref,
            fieldId: 'ratio',
            label: 'Ratio',
            value: settings.ratio,
            baseSpec: BrushControlSpecs.resolve('ratio.baseValue'),
            onChanged: (next) =>
                (current) => current.copyWith(ratio: next),
          ),
          brushPanelParam(
            ref: ref,
            fieldId: 'softness',
            label: 'Softness',
            value: settings.softness,
            baseSpec: BrushControlSpecs.resolve('softness.baseValue'),
            onChanged: (next) =>
                (current) => current.copyWith(softness: next),
          ),
          BrushFloatField(
            fieldId: 'sharpnessThreshold',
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
    );
  }
}
