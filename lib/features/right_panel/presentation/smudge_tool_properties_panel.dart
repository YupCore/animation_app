import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_enum_field.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_section.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_section_fields.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_section_labels.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_section_updates.dart';
import 'package:animation_app/features/right_panel/presentation/source_tool_shared_sections.dart';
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
      (s) => (smudge: s.smudge, color: s.color),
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
                    brushParam(
                      ref,
                      fieldId: 'smudgeTool.pickup',
                      label: 'Pickup',
                      value: settings.smudge.pickup,
                      specId: 'smudge.pickup.baseValue',
                      set: (current, next) => updateSmudge(
                        current,
                        (smudge) => smudge.copyWith(pickup: next),
                      ),
                    ),
                    brushParam(
                      ref,
                      fieldId: 'smudgeTool.length',
                      label: 'Length',
                      value: settings.smudge.length,
                      specId: 'smudge.length.baseValue',
                      set: (current, next) => updateSmudge(
                        current,
                        (smudge) => smudge.copyWith(length: next),
                      ),
                    ),
                    brushParam(
                      ref,
                      fieldId: 'smudgeTool.radius',
                      label: 'Radius',
                      value: settings.smudge.radius,
                      specId: 'smudge.radius.baseValue',
                      set: (current, next) => updateSmudge(
                        current,
                        (smudge) => smudge.copyWith(radius: next),
                      ),
                    ),
                    brushParam(
                      ref,
                      fieldId: 'smudgeTool.colorBlend',
                      label: 'Color Blend',
                      value: settings.smudge.colorBlend,
                      specId: 'smudge.colorBlend.baseValue',
                      set: (current, next) => updateSmudge(
                        current,
                        (smudge) => smudge.copyWith(colorBlend: next),
                      ),
                    ),
                    BrushSubsection(
                      title: 'Color Injection',
                      child: Column(
                        spacing: AppDims.gapSm,
                        children: [
                          brushFloat(
                            ref,
                            fieldId: 'smudgeTool.color-r',
                            label: 'Red',
                            value: settings.color.r,
                            specId: 'color.r',
                            set: (current, next) => current.copyWith(
                              color: current.color.copyWith(r: next),
                            ),
                          ),
                          brushFloat(
                            ref,
                            fieldId: 'smudgeTool.color-g',
                            label: 'Green',
                            value: settings.color.g,
                            specId: 'color.g',
                            set: (current, next) => current.copyWith(
                              color: current.color.copyWith(g: next),
                            ),
                          ),
                          brushFloat(
                            ref,
                            fieldId: 'smudgeTool.color-b',
                            label: 'Blue',
                            value: settings.color.b,
                            specId: 'color.b',
                            set: (current, next) => current.copyWith(
                              color: current.color.copyWith(b: next),
                            ),
                          ),
                          brushFloat(
                            ref,
                            fieldId: 'smudgeTool.color-a',
                            label: 'Alpha',
                            value: settings.color.a,
                            specId: 'color.a',
                            set: (current, next) => current.copyWith(
                              color: current.color.copyWith(a: next),
                            ),
                          ),
                        ],
                      ),
                    ),
                  ],
                ),
              ),
              for (final section in sourceToolSharedSections(
                ref: ref,
                toolId: 'smudgeTool',
              )) ...[const SizedBox(height: AppDims.gapLg), section],
            ]),
          ),
        ),
      ],
    );
  }
}
