import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_enum_field.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_section.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_section_fields.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_section_labels.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_section_updates.dart';
import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class EraserToolPropertiesPanel extends ConsumerWidget {
  const EraserToolPropertiesPanel({super.key});

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final settings = brushPanelSelect(
      ref,
      (s) => (
        size: s.size,
        opacity: s.opacity,
        flow: s.flow,
        hardness: s.hardness,
        spacing: s.spacing,
        dabShape: s.dabShape,
        ratio: s.ratio,
        softness: s.softness,
        sharpness: s.sharpness,
      ),
    );

    return CustomScrollView(
      slivers: [
        SliverPadding(
          padding: const EdgeInsets.all(AppDims.gapXl),
          sliver: SliverList(
            delegate: SliverChildListDelegate.fixed([
              BrushSection(
                key: const Key('eraser-tool-section-essentials'),
                title: 'Eraser',
                child: Column(
                  spacing: AppDims.gapSm,
                  children: [
                    brushParam(
                      ref,
                      fieldId: 'eraserTool.size',
                      label: 'Size',
                      value: settings.size,
                      specId: 'size.baseValue',
                      set: (current, next) => current.copyWith(size: next),
                    ),
                    brushParam(
                      ref,
                      fieldId: 'eraserTool.opacity',
                      label: 'Strength',
                      value: settings.opacity,
                      specId: 'opacity.baseValue',
                      set: (current, next) => current.copyWith(opacity: next),
                    ),
                    brushParam(
                      ref,
                      fieldId: 'eraserTool.flow',
                      label: 'Flow',
                      value: settings.flow,
                      specId: 'flow.baseValue',
                      set: (current, next) => current.copyWith(flow: next),
                    ),
                    brushParam(
                      ref,
                      fieldId: 'eraserTool.hardness',
                      label: 'Hardness',
                      value: settings.hardness,
                      specId: 'hardness.baseValue',
                      set: (current, next) => current.copyWith(hardness: next),
                    ),
                    brushParam(
                      ref,
                      fieldId: 'eraserTool.spacing',
                      label: 'Spacing',
                      value: settings.spacing,
                      specId: 'spacing.baseValue',
                      set: (current, next) => current.copyWith(spacing: next),
                    ),
                  ],
                ),
              ),
              const SizedBox(height: AppDims.gapLg),
              BrushSection(
                key: const Key('eraser-tool-section-tip-shape'),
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
                      fieldId: 'eraserTool.ratio',
                      label: 'Ratio',
                      value: settings.ratio,
                      specId: 'ratio.baseValue',
                      set: (current, next) => current.copyWith(ratio: next),
                    ),
                    brushParam(
                      ref,
                      fieldId: 'eraserTool.softness',
                      label: 'Softness',
                      value: settings.softness,
                      specId: 'softness.baseValue',
                      set: (current, next) => current.copyWith(softness: next),
                    ),
                    brushParam(
                      ref,
                      fieldId: 'eraserTool.sharpness',
                      label: 'Sharpness',
                      value: settings.sharpness,
                      specId: 'sharpness.baseValue',
                      set: (current, next) => current.copyWith(sharpness: next),
                    ),
                  ],
                ),
              ),
            ]),
          ),
        ),
      ],
    );
  }
}
