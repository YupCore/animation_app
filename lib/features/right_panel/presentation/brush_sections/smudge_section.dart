import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_section.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_panel_section_descriptor.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_section_fields.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_section_labels.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_section_updates.dart';
import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

const BrushPanelSectionDescriptor smudgeBrushSection =
    BrushPanelSectionDescriptor(id: 'smudge', widget: _SmudgeSection());

class _SmudgeSection extends ConsumerWidget {
  const _SmudgeSection();

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final state = brushPanelSelect(
      ref,
      (s) => (type: s.type, smudge: s.smudge),
    );

    if (state.type != BrushType.smudge) {
      return const SizedBox.shrink();
    }

    BrushSettings updateSmudge(
      BrushSettings current,
      SmudgeSettings Function(SmudgeSettings smudge) set,
    ) {
      return current.copyWith(smudge: set(current.smudge));
    }

    return BrushSection(
      key: const Key('brush-section-smudge'),
      title: 'Smudge',
      child: Column(
        spacing: AppDims.gapSm,
        children: [
          brushEnum<SmudgeMode>(
            ref,
            label: 'Mode',
            value: state.smudge.mode,
            values: SmudgeMode.values,
            labelBuilder: smudgeModeName,
            set: (current, next) =>
                updateSmudge(current, (smudge) => smudge.copyWith(mode: next)),
          ),
          brushParam(
            ref,
            fieldId: 'smudge.pickup',
            label: 'Pickup',
            value: state.smudge.pickup,
            specId: 'smudge.pickup.baseValue',
            set: (current, next) => updateSmudge(
              current,
              (smudge) => smudge.copyWith(pickup: next),
            ),
          ),
          brushParam(
            ref,
            fieldId: 'smudge.length',
            label: 'Length',
            value: state.smudge.length,
            specId: 'smudge.length.baseValue',
            set: (current, next) => updateSmudge(
              current,
              (smudge) => smudge.copyWith(length: next),
            ),
          ),
          brushParam(
            ref,
            fieldId: 'smudge.radius',
            label: 'Radius',
            value: state.smudge.radius,
            specId: 'smudge.radius.baseValue',
            set: (current, next) => updateSmudge(
              current,
              (smudge) => smudge.copyWith(radius: next),
            ),
          ),
          brushParam(
            ref,
            fieldId: 'smudge.colorBlend',
            label: 'Color Blend',
            value: state.smudge.colorBlend,
            specId: 'smudge.colorBlend.baseValue',
            set: (current, next) => updateSmudge(
              current,
              (smudge) => smudge.copyWith(colorBlend: next),
            ),
          ),
          brushParam(
            ref,
            fieldId: 'smudge.transparency',
            label: 'Transparency',
            value: state.smudge.transparency,
            specId: 'smudge.transparency.baseValue',
            set: (current, next) => updateSmudge(
              current,
              (smudge) => smudge.copyWith(transparency: next),
            ),
          ),
          brushParam(
            ref,
            fieldId: 'smudge.bucket',
            label: 'Bucket',
            value: state.smudge.bucket,
            specId: 'smudge.bucket.baseValue',
            set: (current, next) => updateSmudge(
              current,
              (smudge) => smudge.copyWith(bucket: next),
            ),
          ),
        ],
      ),
    );
  }
}
