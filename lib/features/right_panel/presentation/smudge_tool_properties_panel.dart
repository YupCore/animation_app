import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_control_specs.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_float_field.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_section.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_enum_field.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_section_labels.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_section_updates.dart';
import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class SmudgeToolPropertiesPanel extends ConsumerWidget {
  const SmudgeToolPropertiesPanel({super.key});

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final settings = brushPanelSelect(
      ref,
      (s) => (size: s.size, smudge: s.smudge),
    );

    BrushSettings updateSmudge(
      BrushSettings current,
      SmudgeSettings Function(SmudgeSettings smudge) set,
    ) {
      return current.copyWith(smudge: set(current.smudge));
    }

    return CustomScrollView(
      slivers: [
        SliverPadding(
          padding: const EdgeInsets.all(AppDims.gapXl),
          sliver: SliverList(
            delegate: SliverChildListDelegate.fixed([
              BrushSection(
                key: const Key('smudge-tool-section-size'),
                title: 'Size',
                child: Column(
                  spacing: AppDims.gapSm,
                  children: [
                    BrushFloatField(
                      fieldId: 'smudgeTool.size.base',
                      label: 'Size',
                      value: settings.size.baseValue,
                      spec: BrushControlSpecs.resolve('size.baseValue'),
                      onChanged: (next) => brushPanelUpdateDebounced(
                        ref,
                        (current) => current.copyWith(
                          size: current.size.copyWith(baseValue: next),
                        ),
                      ),
                      onChangeCommitted: (next) => brushPanelUpdate(
                        ref,
                        (current) => current.copyWith(
                          size: current.size.copyWith(baseValue: next),
                        ),
                      ),
                    ),
                  ],
                ),
              ),
              const SizedBox(height: AppDims.gapLg),
              BrushSection(
                key: const Key('smudge-tool-section-smudge'),
                title: 'Smudge',
                child: Column(
                  spacing: AppDims.gapSm,
                  children: [
                    BrushEnumField<SmudgeMode>(
                      label: 'Mode',
                      value: settings.smudge.mode,
                      values: SmudgeMode.values,
                      labelBuilder: smudgeModeName,
                      onChanged: (next) => brushPanelUpdate(
                        ref,
                        (current) => updateSmudge(
                          current,
                          (smudge) => smudge.copyWith(mode: next),
                        ),
                      ),
                    ),
                    BrushFloatField(
                      fieldId: 'smudgeTool.pickup.base',
                      label: 'Pickup',
                      value: settings.smudge.pickup.baseValue,
                      spec: BrushControlSpecs.resolve(
                        'smudge.pickup.baseValue',
                      ),
                      onChanged: (next) => brushPanelUpdateDebounced(
                        ref,
                        (current) => updateSmudge(
                          current,
                          (smudge) => smudge.copyWith(
                            pickup: smudge.pickup.copyWith(baseValue: next),
                          ),
                        ),
                      ),
                      onChangeCommitted: (next) => brushPanelUpdate(
                        ref,
                        (current) => updateSmudge(
                          current,
                          (smudge) => smudge.copyWith(
                            pickup: smudge.pickup.copyWith(baseValue: next),
                          ),
                        ),
                      ),
                    ),
                    BrushFloatField(
                      fieldId: 'smudgeTool.length.base',
                      label: 'Length',
                      value: settings.smudge.length.baseValue,
                      spec: BrushControlSpecs.resolve(
                        'smudge.length.baseValue',
                      ),
                      onChanged: (next) => brushPanelUpdateDebounced(
                        ref,
                        (current) => updateSmudge(
                          current,
                          (smudge) => smudge.copyWith(
                            length: smudge.length.copyWith(baseValue: next),
                          ),
                        ),
                      ),
                      onChangeCommitted: (next) => brushPanelUpdate(
                        ref,
                        (current) => updateSmudge(
                          current,
                          (smudge) => smudge.copyWith(
                            length: smudge.length.copyWith(baseValue: next),
                          ),
                        ),
                      ),
                    ),
                    BrushFloatField(
                      fieldId: 'smudgeTool.radius.base',
                      label: 'Radius',
                      value: settings.smudge.radius.baseValue,
                      spec: BrushControlSpecs.resolve(
                        'smudge.radius.baseValue',
                      ),
                      onChanged: (next) => brushPanelUpdateDebounced(
                        ref,
                        (current) => updateSmudge(
                          current,
                          (smudge) => smudge.copyWith(
                            radius: smudge.radius.copyWith(baseValue: next),
                          ),
                        ),
                      ),
                      onChangeCommitted: (next) => brushPanelUpdate(
                        ref,
                        (current) => updateSmudge(
                          current,
                          (smudge) => smudge.copyWith(
                            radius: smudge.radius.copyWith(baseValue: next),
                          ),
                        ),
                      ),
                    ),
                    BrushFloatField(
                      fieldId: 'smudgeTool.colorBlend.base',
                      label: 'Strength',
                      value: settings.smudge.colorBlend.baseValue,
                      spec: BrushControlSpecs.resolve(
                        'smudge.colorBlend.baseValue',
                      ),
                      onChanged: (next) => brushPanelUpdateDebounced(
                        ref,
                        (current) => updateSmudge(
                          current,
                          (smudge) => smudge.copyWith(
                            colorBlend: smudge.colorBlend.copyWith(
                              baseValue: next,
                            ),
                          ),
                        ),
                      ),
                      onChangeCommitted: (next) => brushPanelUpdate(
                        ref,
                        (current) => updateSmudge(
                          current,
                          (smudge) => smudge.copyWith(
                            colorBlend: smudge.colorBlend.copyWith(
                              baseValue: next,
                            ),
                          ),
                        ),
                      ),
                    ),
                    BrushFloatField(
                      fieldId: 'smudgeTool.transparency.base',
                      label: 'Transparency',
                      value: settings.smudge.transparency.baseValue,
                      spec: BrushControlSpecs.resolve(
                        'smudge.transparency.baseValue',
                      ),
                      onChanged: (next) => brushPanelUpdateDebounced(
                        ref,
                        (current) => updateSmudge(
                          current,
                          (smudge) => smudge.copyWith(
                            transparency: smudge.transparency.copyWith(
                              baseValue: next,
                            ),
                          ),
                        ),
                      ),
                      onChangeCommitted: (next) => brushPanelUpdate(
                        ref,
                        (current) => updateSmudge(
                          current,
                          (smudge) => smudge.copyWith(
                            transparency: smudge.transparency.copyWith(
                              baseValue: next,
                            ),
                          ),
                        ),
                      ),
                    ),
                    BrushFloatField(
                      fieldId: 'smudgeTool.bucket.base',
                      label: 'Bucket',
                      value: settings.smudge.bucket.baseValue,
                      spec: BrushControlSpecs.resolve(
                        'smudge.bucket.baseValue',
                      ),
                      onChanged: (next) => brushPanelUpdateDebounced(
                        ref,
                        (current) => updateSmudge(
                          current,
                          (smudge) => smudge.copyWith(
                            bucket: smudge.bucket.copyWith(baseValue: next),
                          ),
                        ),
                      ),
                      onChangeCommitted: (next) => brushPanelUpdate(
                        ref,
                        (current) => updateSmudge(
                          current,
                          (smudge) => smudge.copyWith(
                            bucket: smudge.bucket.copyWith(baseValue: next),
                          ),
                        ),
                      ),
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
