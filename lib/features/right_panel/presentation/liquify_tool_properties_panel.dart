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

class LiquifyToolPropertiesPanel extends ConsumerWidget {
  const LiquifyToolPropertiesPanel({super.key});

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final liquify = brushPanelSelect(ref, (s) => s.liquify);

    BrushSettings updateLiquify(
      BrushSettings current,
      LiquifySettings Function(LiquifySettings liquify) set,
    ) {
      return current.copyWith(liquify: set(current.liquify));
    }

    return CustomScrollView(
      slivers: [
        SliverPadding(
          padding: const EdgeInsets.all(AppDims.gapXl),
          sliver: SliverList(
            delegate: SliverChildListDelegate.fixed([
              BrushSection(
                key: const Key('liquify-tool-section-liquify'),
                title: 'Liquify',
                child: Column(
                  spacing: AppDims.gapSm,
                  children: [
                    BrushEnumField<LiquifyMode>(
                      label: 'Mode',
                      value: liquify.mode,
                      values: LiquifyMode.values,
                      labelBuilder: liquifyModeName,
                      onChanged: (next) => brushPanelUpdate(
                        ref,
                        (current) => updateLiquify(
                          current,
                          (liquify) => liquify.copyWith(mode: next),
                        ),
                      ),
                    ),
                    brushParam(
                      ref,
                      fieldId: 'liquifyTool.strength',
                      label: 'Strength',
                      value: liquify.strength,
                      specId: 'liquify.strength.baseValue',
                      set: (current, next) => updateLiquify(
                        current,
                        (liquify) => liquify.copyWith(strength: next),
                      ),
                    ),
                    brushParam(
                      ref,
                      fieldId: 'liquifyTool.radius',
                      label: 'Radius',
                      value: liquify.radius,
                      specId: 'liquify.radius.baseValue',
                      set: (current, next) => updateLiquify(
                        current,
                        (liquify) => liquify.copyWith(radius: next),
                      ),
                    ),
                  ],
                ),
              ),
              for (final section in sourceToolSharedSections(
                ref: ref,
                toolId: 'liquifyTool',
              )) ...[const SizedBox(height: AppDims.gapLg), section],
            ]),
          ),
        ),
      ],
    );
  }
}
